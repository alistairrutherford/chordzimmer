// ChordZimmer Track's engine (1.8; LinkHub.h): one part on its own track, following the harmony
// of the ChordZimmer leading its link. Plain C++, no JUCE, no allocation.
//
// The chord it follows: while the leader's timeline plays in Sync (Play on, the host playing), its
// own ProgressionPlayer on the leader's score and the host's clock: the chord lines fall on the
// same samples as the leader's. Otherwise the leader's live record (the chord it sounds now:
// Preview, the keys, a palette click), at the start of each block, a block behind.
//
// Its part:
//
//   Melody  one of the leader's melody lanes (1.7; Lane 1-4 since 1.12), on this track's
//           channel, Octave up or down; the leader stops sending that lane on its channel while
//           a Track plays it. Sync only (a Preview clock can't be followed exactly).
//   Bass    each chord's bass note (its lowest: the slash bass, else the root, as voiced), or its
//           root, in the octave chosen (Live's numbering: C1 = MIDI 36), at Velocity; Hold for
//           the chord, or struck again every beat or eighth while the host plays
//   Fit     what you play on this track, each note moved to the nearest note of the chord (or
//           of the leader's key), the lower one on a tie; its note-off follows it
//
// The input passes through for Melody and Bass. Not linked (Link Off, no ChordZimmer leading,
// Enable off): the input passes through and nothing is generated. Notes it started end when the
// host stops, the link goes, the part changes or Enable goes off.
#pragma once

#include "Clock.h"
#include "LinkHub.h"
#include "MelodyPlayer.h"
#include "MidiEvents.h"
#include "ProgressionPlayer.h"
#include "Transport.h"
#include "../theory/PaletteBuilder.h"
#include <array>
#include <atomic>
#include <cmath>

namespace chordzimmer
{
    enum class TrackPart : uint8_t { Melody, Bass, Fit };
    enum class BassRhythm : uint8_t { Hold, Beats, Eighths };
    enum class BassNote : uint8_t { Bass, Root };
    enum class FitTo : uint8_t { Chord, Key };

    struct TrackSettings
    {
        bool enabled = true;
        int link = 1;                     // 0 Off, 1-4 A-D
        TrackPart part = TrackPart::Melody;
        int octave = 0;                   // Melody: -3 … 3 octaves
        int lane = 0;                     // Melody: the leader's lane, 0 … maxMelodyLanes-1 (1.12)
        int bassOctave = 1;               // Bass: C1 = 36 … (-1 … 4)
        BassRhythm rhythm = BassRhythm::Hold;
        BassNote bassNote = BassNote::Bass;
        int velocity = 100;               // Bass
        FitTo fitTo = FitTo::Chord;
        int outputChannel = 0;
    };

    // The chord a Track follows.
    struct TrackChord
    {
        uint32_t mask = 0;                // pitch classes, 0 for none
        int8_t root = -1, bass = -1;
        int16_t timelineChord = -1;       // the leader's timeline chord, or -1

        bool valid() const noexcept { return mask != 0; }
        bool operator== (const TrackChord& o) const noexcept
        {
            return mask == o.mask && root == o.root && bass == o.bass && timelineChord == o.timelineChord;
        }
        bool operator!= (const TrackChord& o) const noexcept { return ! (*this == o); }
    };

    inline TrackChord trackChordOf (const TimelineChord& c, int index) noexcept
    {
        TrackChord t;
        int lowest = 128;
        for (int i = 0; i < c.notes.size; ++i)
        {
            const int n = c.notes.notes[(size_t) i];
            t.mask |= 1u << (n % 12);
            lowest = n < lowest ? n : lowest;
        }
        t.root = (int8_t) (((c.root % 12) + 12) % 12);
        t.bass = (int8_t) (lowest < 128 ? lowest % 12 : t.root);
        t.timelineChord = (int16_t) index;
        return t;
    }

    inline TrackChord trackChordOf (const LinkLive& l) noexcept
    {
        TrackChord t;
        t.mask = l.mask & 0xfffu;
        t.bass = l.lowest;
        t.root = l.root >= 0 ? l.root : l.lowest;
        t.timelineChord = l.timelineChord;
        return t;
    }

    // The note of `mask` nearest `note` (the lower on a tie); `note` itself if mask is empty.
    inline int fitNote (int note, uint32_t mask) noexcept
    {
        mask &= 0xfffu;
        if (mask == 0)
            return note;
        for (int d = 0; d < 12; ++d)
        {
            const int down = note - d, up = note + d;
            if (down >= 0 && (mask >> (down % 12) & 1u))
                return down;
            if (up <= 127 && (mask >> (up % 12) & 1u))
                return up;
        }
        return note;
    }

    inline int bassPitch (const TrackChord& c, BassNote which, int octave) noexcept
    {
        const int pc = which == BassNote::Root && c.root >= 0 ? c.root : (c.bass >= 0 ? c.bass : c.root);
        if (pc < 0)
            return -1;
        const int note = 12 * (octave + 2) + pc;
        return note >= 0 && note <= 127 ? note : -1;
    }

    class TrackEngine
    {
    public:
        // One block. `mem` is the link (SharedLink::process(); null: never linked); `nowMs` the
        // steady clock. `in` sorted by sample; appends to `out` sorted by sample.
        void process (const TrackSettings& s, const Transport& t, LinkMemory* mem, int64_t nowMs, const MidiEvent* in, int numIn,
                      int numSamples, BlockEvents& out) noexcept
        {
            numSamples = numSamples > 0 ? numSamples : 0;
            clock.beginBlock (t, numSamples);
            const int first = out.size();

            if (resetRequested.exchange (false))
                releaseAll (0, out);
            if (wasPlaying && ! t.playing)
                releaseGenerated (0, out);
            wasPlaying = t.playing;

            bool scoreChanged = false;
            const bool linkedNow = s.enabled && s.link >= 1 && follower.read (mem, s.link, nowMs, scoreChanged);
            const int laneNow = s.lane < 0 ? 0 : (s.lane >= maxMelodyLanes ? maxMelodyLanes - 1 : s.lane);
            if ((! linkedNow && linked) || s.part != part || s.link != link || laneNow != melody.laneIndex())
            {
                releaseGenerated (0, out);
                chord = {};
                melody.setLane (laneNow, melodyChannel);   // nothing sounds now
            }
            linked = linkedNow;
            part = s.part;
            link = s.link;
            if (scoreChanged)
                timeline = follower.score().timeline;

            const LinkScore& score = follower.score();
            const bool syncPlay = linked && score.play != 0 && (SyncMode) score.sync == SyncMode::Sync && ! timeline.empty();
            following = syncPlay && clock.isPlaying();
            if (linked && s.part == TrackPart::Melody)
                LinkFollower::claimMelody (mem, s.link, laneNow, nowMs);
            if (linked && ! following)
                setChord (s, trackChordOf (follower.live()), 0, false, out);

            int i = 0;
            for (int seg = 0; seg < clock.numSegments(); ++seg)
            {
                const ClockSegment g = clock.segment (seg);
                const bool lastSeg = seg == clock.numSegments() - 1;
                triggers.clear();
                player.generate (PlayerSettings { syncPlay, SyncMode::Sync, score.loop != 0, score.startBar }, timeline, clock, seg,
                                 g.end - g.start, triggers, g.start);
                if (linked && s.part == TrackPart::Melody)
                {
                    melodyOut.clear();
                    melody.generate (player, timeline, clock.samplesPerQuarter(), g.start, g.end, melodyOut);
                    for (const auto& e : melodyOut)
                        pushMelody (s, e, out);
                }

                // The bass's strikes on the beat (Beats, Eighths), in this segment.
                const double step = s.rhythm == BassRhythm::Beats ? 1.0 : 0.5;
                const bool pulsing = linked && s.part == TrackPart::Bass && s.rhythm != BassRhythm::Hold && clock.isPlaying();
                double nextPulse = pulsing ? std::ceil (g.ppq / step - 1.0e-9) * step : HUGE_VAL;
                const double spq = clock.samplesPerQuarter();

                int k = 0;
                while (true)
                {
                    const bool haveIn = i < numIn && (lastSeg || clamp (in[i].sample, numSamples) < g.end);
                    const int inSample = haveIn ? clamp (in[i].sample, numSamples) : INT32_MAX;
                    const int trigSample = k < triggers.size() ? triggers[k].sample : INT32_MAX;
                    int pulseSample = INT32_MAX;
                    if (nextPulse != HUGE_VAL)
                    {
                        const double at = g.start + (nextPulse - g.ppq) * spq;
                        if (at < g.end)
                            pulseSample = (int) std::lround (at) < g.end ? (int) std::lround (at) : g.end - 1;
                        else
                            nextPulse = HUGE_VAL;
                    }
                    if (! haveIn && trigSample == INT32_MAX && pulseSample == INT32_MAX)
                        break;
                    // At one sample: the chord line, then the pulse, then the input.
                    if (trigSample <= pulseSample && trigSample <= inSample)
                    {
                        const auto& tr = triggers[k++];
                        if (tr.kind == TimelineTrigger::Chord)
                        {
                            const TrackChord c = tr.chord >= 0 && tr.chord < timeline.count ? trackChordOf (timeline.chords[(size_t) tr.chord], tr.chord)
                                                                                             : TrackChord {};
                            setChord (s, c, tr.sample, true, out);
                            if (pulseSample == tr.sample)
                                nextPulse += step;   // the chord's strike is this pulse
                        }
                    }
                    else if (pulseSample <= inSample)
                    {
                        if (bassSounding >= 0)
                            strikeBass (s, bassSounding, pulseSample, out);
                        nextPulse += step;
                    }
                    else
                        handleInput (s, in[i++], inSample, out);
                }
            }
            out.sortBySampleFrom (first);
        }

        // Everything it started ends now, and Fit's held notes too (bypass, a reset).
        void releaseAll (int sample, BlockEvents& out) noexcept
        {
            releaseGenerated (sample, out);
            for (int n = 0; n < 128; ++n)
            {
                if (fitCount[(size_t) n] > 0)
                    out.push (MidiEvent::noteOff (fitChannel[(size_t) n], n, sample));
                fitCount[(size_t) n] = 0;
            }
            fitMap.fill (-1);
            chord = {};
        }

        void requestReset() noexcept { resetRequested.store (true); }

        // For the editor (via the processor's atomics).
        bool isLinked() const noexcept { return linked; }
        bool isFollowingTimeline() const noexcept { return following; }
        const TrackChord& currentChord() const noexcept { return chord; }
        const LinkScore& score() const noexcept { return follower.score(); }
        int bassNote() const noexcept { return bassSounding; }
        double playhead() const noexcept { return player.playhead(); }

    private:
        static int clamp (int sample, int n) noexcept { return sample < 0 ? 0 : (sample >= n ? (n > 0 ? n - 1 : 0) : sample); }

        void setChord (const TrackSettings& s, const TrackChord& c, int sample, bool line, BlockEvents& out) noexcept
        {
            if (c == chord && ! line)
                return;
            chord = c;
            if (s.part != TrackPart::Bass || ! linked)
                return;
            const int pitch = c.valid() ? bassPitch (c, s.bassNote, s.bassOctave) : -1;
            if (pitch < 0)
                endBass (sample, out);
            else if (line || pitch != bassSounding)
                strikeBass (s, pitch, sample, out);
        }

        void strikeBass (const TrackSettings& s, int pitch, int sample, BlockEvents& out) noexcept
        {
            endBass (sample, out);
            const int v = s.velocity < 1 ? 1 : (s.velocity > 127 ? 127 : s.velocity);
            out.push (MidiEvent::noteOn (s.outputChannel, pitch, v, sample));
            bassSounding = pitch;
            bassChannel = s.outputChannel;
        }

        void endBass (int sample, BlockEvents& out) noexcept
        {
            if (bassSounding >= 0)
                out.push (MidiEvent::noteOff (bassChannel, bassSounding, sample));
            bassSounding = -1;
        }

        void pushMelody (const TrackSettings& s, const MidiEvent& e, BlockEvents& out) noexcept
        {
            if (! (e.isNoteOn() || e.isNoteOff()))
                return;
            const int note = e.note() + 12 * s.octave;
            if (note < 0 || note > 127)
                return;
            if (e.isNoteOn())
            {
                melodyNotes[(size_t) e.note()] = (int16_t) note;
                melodyChannels[(size_t) e.note()] = (uint8_t) s.outputChannel;
                out.push (MidiEvent::noteOn (s.outputChannel, note, e.velocity(), e.sample));
            }
            else
            {
                // Its note-on's pitch and channel, whatever changed since.
                const int was = melodyNotes[(size_t) e.note()];
                if (was >= 0)
                    out.push (MidiEvent::noteOff (melodyChannels[(size_t) e.note()], was, e.sample));
                melodyNotes[(size_t) e.note()] = -1;
            }
        }

        void handleInput (const TrackSettings& s, MidiEvent e, int sample, BlockEvents& out) noexcept
        {
            e.sample = sample;
            const bool fitting = linked && s.part == TrackPart::Fit;
            if (e.isNoteOn())
            {
                int to = e.note();
                if (fitting)
                {
                    const uint32_t mask = s.fitTo == FitTo::Key || ! chord.valid() ? scalePitchClasses (follower.score().key, (Scale) follower.score().scale)
                                                                                   : chord.mask;
                    to = fitNote (e.note(), mask);
                }
                const int from = e.note();
                if (fitMap[(size_t) from] >= 0)   // the same key again before its release
                    endFit (from, sample, out);
                fitMap[(size_t) from] = (int16_t) to;
                fitChannel[(size_t) to] = (uint8_t) e.channel();
                if (fitCount[(size_t) to]++ > 0)
                    out.push (MidiEvent::noteOff (e.channel(), to, sample));   // struck again
                out.push (MidiEvent::noteOn (e.channel(), to, e.velocity(), sample));
            }
            else if (e.isNoteOff())
            {
                if (fitMap[(size_t) e.note()] >= 0)
                    endFit (e.note(), sample, out);
                else
                    out.push (e);
            }
            else
                out.push (e);
        }

        void endFit (int from, int sample, BlockEvents& out) noexcept
        {
            const int to = fitMap[(size_t) from];
            fitMap[(size_t) from] = -1;
            if (to < 0)
                return;
            if (fitCount[(size_t) to] > 0 && --fitCount[(size_t) to] == 0)
                out.push (MidiEvent::noteOff (fitChannel[(size_t) to], to, sample));
        }

        // The bass and the melody end (the host stops, the link goes, the part changes).
        void releaseGenerated (int sample, BlockEvents& out) noexcept
        {
            endBass (sample, out);
            melodyOut.clear();
            melody.releaseAll (sample, melodyOut);
            for (const auto& e : melodyOut)
                if (e.isNoteOff() && melodyNotes[(size_t) e.note()] >= 0)
                {
                    out.push (MidiEvent::noteOff (melodyChannels[(size_t) e.note()], melodyNotes[(size_t) e.note()], sample));
                    melodyNotes[(size_t) e.note()] = -1;
                }
            melodyOut.clear();
            player.reset();
        }

        Clock clock;
        LinkFollower follower;
        Timeline timeline;
        ProgressionPlayer player;
        MelodyPlayer melody;
        TimelineTriggers<256> triggers;
        EventBuffer<512> melodyOut;
        TrackChord chord;
        TrackPart part = TrackPart::Melody;
        int link = -1;
        bool linked = false, following = false, wasPlaying = false;
        int bassSounding = -1, bassChannel = 0;
        std::array<int16_t, 128> melodyNotes = filled (-1);
        std::array<uint8_t, 128> melodyChannels {};
        std::array<int16_t, 128> fitMap = filled (-1);
        std::array<uint8_t, 128> fitCount {}, fitChannel {};
        std::atomic<bool> resetRequested { false };

        static std::array<int16_t, 128> filled (int16_t v) noexcept
        {
            std::array<int16_t, 128> a {};
            a.fill (v);
            return a;
        }
    };
}
