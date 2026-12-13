// A melody lane's playback (1.7, Melody.h). Plain C++, no JUCE, no allocation.
//
// The ProgressionPlayer decides where the timeline is; for each segment it records the stretches
// of timeline it played (PlayedSpan: beats [from, to) from a sample). This plays the Timeline's
// melody notes of one lane (1.12: setLane; the first by default) in them, straight to the output
// on its MIDI channel (channel 2, melodyChannel, by default), past the chord effects:
//
//   - a note starts where its start falls in a stretch (one already under way when the playhead
//     lands in it, after a locate or a loop wrap, waits for the next time round)
//   - it ends at its end, or where the stretches break off (a loop wrap, a jump, the end of the
//     timeline inside a segment), or when nothing plays (Play off, the host stopped, an empty
//     timeline): every note ends then
//   - a note of a pitch already sounding ends that one first, at the same sample
//
// Each segment's events go out sorted by sample, note-offs before note-ons at one sample.
#pragma once

#include "../model/Melody.h"
#include "MidiEvents.h"
#include "ProgressionPlayer.h"
#include <array>
#include <cmath>

namespace chordzimmer
{
    class MelodyPlayer
    {
    public:
        static constexpr int maxSounding = 32;

        // The lane played (0 … maxMelodyLanes-1) and its channel (0-15). Set while nothing
        // sounds (before playing, or after releaseAll).
        void setLane (int laneIndex, int midiChannel) noexcept
        {
            lane = (uint8_t) (laneIndex < 0 ? 0 : (laneIndex >= maxMelodyLanes ? maxMelodyLanes - 1 : laneIndex));
            channel = (uint8_t) (midiChannel & 15);
        }
        int laneIndex() const noexcept { return lane; }
        int midiChannel() const noexcept { return channel; }

        // The melody for one segment [segStart, segEnd) of a block, after the ProgressionPlayer's
        // generate() for it; `spq` the samples per beat.
        template <class Out>
        void generate (const ProgressionPlayer& player, const Timeline& tl, double spq, int segStart, int segEnd, Out& out) noexcept
        {
            numLocal = 0;
            const int spans = player.numPlayedSpans();
            if (spans == 0)
            {
                endAll (segStart);
                haveLast = false;
            }
            for (int i = 0; i < spans; ++i)
            {
                const PlayedSpan& sp = player.playedSpan (i);
                const auto at = [&] (double beat)
                {
                    const long long s = sp.sample + std::llround ((beat - sp.from) * spq);
                    return (int) (s < segStart ? segStart : (s >= segEnd ? (segEnd > segStart ? segEnd - 1 : segStart) : s));
                };
                if (! haveLast || std::abs (sp.from - lastTo) > Timeline::eps * 10.0)
                    endAll (sp.sample);   // a wrap, a jump or a start: nothing carries over

                // Starts in [from, to).
                int k = firstAtOrAfter (tl, sp.from - Timeline::eps);
                for (; k < tl.melodyCount; ++k)
                {
                    const auto& n = tl.melody[(size_t) k];
                    if (n.startBeats() >= sp.to - Timeline::eps)
                        break;
                    if (n.lane != lane)
                        continue;
                    const int sample = at (n.startBeats());
                    endPitch (n.pitch, sample);
                    if (numSounding < maxSounding)
                    {
                        add (MidiEvent::noteOn (channel, n.pitch, n.velocity, sample), true);
                        sounding[(size_t) numSounding++] = { n.pitch, n.endBeats() };
                    }
                }
                // Ends up to `to` (a note ending at the stretch's end ends there).
                for (int s = 0; s < numSounding;)
                {
                    if (sounding[(size_t) s].end <= sp.to + Timeline::eps)
                    {
                        add (MidiEvent::noteOff (channel, sounding[(size_t) s].pitch, at (sounding[(size_t) s].end)), false);
                        sounding[(size_t) s] = sounding[(size_t) --numSounding];
                    }
                    else
                        ++s;
                }
                haveLast = true;
                lastTo = sp.to;
                // The last stretch stopping short of the segment's end: playback ended there (the
                // end with Loop off), so everything ends there too.
                const double endSample = sp.sample + (sp.to - sp.from) * spq;
                if (i == spans - 1 && endSample < segEnd - 1.5)
                {
                    endAll (at (sp.to));
                    haveLast = false;
                }
            }
            flush (out);
        }

        // Everything ends now (bypass, all notes off, a reset).
        template <class Out>
        void releaseAll (int sample, Out& out) noexcept
        {
            numLocal = 0;
            endAll (sample);
            haveLast = false;
            flush (out);
        }

        int soundingCount() const noexcept { return numSounding; }

    private:
        struct Sounding
        {
            uint8_t pitch = 0;
            double end = 0.0;             // timeline beats
        };

        static int firstAtOrAfter (const Timeline& tl, double beats) noexcept
        {
            int lo = 0, hi = tl.melodyCount;
            while (lo < hi)
            {
                const int mid = (lo + hi) / 2;
                if (tl.melody[(size_t) mid].startBeats() < beats)
                    lo = mid + 1;
                else
                    hi = mid;
            }
            return lo;
        }

        void add (const MidiEvent& e, bool on) noexcept
        {
            if (numLocal < (int) local.size())
                local[(size_t) numLocal++] = { e, on };
        }

        void endAll (int sample) noexcept
        {
            for (int s = 0; s < numSounding; ++s)
                add (MidiEvent::noteOff (channel, sounding[(size_t) s].pitch, sample), false);
            numSounding = 0;
        }

        void endPitch (uint8_t pitch, int sample) noexcept
        {
            for (int s = 0; s < numSounding; ++s)
                if (sounding[(size_t) s].pitch == pitch)
                {
                    add (MidiEvent::noteOff (channel, pitch, sample), false);
                    sounding[(size_t) s] = sounding[(size_t) --numSounding];
                    return;
                }
        }

        // By sample, offs before ons at one sample, in the order made otherwise.
        template <class Out>
        void flush (Out& out) noexcept
        {
            for (int i = 1; i < numLocal; ++i)
            {
                const Local e = local[(size_t) i];
                int j = i;
                for (; j > 0 && after (local[(size_t) j - 1], e); --j)
                    local[(size_t) j] = local[(size_t) j - 1];
                local[(size_t) j] = e;
            }
            for (int i = 0; i < numLocal; ++i)
                out.push (local[(size_t) i].event);
            numLocal = 0;
        }

        struct Local
        {
            MidiEvent event;
            bool on = false;
        };

        static bool after (const Local& a, const Local& b) noexcept
        {
            return a.event.sample > b.event.sample || (a.event.sample == b.event.sample && a.on && ! b.on);
        }

        std::array<Sounding, maxSounding> sounding {};
        int numSounding = 0;
        std::array<Local, 256> local {};
        int numLocal = 0;
        bool haveLast = false;
        double lastTo = 0.0;
        uint8_t lane = 0, channel = (uint8_t) melodyChannel;
    };
}
