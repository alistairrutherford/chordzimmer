// The built-in sound's tests (1.13, Synth.h): silence with no notes and with Off; each patch
// sounds at the note's pitch (a Goertzel filter at the note against a semitone either side),
// stays in -1 … 1 and finite with a loud chord; Keys decays, Pad swells, Organ holds; note-off,
// the sustain pedal, All Notes Off and a patch change end notes within their times; a note's
// channel matters; 40 notes keep 32 sounding; the same render in one block or in small ones;
// at 44.1, 48, 96 and 192 kHz.
#include "TestUtil.h"
#include "core/engine/Synth.h"
#include <iostream>
#include <string>
#include <vector>

using namespace chordzimmer;
using testutil::check;

namespace
{
    struct Out
    {
        std::vector<float> l, r;
        explicit Out (int n) : l ((size_t) n, 0.0f), r ((size_t) n, 0.0f) {}
        float peak (int from, int to) const
        {
            float p = 0.0f;
            for (int i = from; i < to; ++i)
                p = std::max ({ p, std::abs (l[(size_t) i]), std::abs (r[(size_t) i]) });
            return p;
        }
        bool finite() const
        {
            for (size_t i = 0; i < l.size(); ++i)
                if (! std::isfinite (l[i]) || ! std::isfinite (r[i]))
                    return false;
            return true;
        }
        double rms (int from, int to) const
        {
            double s = 0.0;
            for (int i = from; i < to; ++i)
                s += (double) l[(size_t) i] * l[(size_t) i] + (double) r[(size_t) i] * r[(size_t) i];
            return std::sqrt (s / std::max (1, 2 * (to - from)));
        }
        // The power at `freq` over [from, to) (Goertzel, left + right).
        double power (double freq, double rate, int from, int to) const
        {
            const double w = 2.0 * 3.14159265358979 * freq / rate, c = 2.0 * std::cos (w);
            double s1 = 0.0, s2 = 0.0;
            for (int i = from; i < to; ++i)
            {
                const double s0 = (double) l[(size_t) i] + r[(size_t) i] + c * s1 - s2;
                s2 = s1;
                s1 = s0;
            }
            return s1 * s1 + s2 * s2 - c * s1 * s2;
        }
    };

    void on (Synth& s, int ch, int note, int vel) { const uint8_t m[3] = { (uint8_t) (0x90 | ch), (uint8_t) note, (uint8_t) vel }; s.handle (m, 3); }
    void off (Synth& s, int ch, int note) { const uint8_t m[3] = { (uint8_t) (0x80 | ch), (uint8_t) note, 0 }; s.handle (m, 3); }
    void cc (Synth& s, int ch, int n, int v) { const uint8_t m[3] = { (uint8_t) (0xb0 | ch), (uint8_t) n, (uint8_t) v }; s.handle (m, 3); }

    double hz (int note) { return 440.0 * std::pow (2.0, (note - 69) / 12.0); }

    Synth made (double rate, SynthPatch p, float level = 1.0f)
    {
        Synth s;
        s.setSampleRate (rate);
        s.setPatch (p);
        s.setLevel (level);
        return s;
    }
}

int main()
{
    std::cout << "== silence ==\n";
    {
        auto s = made (48000.0, SynthPatch::Keys);
        Out o (4800);
        s.render (o.l.data(), o.r.data(), 0, 4800);
        check (o.peak (0, 4800) == 0.0f, "no notes: silence");
        auto q = made (48000.0, SynthPatch::Off);
        on (q, 0, 60, 100);
        q.render (o.l.data(), o.r.data(), 0, 4800);
        check (o.peak (0, 4800) == 0.0f && q.activeVoices() == 0, "Off: a note makes no sound");
    }

    std::cout << "== each patch ==\n";
    for (const double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (const auto patch : { SynthPatch::Keys, SynthPatch::Pad, SynthPatch::Organ })
        {
            const std::string what = std::string (synthPatchName (patch)) + " at " + std::to_string ((int) rate) + " Hz";
            auto s = made (rate, patch);
            const int n = (int) rate;   // a second
            Out o (n);
            on (s, 0, 57, 100);           // A3, 220 Hz
            s.render (o.l.data(), o.r.data(), 0, n);
            const int from = n / 2, to = n / 2 + n / 10;
            const double at = o.power (hz (57), rate, from, to), below = o.power (hz (56), rate, from, to), above = o.power (hz (58), rate, from, to);
            check (o.finite() && o.peak (0, n) > 0.02f && o.peak (0, n) <= 1.0f && at > 20.0 * std::max (below, above),
                   what + ": A3 sounds at 220 Hz (" + std::to_string ((int) (10.0 * std::log10 (at / std::max (1e-12, std::max (below, above))))) + " dB over a semitone away), peak "
                       + std::to_string (o.peak (0, n)));
        }

    std::cout << "== shapes ==\n";
    {
        const double rate = 48000.0;
        auto keys = made (rate, SynthPatch::Keys);
        Out o (2 * 48000);
        on (keys, 0, 72, 110);
        keys.render (o.l.data(), o.r.data(), 0, 2 * 48000);
        check (o.rms (4800, 9600) > 2.5 * o.rms (86400, 96000), "Keys decays while held (0.1 s against 1.8 s)");
        auto pad = made (rate, SynthPatch::Pad);
        Out p (48000);
        on (pad, 0, 60, 100);
        pad.render (p.l.data(), p.r.data(), 0, 48000);
        check (p.rms (0, 960) < 0.25 * p.rms (24000, 28800), "Pad swells: its first 20 ms much quieter than at 0.5 s");
        auto organ = made (rate, SynthPatch::Organ);
        Out g (2 * 48000);
        on (organ, 0, 60, 100);
        organ.render (g.l.data(), g.r.data(), 0, 2 * 48000);
        const double a = g.rms (9600, 14400), b = g.rms (86400, 91200);
        check (std::abs (a - b) < 0.02 * a, "Organ holds level while held");
    }

    std::cout << "== endings ==\n";
    {
        const double rate = 48000.0;
        auto organ = made (rate, SynthPatch::Organ);
        Out o (48000);
        on (organ, 0, 60, 100);
        organ.render (o.l.data(), o.r.data(), 0, 4800);
        off (organ, 0, 60);
        organ.render (o.l.data(), o.r.data(), 4800, 48000);
        check (organ.activeVoices() == 0 && o.peak (4800 + 24000, 48000) == 0.0f && o.peak (4800, 4900) > 0.01f,
               "Organ note-off: a short release (no step), then silence");

        auto keys = made (rate, SynthPatch::Keys);
        Out k (48000);
        on (keys, 3, 60, 100);
        off (keys, 4, 60);                // another channel's note-off: nothing
        keys.render (k.l.data(), k.r.data(), 0, 4800);
        check (keys.soundingNotes() == 1, "a note-off on another channel leaves the note");

        cc (keys, 3, 64, 127);            // the pedal down
        off (keys, 3, 60);
        keys.render (k.l.data(), k.r.data(), 4800, 9600);
        check (keys.soundingNotes() == 1, "pedal down: the released note is held");
        cc (keys, 3, 64, 0);
        keys.render (k.l.data(), k.r.data(), 9600, 48000);
        check (keys.activeVoices() == 0, "pedal up: it ends");

        auto pad = made (rate, SynthPatch::Pad);
        Out p (48000);
        for (int note : { 48, 52, 55, 60 })
            on (pad, 0, note, 100);
        pad.render (p.l.data(), p.r.data(), 0, 24000);
        cc (pad, 0, 123, 0);
        pad.render (p.l.data(), p.r.data(), 24000, 48000);
        check (pad.activeVoices() == 0 && p.peak (24000 + 480, 48000) == 0.0f, "All Notes Off: silent within 10 ms");

        auto change = made (rate, SynthPatch::Pad);
        Out c (48000);
        on (change, 0, 60, 100);
        change.render (c.l.data(), c.r.data(), 0, 24000);
        change.setPatch (SynthPatch::Organ);
        change.render (c.l.data(), c.r.data(), 24000, 48000);
        check (change.activeVoices() == 0 && c.peak (24000 + 480, 48000) == 0.0f, "a patch change: what sounded fades out within 10 ms");
        change.setPatch (SynthPatch::Off);
        on (change, 0, 60, 100);
        check (change.activeVoices() == 0, "then Off: notes ignored");
    }

    std::cout << "== many notes ==\n";
    {
        const double rate = 48000.0;
        auto s = made (rate, SynthPatch::Pad);
        Out o (48000);
        for (int i = 0; i < 40; ++i)
            on (s, i % 4, 36 + i, 127);
        s.render (o.l.data(), o.r.data(), 0, 48000);
        check (s.soundingNotes() == Synth::maxNotes && o.finite() && o.peak (0, 48000) <= 1.0f,
               "40 notes at velocity 127: 32 sound, the output stays finite and within -1 … 1 (peak " + std::to_string (o.peak (0, 48000)) + ")");
        auto t = made (rate, SynthPatch::Keys);
        on (t, 0, 60, 100);
        on (t, 0, 60, 100);
        t.render (o.l.data(), o.r.data(), 0, 480);
        check (t.soundingNotes() == 1, "a note struck again on its channel: one sounding (the earlier one let go)");
    }

    std::cout << "== block size ==\n";
    {
        const double rate = 44100.0;
        const int n = 22050;
        const auto run = [&] (int block)
        {
            auto s = made (rate, SynthPatch::Keys, 0.6f);
            Out o (n);
            const int events[3] = { 0, 3000, 11025 };
            for (int at = 0; at < n; at += block)
            {
                const int end = std::min (n, at + block);
                int from = at;
                // The same events at the same samples whatever the blocks.
                for (int e : events)
                    if (e >= at && e < end)
                    {
                        s.render (o.l.data(), o.r.data(), from, e);
                        from = e;
                        if (e == 0) { on (s, 0, 60, 90); on (s, 1, 64, 80); }
                        if (e == 3000) off (s, 0, 60);
                        if (e == 11025) s.setLevel (0.2f);
                    }
                s.render (o.l.data(), o.r.data(), from, end);
            }
            return o;
        };
        const auto whole = run (n), small = run (64), odd = run (97);
        float worst = 0.0f;
        for (int i = 0; i < n; ++i)
            worst = std::max ({ worst, std::abs (whole.l[(size_t) i] - small.l[(size_t) i]), std::abs (whole.l[(size_t) i] - odd.l[(size_t) i]) });
        check (worst < 1.0e-6f && whole.peak (0, n) > 0.01f, "one block, 64-sample and 97-sample blocks: the same samples (worst " + std::to_string (worst) + ")");
    }
    return testutil::finish ("test_synth");
}
