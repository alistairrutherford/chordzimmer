// The built-in sound (1.13): a small polyphonic synth that plays what ChordZimmer sends (its
// chords, the melody lanes, the previews), so it can be heard before it's routed to an
// instrument, and in the Standalone. Plain C++, no JUCE, no samples; no allocation, locks or
// system calls while rendering (its tables are built in the constructor).
//
// Patches:
//
//   Keys   an electric piano: a sine carrier phase-modulated by a sine at the same frequency,
//          the modulation fading after the strike, plus a faint high partial for the tine;
//          the note decays (longer low down) and ends on release
//   Pad    three saws a few cents apart, spread left, centre and right, through a two-pole
//          low-pass that follows the key; a slow attack, held while the key is, a long release
//   Organ  four sine drawbars (the fundamental, the octave, the twelfth, two octaves), held at
//          full while the key is, a short release
//
// Voices: 32 notes sound at once; a 33rd takes the oldest one's place, which fades out in 3 ms
// in one of 8 spare slots so the change doesn't click. A note struck again on its channel
// releases the earlier one. The sustain pedal (CC 64) holds released notes per channel; All
// Notes Off (CC 123) and All Sound Off (CC 120) end everything in 3 ms. The level is smoothed
// per sample, so a render doesn't depend on block size. The mix goes through a soft clipper,
// so it never leaves -1 … 1.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace chordzimmer
{
    enum class SynthPatch : uint8_t { Off, Keys, Pad, Organ };
    constexpr int numSynthPatches = 4;

    inline const char* synthPatchName (SynthPatch p) noexcept
    {
        switch (p)
        {
            case SynthPatch::Keys:  return "Keys";
            case SynthPatch::Pad:   return "Pad";
            case SynthPatch::Organ: return "Organ";
            case SynthPatch::Off:   break;
        }
        return "Off";
    }

    class Synth
    {
    public:
        static constexpr int maxNotes = 32, spareSlots = 8, numSlots = maxNotes + spareSlots;
        static constexpr int tableSize = 2048;

        Synth()
        {
            for (int i = 0; i <= tableSize; ++i)
                sine[(size_t) i] = (float) std::sin (2.0 * pi * i / tableSize);
            setSampleRate (44100.0);
        }

        // Before rendering, and whenever the rate changes (everything stops).
        void setSampleRate (double rate) noexcept
        {
            sampleRate = rate > 1000.0 && std::isfinite (rate) ? rate : 44100.0;
            killCoef = coefFor (0.003 / 5.0);   // ~3 ms to silence
            levelCoef = 1.0f - coefFor (0.02);
            reset();
        }

        // Everything stops at once (prepare, a reset).
        void reset() noexcept
        {
            for (auto& v : voices)
                v = {};
            sustain = 0;
            counter = 0;
        }

        // The patch; a change fades out what sounds.
        void setPatch (SynthPatch p) noexcept
        {
            if (p == patch)
                return;
            patch = p;
            killAll();
        }
        SynthPatch getPatch() const noexcept { return patch; }

        // The output level, 0 … 1 (smoothed).
        void setLevel (float l) noexcept { targetLevel = std::isfinite (l) ? std::clamp (l, 0.0f, 1.0f) : 0.0f; }

        // A MIDI message (1-3 bytes). Off: notes are ignored, controllers still apply.
        void handle (const uint8_t* data, int size) noexcept
        {
            if (size < 1)
                return;
            const int status = data[0] & 0xf0, channel = data[0] & 0x0f;
            const int d1 = size > 1 ? data[1] & 0x7f : 0, d2 = size > 2 ? data[2] & 0x7f : 0;
            if (status == 0x90 && d2 > 0)
                noteOn (channel, d1, d2);
            else if (status == 0x80 || (status == 0x90 && d2 == 0))
                noteOff (channel, d1);
            else if (status == 0xb0 && d1 == 64)
                setSustain (channel, d2 >= 64);
            else if (status == 0xb0 && (d1 == 123 || d1 == 120))
                killAll();
        }

        void noteOn (int channel, int note, int velocity) noexcept
        {
            if (patch == SynthPatch::Off || note < 0 || note > 127)
                return;
            // The same note on its channel again: the earlier one lets go.
            for (auto& v : voices)
                if (v.active && ! v.killed && v.channel == channel && v.note == note)
                    release (v, true);
            Voice* slot = nullptr;
            int sounding = 0;
            for (auto& v : voices)
                if (v.active && ! v.killed)
                    ++sounding;
            if (sounding >= maxNotes)
                steal();
            for (auto& v : voices)
                if (! v.active)
                {
                    slot = &v;
                    break;
                }
            if (slot == nullptr)          // every slot busy (spares fading too): the oldest fading one
                slot = oldest (true);
            if (slot == nullptr)
                return;
            start (*slot, channel, note, velocity);
        }

        void noteOff (int channel, int note) noexcept
        {
            for (auto& v : voices)
                if (v.active && ! v.killed && ! v.released && v.channel == channel && v.note == note)
                {
                    if (sustain >> channel & 1u)
                        v.pedalHeld = true;
                    else
                        release (v, false);
                }
        }

        void setSustain (int channel, bool down) noexcept
        {
            if (down)
            {
                sustain |= 1u << channel;
                return;
            }
            sustain &= ~(1u << channel);
            for (auto& v : voices)
                if (v.active && v.pedalHeld && v.channel == channel)
                {
                    v.pedalHeld = false;
                    release (v, false);
                }
        }

        // Everything fades out in ~3 ms (All Notes Off, a patch change, bypass).
        void killAll() noexcept
        {
            for (auto& v : voices)
                if (v.active)
                    v.killed = true;
            sustain = 0;
        }

        // Adds samples [from, to) to `left` and `right` (either may be the same buffer for mono).
        void render (float* left, float* right, int from, int to) noexcept
        {
            if (to <= from)
                return;
            for (int s = from; s < to; ++s)
            {
                level += (targetLevel - level) * levelCoef;
                float l = 0.0f, r = 0.0f;
                for (auto& v : voices)
                    if (v.active)
                        renderVoice (v, l, r);
                const float g = level * outputGain;
                l = softClip (l * g);
                r = softClip (r * g);
                if (left == right)
                    left[s] += 0.5f * (l + r);
                else
                {
                    left[s] += l;
                    right[s] += r;
                }
            }
        }

        int activeVoices() const noexcept
        {
            int n = 0;
            for (const auto& v : voices)
                n += v.active ? 1 : 0;
            return n;
        }
        int soundingNotes() const noexcept
        {
            int n = 0;
            for (const auto& v : voices)
                n += v.active && ! v.killed && ! v.released ? 1 : 0;
            return n;
        }

    private:
        static constexpr double pi = 3.14159265358979323846;
        static constexpr float outputGain = 0.32f;

        struct Voice
        {
            bool active = false, released = false, killed = false, pedalHeld = false;
            uint8_t channel = 0, note = 0;
            SynthPatch patch = SynthPatch::Off;   // the patch it started with (it fades out in it)
            uint32_t age = 0;
            float velocity = 0.0f;
            double phase[3] {}, inc[3] {};    // oscillators (cycles)
            double modPhase = 0.0, modInc = 0.0, tinePhase = 0.0, tineInc = 0.0;
            float env = 0.0f;                 // the amplitude envelope
            float attackStep = 0.0f;          // per sample while attacking (env rises to `peak`)
            float peak = 1.0f;
            bool attacking = false;
            float decayCoef = 1.0f, releaseCoef = 1.0f;
            float index = 0.0f, indexCoef = 1.0f, indexFloor = 0.0f;   // Keys' modulation
            float tine = 0.0f, tineCoef = 1.0f;
            float panL = 0.7071f, panR = 0.7071f;
            float lpG = 0.0f, lpK = 0.0f;     // Pad's filter (TPT SVF, low-pass)
            float ic1 = 0.0f, ic2 = 0.0f;
        };

        float coefFor (double seconds) const noexcept
        {
            // Per-sample factor for an exponential fall to 1/e in `seconds`.
            return seconds <= 0.0 ? 0.0f : (float) std::exp (-1.0 / (seconds * sampleRate));
        }

        static float softClip (float x) noexcept
        {
            x = std::clamp (x, -3.0f, 3.0f);
            return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
        }

        float sin1 (double phase) const noexcept   // sin (2 pi phase), phase in cycles
        {
            const double p = (phase - std::floor (phase)) * tableSize;
            const int i = (int) p;
            const float f = (float) (p - i);
            return sine[(size_t) i] + (sine[(size_t) i + 1] - sine[(size_t) i]) * f;
        }

        static float polyBlep (double t, double dt) noexcept
        {
            if (t < dt)
            {
                const double x = t / dt;
                return (float) (x + x - x * x - 1.0);
            }
            if (t > 1.0 - dt)
            {
                const double x = (t - 1.0) / dt;
                return (float) (x * x + x + x + 1.0);
            }
            return 0.0f;
        }

        Voice* oldest (bool includeKilled) noexcept
        {
            Voice* best = nullptr;
            for (auto& v : voices)
                if (v.active && (includeKilled || ! v.killed) && (best == nullptr || v.age < best->age))
                    best = &v;
            return best;
        }

        // The oldest sounding note fades out (a released one first) to make room.
        void steal() noexcept
        {
            Voice* best = nullptr;
            for (auto& v : voices)
                if (v.active && ! v.killed && v.released && (best == nullptr || v.age < best->age))
                    best = &v;
            if (best == nullptr)
                best = oldest (false);
            if (best != nullptr)
                best->killed = true;
        }

        void release (Voice& v, bool quick) noexcept
        {
            v.released = true;
            v.pedalHeld = false;
            v.attacking = false;
            if (quick)
                v.releaseCoef = coefFor (0.01);
        }

        void start (Voice& v, int channel, int note, int velocity) noexcept
        {
            v = {};
            v.active = true;
            v.channel = (uint8_t) channel;
            v.note = (uint8_t) note;
            v.age = ++counter;
            v.velocity = (float) velocity / 127.0f;
            v.patch = patch;
            const double f = 440.0 * std::pow (2.0, (note - 69) / 12.0);
            const double base = f / sampleRate;
            // A little across the stereo field by pitch: low left, high right.
            const float pan = std::clamp ((float) (note - 60) / 48.0f, -0.35f, 0.35f);
            v.panL = (float) std::cos ((pan + 1.0f) * pi / 4.0);
            v.panR = (float) std::sin ((pan + 1.0f) * pi / 4.0);
            const float vel = v.velocity;
            switch (patch)
            {
                case SynthPatch::Keys:
                {
                    v.inc[0] = base;
                    v.inc[1] = base * std::pow (2.0, 4.0 / 1200.0);   // a second carrier, 4 cents up
                    v.modInc = base;
                    v.tineInc = base * 14.0;
                    v.peak = 0.35f + 0.65f * vel;
                    v.attackStep = v.peak / (float) std::max (1.0, 0.002 * sampleRate);
                    v.attacking = true;
                    const double decay = std::clamp (2.6 * std::pow (2.0, -(note - 60) / 24.0), 0.5, 6.0);
                    v.decayCoef = coefFor (decay);
                    v.releaseCoef = coefFor (0.035);   // ~0.3 s to silence
                    v.index = 0.4f + 1.9f * vel;
                    v.indexFloor = 0.25f;
                    v.indexCoef = coefFor (0.45);
                    v.tine = 0.12f * vel;
                    v.tineCoef = coefFor (0.04);
                    break;
                }
                case SynthPatch::Pad:
                {
                    const double cents[3] = { -7.0, 0.0, 7.0 };
                    for (int k = 0; k < 3; ++k)
                    {
                        v.inc[k] = base * std::pow (2.0, cents[k] / 1200.0);
                        v.phase[k] = 0.31 * k;   // not all in phase
                    }
                    v.peak = 0.45f + 0.35f * vel;
                    v.attackStep = v.peak / (float) (0.35 * sampleRate);
                    v.attacking = true;
                    v.decayCoef = 1.0f;          // held while the key is
                    v.releaseCoef = coefFor (0.22);    // ~2 s
                    const double fc = std::clamp (f * 4.0 + 600.0 * vel, 200.0, std::min (9000.0, 0.45 * sampleRate));
                    v.lpG = (float) std::tan (pi * fc / sampleRate);
                    v.lpK = 1.2f;                // a gentle resonance (1/Q)
                    break;
                }
                case SynthPatch::Organ:
                {
                    v.inc[0] = base;
                    v.inc[1] = base * 2.0;
                    v.inc[2] = base * 3.0;
                    v.tineInc = base * 4.0;
                    v.peak = 0.55f + 0.25f * vel;
                    v.attackStep = v.peak / (float) std::max (1.0, 0.005 * sampleRate);
                    v.attacking = true;
                    v.decayCoef = 1.0f;
                    v.releaseCoef = coefFor (0.012);   // ~0.1 s
                    break;
                }
                case SynthPatch::Off:
                    v.active = false;
                    break;
            }
        }

        void renderVoice (Voice& v, float& outL, float& outR) noexcept
        {
            // The envelope.
            if (v.killed)
                v.env *= killCoef;
            else if (v.released)
                v.env *= v.releaseCoef;
            else if (v.attacking)
            {
                v.env += v.attackStep;
                if (v.env >= v.peak)
                {
                    v.env = v.peak;
                    v.attacking = false;
                }
            }
            else
                v.env *= v.decayCoef;
            if (! v.attacking && v.env < 1.0e-4f)
            {
                v.active = false;
                return;
            }

            float l = 0.0f, r = 0.0f;
            switch (v.patch)
            {
                case SynthPatch::Keys:
                {
                    const float mod = (v.indexFloor + v.index) * sin1 (v.modPhase);
                    const double cycles = mod / (2.0 * pi);
                    const float a = sin1 (v.phase[0] + cycles);
                    const float b = sin1 (v.phase[1] + cycles * 0.8);
                    const float t = v.tine * sin1 (v.tinePhase);
                    const float s = (0.55f * a + 0.45f * b + t) * v.env;
                    l = s * v.panL;
                    r = s * v.panR;
                    v.index *= v.indexCoef;
                    v.tine *= v.tineCoef;
                    v.modPhase += v.modInc;
                    v.tinePhase += v.tineInc;
                    for (int k = 0; k < 2; ++k)
                        v.phase[k] += v.inc[k];
                    break;
                }
                case SynthPatch::Pad:
                {
                    float saw[3];
                    for (int k = 0; k < 3; ++k)
                    {
                        const double t = v.phase[k] - std::floor (v.phase[k]);
                        saw[k] = (float) (2.0 * t - 1.0) - polyBlep (t, v.inc[k]);
                        v.phase[k] += v.inc[k];
                    }
                    const float in[2] = { saw[0] * 0.75f + saw[1] * 0.45f, saw[2] * 0.75f + saw[1] * 0.45f };
                    // One filter on the mono sum (shared state), then the spread.
                    const float x = 0.5f * (in[0] + in[1]);
                    const float g = v.lpG, k = v.lpK;
                    const float hp = (x - (g + k) * v.ic1 - v.ic2) / (1.0f + g * (g + k));
                    const float bp = g * hp + v.ic1;
                    const float lp = g * bp + v.ic2;
                    v.ic1 = g * hp + bp;
                    v.ic2 = g * bp + lp;
                    const float side = 0.35f * (in[0] - in[1]) * g / (1.0f + g);   // a little width, filtered alike
                    l = (lp + side) * v.env * 0.55f;
                    r = (lp - side) * v.env * 0.55f;
                    break;
                }
                case SynthPatch::Organ:
                {
                    const float s = (sin1 (v.phase[0]) + 0.5f * sin1 (v.phase[1]) + 0.3f * sin1 (v.phase[2]) + 0.22f * sin1 (v.tinePhase)) * 0.5f * v.env;
                    l = s * v.panL;
                    r = s * v.panR;
                    for (int k = 0; k < 3; ++k)
                        v.phase[k] += v.inc[k];
                    v.tinePhase += v.tineInc;
                    break;
                }
                case SynthPatch::Off:
                    break;
            }
            // Keep phases small (precision over long notes).
            for (int k = 0; k < 3; ++k)
                if (v.phase[k] > 1024.0)
                    v.phase[k] -= 1024.0;
            if (v.modPhase > 1024.0) v.modPhase -= 1024.0;
            if (v.tinePhase > 1024.0) v.tinePhase -= 1024.0;
            outL += l;
            outR += r;
        }

        std::array<float, tableSize + 1> sine {};
        std::array<Voice, numSlots> voices {};
        double sampleRate = 44100.0;
        SynthPatch patch = SynthPatch::Keys;
        float level = 0.0f, targetLevel = 0.7f, levelCoef = 0.001f, killCoef = 0.9f;
        uint32_t sustain = 0, counter = 0;
    };
}
