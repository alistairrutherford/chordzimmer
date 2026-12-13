// The link and ChordZimmer Track (1.8; LinkHub.h, SharedLink.h, TrackEngine.h): leading a link
// (claiming, taken, a stale leader replaced, letting go), the score and live records (read back,
// only when changed, never torn while another thread writes), the shared memory mapped twice,
// and a Track following a ChordEngine under the fake host: Bass on every chord line at every
// block size (sample for sample, across loop wraps), Melody (and the leader going quiet on
// channel 2), Fit to the chord and to the key, chords played from the keys (a block behind),
// the leader going away, Link Off. Expected notes worked out by hand (MIDI 36 = C1).
#include "FakeHost.h"
#include "core/engine/SharedLink.h"
#include "core/engine/TrackEngine.h"
#include "core/model/ChordSets.h"
#include "core/model/Melody.h"
#include <thread>

using namespace fakehost;
using testutil::check;

namespace
{
    ChordProgression prog (const std::string& numerals)
    {
        Pattern pat;
        std::string error;
        parseProgression (numerals, 0, pat, error);
        return progressionFromPattern (pat, "S");
    }

    // A leader (what ChordZimmerProcessor::lead does) and a Track, riding on a fake host.
    struct Rig
    {
        std::unique_ptr<LinkMemory> mem = std::make_unique<LinkMemory>();
        LinkLeader leader { 7 };
        LinkScore score;
        TrackEngine track;
        TrackSettings ts;
        double nowMs = 10000.0;
        bool leaderOn = true, trackFirst = false;
        LinkLeader::Status status;
        std::vector<Hit> hits;            // the Track's notes
        std::vector<MidiEvent> trackIn;   // keys into the Track (absolute samples in `sample`)
        std::vector<int64_t> trackInAt;
        int mainChannel2 = 0;             // the leader's melody notes on channel 2
        int mainChannel3 = 0;             // and on channel 3 (lane 2, 1.12)
        size_t nextIn = 0;

        Rig() { mem->ready(); }

        void attach (Host& h)
        {
            h.observe = [this, &h] (const Transport& t, int n, const BlockEvents& out)
            {
                for (const auto& e : out)
                    if (e.isNoteOn() && e.channel() == melodyChannel)
                        ++mainChannel2;
                    else if (e.isNoteOn() && e.channel() == melodyLaneChannel (1))
                        ++mainChannel3;
                if (trackFirst)
                    runTrack (h, t, n);
                lead (h, t);
                if (! trackFirst)
                    runTrack (h, t, n);
                nowMs += n * 1000.0 / t.sampleRate;
            };
        }

        void lead (Host& h, const Transport& t)
        {
            if (! leaderOn)
                return;
            const auto& s = h.settings;
            LinkScore next = score;
            next.timeline = h.engine->getTimeline();
            next.key = s.key;
            next.scale = (int) s.scale;
            next.startBar = s.startBar;
            next.play = s.enabled && s.play ? 1 : 0;
            next.sync = (uint8_t) s.sync;
            next.loop = s.loop ? 1 : 0;
            const bool changed = next != score;
            score = next;
            LinkLive live;
            int lowest = -1;
            for (int note = 0; note < 128; ++note)
                if (h.engine->getVoices().isSounding (note))
                {
                    live.mask |= 1u << (note % 12);
                    if (lowest < 0)
                        lowest = note;
                }
            live.lowest = (int8_t) (lowest >= 0 ? lowest % 12 : -1);
            live.hostPlaying = t.playing ? 1 : 0;
            status = leader.publish (mem.get(), 1, (int64_t) nowMs, score, changed, live);
            h.settings.melodyLanes = 0xfu & ~status.lanesTaken;
        }

        void runTrack (Host& h, const Transport& t, int n)
        {
            std::vector<MidiEvent> in;
            const int64_t start = h.pos;
            while (nextIn < trackIn.size() && trackInAt[nextIn] < start + n)
            {
                auto e = trackIn[nextIn];
                e.sample = (int) (trackInAt[nextIn] - start);
                in.push_back (e);
                ++nextIn;
            }
            BlockEvents out;
            track.process (ts, t, mem.get(), (int64_t) nowMs, in.data(), (int) in.size(), n, out);
            for (const auto& e : out)
                if (e.isNoteOn() || e.isNoteOff())
                    hits.push_back ({ start + e.sample, e.note(), e.isNoteOn(), e.isNoteOn() ? e.velocity() : 0 });
        }

        void key (int64_t at, int note, bool down)
        {
            trackIn.push_back (down ? MidiEvent::noteOn (0, note, 90, 0) : MidiEvent::noteOff (0, note, 0));
            trackInAt.push_back (at);
        }

        bool clean() const
        {
            std::array<int, 128> on {};
            for (const auto& x : hits)
                on[(size_t) x.note] += x.on ? 1 : -1;
            for (int v : on)
                if (v != 0)
                    return false;
            return true;
        }
    };

    std::string mask (uint32_t m)
    {
        static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        std::string s;
        for (int i = 0; i < 12; ++i)
            if (m >> i & 1u)
                s += (s.empty() ? "" : " ") + std::string (names[i]);
        return s;
    }
}

int main()
{
    std::cout << "== leading a link ==\n";
    {
        LinkMemory mem;
        check (mem.ready() && mem.ready(), "a fresh link memory sets up once, and checks out after");
        LinkLeader a (1), b (2);
        LinkScore sc;
        LinkLive lv;
        auto sa = a.publish (&mem, 1, 1000, sc, true, lv);
        auto sb = b.publish (&mem, 1, 1000, sc, true, lv);
        check (sa.state == LinkLeader::State::Leading && sb.state == LinkLeader::State::Taken && a.heldLink() == 1 && b.heldLink() == 0,
               "the first ChordZimmer on link A leads it; a second is told it's taken");
        sb = b.publish (&mem, 1, 1000 + LinkLeader::staleMs, sc, false, lv);
        check (sb.state == LinkLeader::State::Taken, "still taken while the leader's heartbeat is fresh (1.5 s)");
        sb = b.publish (&mem, 1, 1001 + LinkLeader::staleMs, sc, false, lv);
        check (sb.state == LinkLeader::State::Leading, "a leader silent for over 1.5 s (deleted, bypassed) is replaced");
        sa = a.publish (&mem, 1, 1002 + LinkLeader::staleMs, sc, false, lv);
        check (sa.state == LinkLeader::State::Taken && b.publish (&mem, 2, 1003 + LinkLeader::staleMs, sc, false, lv).state == LinkLeader::State::Leading
                   && a.publish (&mem, 1, 1004 + LinkLeader::staleMs, sc, false, lv).state == LinkLeader::State::Leading,
               "the old one finds it taken; when the new one moves to B, A is free again");
        a.leave (&mem);
        check (mem.groups[0].owner.load() == 0 && a.publish (&mem, 0, 3000, sc, false, lv).state == LinkLeader::State::Off,
               "letting go frees the link; Link Off leads nothing");
    }

    std::cout << "== the score and the live record ==\n";
    {
        LinkMemory mem;
        mem.ready();
        LinkLeader l (5);
        LinkFollower f;
        LinkScore sc;
        sc.timeline = makeTimeline (prog ("I V"));
        sc.key = 7;
        sc.play = 1;
        LinkLive lv;
        lv.mask = 0x91;
        bool changed = false;
        check (! f.read (&mem, 1, 100, changed), "no leader: not linked");
        l.publish (&mem, 1, 100, sc, true, lv);
        check (f.read (&mem, 1, 120, changed) && changed && f.score() == sc && f.live().mask == 0x91,
               "a leader's score and live record read back (" + mask (f.live().mask) + ")");
        lv.mask = 0x84;
        l.publish (&mem, 1, 140, sc, false, lv);
        check (f.read (&mem, 1, 150, changed) && ! changed && f.live().mask == 0x84, "the live record every block; the score only when it changed");
        sc.key = 2;
        l.publish (&mem, 1, 160, sc, true, lv);
        check (f.read (&mem, 1, 170, changed) && changed && f.score().key == 2, "a changed score is read again");
        check (! f.read (&mem, 1, 170 + LinkLeader::staleMs + 1, changed) && ! f.isLinked(), "a leader gone quiet: unlinked");
        check (mem.groups[0].followerBeat.load() == 170 + LinkLeader::staleMs + 1
                   && l.publish (&mem, 1, 180 + LinkLeader::staleMs, sc, false, lv).followed,
               "the leader sees a Track follows");
    }

    {
        // A writer thread hammering the score while another reads: every copy taken is whole.
        LinkMemory mem;
        mem.ready();
        std::atomic<bool> stop { false };
        std::thread writer ([&]
        {
            LinkLeader l (9);
            LinkScore sc;
            LinkLive lv;
            for (int32_t i = 1; ! stop.load(); ++i)
            {
                sc.key = i;
                sc.startBar = i;
                sc.timeline.count = i % 200;
                sc.timeline.total = i;
                sc.timeline.chords[(size_t) (i % 256)].start = i;
                sc.timeline.melody[511].start = i;
                l.publish (&mem, 1, 1000, sc, true, lv);
            }
        });
        LinkFollower f;
        int reads = 0, torn = 0;
        const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds (300);
        while (std::chrono::steady_clock::now() < until)
        {
            bool changed = false;
            if (f.read (&mem, 1, 1000, changed) && changed)
            {
                const auto& s = f.score();
                ++reads;
                if (s.startBar != s.key || s.timeline.total != s.key || s.timeline.count != s.key % 200 || s.timeline.melody[511].start != s.key
                    || s.timeline.chords[(size_t) (s.key % 256)].start != s.key)
                    ++torn;
            }
        }
        stop = true;
        writer.join();
        check (reads > 10 && torn == 0, "a score read while another thread writes it is never torn (" + std::to_string (reads) + " reads, "
                                            + std::to_string (torn) + " torn)");
    }

    std::cout << "== the shared memory ==\n";
    {
        const std::string name = "/czlinktest." + std::to_string (getpid());
        auto* one = SharedLink::map (name);
        auto* two = SharedLink::map (name);
        bool same = false;
        if (one != nullptr && two != nullptr && one != two)
        {
            LinkLeader l (3);
            LinkScore sc;
            sc.key = 11;
            LinkLive lv;
            l.publish (one, 2, 500, sc, true, lv);
            LinkFollower f;
            bool changed = false;
            same = f.read (two, 2, 510, changed) && f.score().key == 11;
            l.leave (one);
            munmap (one, sizeof (LinkMemory));
            munmap (two, sizeof (LinkMemory));
        }
        shm_unlink (name.c_str());
        check (same, "two mappings of one name (as two plug-ins have) see the same link");
        check (SharedLink::process() != nullptr && SharedLink::process() == SharedLink::process(), "this binary's link is mapped once");
    }

    std::cout << "== a Track following the timeline ==\n";
    // I vi IV V a bar each, looping; Bass in octave 1: C1 A1 F1 G1 on the chord lines.
    const auto song = prog ("I vi IV V");
    sweep ("Bass: every chord line on the leader's sample, over two loops and a half", [&] (const Config& c, int64_t& worst)
    {
        Host h (c.rate, c.bpm);
        h.engine->setTimeline (makeTimeline (song));
        h.settings.play = true;
        Rig rig;
        rig.ts.part = TrackPart::Bass;
        rig.attach (h);
        h.run (h.at (38.0), c.block);
        const int64_t stopAt = h.pos;
        h.stop (c.block);
        Expect e (h.spq());
        const int bass[4] = { 36, 45, 41, 43 };
        for (int bar = 0; bar < 10; ++bar)
        {
            e.on (bar * 4.0, bass[bar % 4]);
            if (bar < 9)
                e.off ((bar + 1) * 4.0, bass[bar % 4]);
        }
        e.offAt (stopAt, bass[9 % 4]);
        auto why = compare (rig.hits, e.hits, worst, 0);
        if (! rig.clean())
            why += " notes left on";
        return why;
    });

    {
        // The Track processing before the leader in each block: the same (it doesn't wait for it).
        Host h (48000.0, 120.0);
        h.engine->setTimeline (makeTimeline (song));
        h.settings.play = true;
        Rig rig;
        rig.ts.part = TrackPart::Bass;
        rig.ts.bassNote = BassNote::Root;
        rig.ts.bassOctave = 2;
        rig.ts.rhythm = BassRhythm::Beats;
        rig.trackFirst = true;
        rig.attach (h);
        h.run (h.at (0.5), 256);          // the first block: no score yet
        h.run (h.at (8.5), 256);
        Expect e (h.spq());
        for (int beat = 4; beat < 8; ++beat)
            e.note (beat, beat + 1, 57);  // vi: A2 every beat
        std::vector<Hit> bar2;
        for (const auto& x : rig.hits)
            if (x.note == 57)
                bar2.push_back (x);
        int64_t worst = 0;
        const auto why = compare (bar2, e.hits, worst, 0);
        check (why.empty(), "processed before the leader, Root in octave 2 struck every beat: A2 on beats 5-8, on the sample" + why);
    }

    std::cout << "== Melody, Fit ==\n";
    {
        auto withTune = song;
        withTune.melody = { { 0, 96, 72, 100 }, { 192, 192, 76, 80 } };
        Host h (48000.0, 120.0);
        h.engine->setTimeline (makeTimeline (withTune));
        h.settings.play = true;
        h.settings.loop = false;
        Rig rig;
        rig.ts.part = TrackPart::Melody;
        rig.ts.octave = -1;
        rig.attach (h);
        h.run (h.at (4.0), 128);
        Expect e (h.spq());
        e.note (0.0, 1.0, 60);
        e.note (2.0, 4.0, 64, 80);
        int64_t worst = 0;
        const auto why = compare (rig.hits, e.hits, worst, 1);
        check (why.empty() && rig.status.lanesTaken == 1u && rig.mainChannel2 <= 1,
               "Melody: the lane an octave down on the Track's channel; the leader stops sending it on channel 2 a block later ("
                   + std::to_string (rig.mainChannel2) + " sent)" + why);
    }
    {
        // 1.12: a Track on Lane 2 plays lane 2; the leader keeps lane 1 on channel 2 and stops
        // sending lane 2 on channel 3.
        auto withLanes = song;
        withLanes.melody = { { 0, 96, 72, 100, 0 }, { 0, 192, 79, 90, 1 }, { 192, 96, 81, 70, 1 }, { 384, 96, 74, 100, 0 } };
        Host h (48000.0, 120.0);
        h.engine->setTimeline (makeTimeline (withLanes));
        h.settings.play = true;
        h.settings.loop = false;
        Rig rig;
        rig.ts.part = TrackPart::Melody;
        rig.ts.lane = 1;
        rig.attach (h);
        h.run (h.at (6.0), 128);
        Expect e (h.spq());
        e.note (0.0, 2.0, 79, 90);
        e.note (2.0, 3.0, 81, 70);
        int64_t worst = 0;
        const auto why = compare (rig.hits, e.hits, worst, 1);
        check (why.empty() && rig.status.lanesTaken == 2u && rig.mainChannel2 == 2 && rig.mainChannel3 <= 1,
               "Lane 2 on the Track: its two notes there; the leader still plays lane 1 on channel 2 (" + std::to_string (rig.mainChannel2)
                   + " notes) and stops lane 2 on channel 3 a block later (" + std::to_string (rig.mainChannel3) + " sent)" + why);
    }
    {
        Host h (48000.0, 120.0);
        h.engine->setTimeline (makeTimeline (song));
        h.settings.play = true;
        Rig rig;
        rig.ts.part = TrackPart::Fit;
        rig.key (h.at (0.5), 61, true);   // over C: C#4 → C4 (a semitone either way: the lower)
        rig.key (h.at (0.75), 61, false);
        rig.key (h.at (1.0), 66, true);   // F#4 → G4
        rig.key (h.at (1.5), 66, false);
        rig.key (h.at (4.5), 62, true);   // over Am: D4 → C4 (C and E a tone away: the lower)
        rig.key (h.at (5.0), 62, false);
        rig.attach (h);
        h.run (h.at (6.0), 256);
        Expect e (h.spq());
        e.note (0.5, 0.75, 60, 90);
        e.note (1.0, 1.5, 67, 90);
        e.note (4.5, 5.0, 60, 90);
        int64_t worst = 0;
        auto why = compare (rig.hits, e.hits, worst, 0);
        check (why.empty(), "Fit to the chord: C#4 to C4 and F#4 to G4 over C, D4 to C4 over Am; each release follows its note" + why);
    }
    {
        Host h (48000.0, 120.0);
        h.engine->setTimeline (makeTimeline (song));
        h.settings.play = true;
        h.settings.key = 2;               // D major: F# and C# in it
        Rig rig;
        rig.ts.part = TrackPart::Fit;
        rig.ts.fitTo = FitTo::Key;
        rig.key (h.at (0.5), 60, true);   // C4 → B3 (C#4 and B3 a semitone away: the lower)
        rig.key (h.at (0.6), 65, true);   // F4 → E4
        rig.key (h.at (1.0), 60, false);
        rig.key (h.at (1.0), 65, false);
        rig.attach (h);
        h.run (h.at (2.0), 256);
        Expect e (h.spq());
        e.note (0.5, 1.0, 59, 90);
        e.note (0.6, 1.0, 64, 90);
        int64_t worst = 0;
        const auto why = compare (rig.hits, e.hits, worst, 0);
        check (why.empty(), "Fit to the key (the leader's D major): C4 to B3, F4 to E4" + why);
    }

    std::cout << "== chords from the keys, the leader going ==\n";
    {
        // No timeline playing: the leader's keys. A Track playing Bass follows at the start of the
        // block the leader published it in, or the next (whichever of the two runs first).
        Host h (48000.0, 120.0);
        h.engine->setTimeline (makeTimeline (song));
        h.settings.play = false;
        Rig rig;
        rig.ts.part = TrackPart::Bass;
        rig.attach (h);
        h.key (1.0, 69, true);            // A: vi in C (Am)
        h.key (3.0, 69, false);
        h.run (h.at (4.0), 512);
        bool onLate = false, offLate = false;
        for (const auto& x : rig.hits)
        {
            if (x.on && x.note == 45 && std::llabs (x.sample - h.at (1.0)) < 512)
                onLate = true;
            if (! x.on && x.note == 45 && std::llabs (x.sample - h.at (3.0)) < 512)
                offLate = true;
        }
        check (onLate && offLate && rig.clean() && rig.track.currentChord().mask == 0,
               "Bass under a chord played on the leader's keys (Am: A1), within a block of it, until it's let go");
    }
    {
        Host h (48000.0, 120.0);
        h.engine->setTimeline (makeTimeline (song));
        h.settings.play = true;
        Rig rig;
        rig.ts.part = TrackPart::Bass;
        rig.attach (h);
        h.run (h.at (2.0), 256);
        const bool linkedThen = rig.track.isLinked() && rig.track.isFollowingTimeline();
        rig.leaderOn = false;             // the leader deleted: its heartbeat stops
        h.run (h.at (8.0), 256);          // 3 s at 120 BPM: past 1.5 s
        int64_t offAt = -1;
        for (const auto& x : rig.hits)
            if (! x.on)
                offAt = x.sample;
        check (linkedThen && ! rig.track.isLinked() && rig.clean() && offAt > h.at (2.0) + h.at (2.0),
               "the leader gone: after 1.5 s the Track unlinks and its note ends");
    }
    {
        Host h (48000.0, 120.0);
        h.engine->setTimeline (makeTimeline (song));
        h.settings.play = true;
        Rig rig;
        rig.ts.part = TrackPart::Fit;
        rig.ts.link = 0;
        rig.key (h.at (0.5), 61, true);
        rig.key (h.at (1.0), 61, false);
        rig.attach (h);
        h.run (h.at (2.0), 256);
        check (rig.hits.size() == 2 && rig.hits[0].note == 61 && ! rig.track.isLinked() && ! rig.status.followed,
               "Link Off: the keys pass through unchanged");
    }
    return testutil::finish ("test_link");
}
