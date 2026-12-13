// Melody lanes' tests (1.12, Progression.h, Melody.h, MelodyPlayer.h, ChordEngine.h): notes of
// different lanes side by side (a pitch overlapping in two lanes, each lane's own limit), the
// saved text (czp2 kept for a melody all in lane 1, czp3 with the lane on every melody token,
// strict reading), the edits that take a lane (clear, keep ghosts, a box, paste, the drag-out),
// the Timeline carrying every lane, and playback through the engine under the fake host: each
// lane on its own channel (lane 1 on 2, lane 2 on 3 …), a lane switched off (a Track plays it)
// silent while the others play, at every block size. Every expected note and text was worked out
// by hand.
#include "FakeHost.h"
#include "core/model/ChordSets.h"
#include "core/model/Melody.h"

using namespace fakehost;
using testutil::check;

namespace
{
    ChordProgression prog (const std::string& numerals, int key = 0)
    {
        Pattern pat;
        std::string error;
        parseProgression (numerals, key, pat, error);
        return progressionFromPattern (pat, "S");
    }

    MelodyNote note (int start, int ticks, int pitch, int lane = 0, int velocity = 100)
    {
        return { start, ticks, (uint8_t) pitch, (uint8_t) velocity, (uint8_t) lane };
    }

    std::string notesText (const std::vector<MelodyNote>& notes)
    {
        std::string s;
        for (const auto& n : notes)
            s += (s.empty() ? "" : " ") + std::to_string (n.start) + "+" + std::to_string (n.ticks) + ":" + std::to_string ((int) n.pitch) + "/"
               + std::to_string ((int) n.lane + 1);
        return s;
    }

    // The engine's melody notes while a host plays, by channel.
    struct ChannelHits
    {
        std::array<std::vector<Hit>, 16> hits;

        void attach (Host& h)
        {
            h.observe = [this, &h] (const Transport&, int, const BlockEvents& out)
            {
                for (const auto& e : out)
                    if ((e.isNoteOn() || e.isNoteOff()) && e.channel() >= melodyChannel)
                        hits[(size_t) e.channel()].push_back ({ h.pos + e.sample, e.note(), e.isNoteOn(), e.isNoteOn() ? e.velocity() : 0 });
            };
        }
    };
}

int main()
{
    std::cout << "== lanes side by side ==\n";
    {
        auto p = prog ("I V");
        check (addMelodyNote (p, note (0, 192, 72, 0)) == 0 && addMelodyNote (p, note (96, 192, 72, 1)) == 1,
               "a note of one pitch overlapping another in a different lane: both kept");
        check (notesText (p.melody) == "0+192:72/1 96+192:72/2", "both as they were: " + notesText (p.melody));
        addMelodyNote (p, note (96, 96, 72, 0));
        check (notesText (p.melody) == "0+96:72/1 96+96:72/1 96+192:72/2",
               "in its own lane a note cuts the earlier one short; lane 2's stays whole: " + notesText (p.melody));
        check (melodyLaneCount (p, 0) == 2 && melodyLaneCount (p, 1) == 1 && melodyLanesUsed (p) == 3u, "two notes in lane 1, one in lane 2");
        check (findMelodyNote (p, note (96, 1, 72, 1)) == 2 && findMelodyNote (p, note (96, 1, 72, 3)) == -1,
               "a note is found by its start, pitch and lane");

        ChordProgression q;
        for (int i = 0; i < maxMelodyNotes; ++i)
            addMelodyNote (q, note (i * 24, 24, 60, 0));
        check (addMelodyNote (q, note (0, 24, 61, 0)) == -1, "lane 1 holds 512 notes at most");
        check (addMelodyNote (q, note (0, 24, 61, 1)) >= 0 && melodyLaneCount (q, 1) == 1, "lane 2 still takes notes beside a full lane 1");
        auto clamped = note (0, 24, 61, 9);
        check (addMelodyNote (q, clamped) >= 0 && melodyLaneCount (q, maxMelodyLanes - 1) == 1, "a lane past the last is the last");
    }

    std::cout << "== the saved text ==\n";
    {
        auto p = prog ("I");
        p.melody = { note (0, 96, 72, 0), note (96, 96, 76, 0) };
        const auto one = progressionToText (p);
        check (one.rfind ("czp2 ", 0) == 0 && one.find ("M:0:96:72:100 ") != std::string::npos && one.find ("M:96:96:76:100") != std::string::npos
                   && one.find (":100:0") == std::string::npos,
               "a melody all in lane 1 stays czp2, its tokens as before 1.12: " + one);

        p.melody = { note (0, 96, 72, 0), note (0, 96, 72, 1), note (96, 48, 55, 3, 90) };
        const auto text = progressionToText (p);
        check (text.rfind ("czp3 ", 0) == 0 && text.find ("M:0:96:72:100:0 M:0:96:72:100:1 M:96:48:55:90:3") != std::string::npos,
               "with lane 2 or 4 in use: czp3, every melody token with its lane last: " + text);
        ChordProgression back;
        check (progressionFromText (text, back) && back == p, "czp3 reads back the same");

        p.ghosts = { note (0, 48, 79) };
        const auto withGhosts = progressionToText (p);
        check (withGhosts.find (" G:0:48:79:100") != std::string::npos && withGhosts.find ("G:0:48:79:100:") == std::string::npos,
               "ghost notes keep their four fields in czp3");
        check (progressionFromText (withGhosts, back) && back == p, "and read back the same");

        const auto chords = one.substr (5, one.find (" M:") - 5);
        const auto reads = [&] (const std::string& t)
        {
            ChordProgression x;
            return progressionFromText (t, x);
        };
        check (reads ("czp3 " + chords + " M:0:96:72:100:0 M:0:96:72:100:1"), "a hand-made czp3 text reads");
        check (! reads ("czp3 " + chords + " M:0:96:72:100:0"), "czp3 with every note in lane 1 is refused (it'd be czp2)");
        check (! reads ("czp3 " + chords + " M:0:96:72:100 M:0:96:72:100:1"), "czp3 with a token missing its lane is refused");
        check (! reads ("czp3 " + chords + " M:0:96:72:100:4"), "lane 5 is refused");
        check (! reads ("czp2 " + chords + " M:0:96:72:100:1"), "czp2 with a lane field is refused");
        check (! reads ("czp3 " + chords + " M:0:96:72:100:1 M:0:96:72:100:0"), "the order (start, pitch, lane) is kept");

        std::string full = "czp3 " + chords;
        for (int i = 0; i < maxMelodyNotes; ++i)
            full += " M:" + std::to_string (i * 24) + ":24:60:100:0 M:" + std::to_string (i * 24) + ":24:60:100:1";
        check (reads (full), "512 notes in each of two lanes read");
        check (! reads (full + " M:" + std::to_string (maxMelodyNotes * 24) + ":24:60:100:1"), "a 513th note in one lane is refused");
    }

    std::cout << "== edits that take a lane ==\n";
    {
        auto p = prog ("I V");
        p.melody = { note (0, 96, 72, 0), note (0, 96, 76, 1), note (192, 96, 79, 1) };
        auto q = p;
        check (clearMelody (q, 1) && notesText (q.melody) == "0+96:72/1", "Clear lane 2 leaves lane 1: " + notesText (q.melody));
        check (! clearMelody (q, 2), "clearing an empty lane changes nothing");
        q = p;
        check (clearMelody (q) && q.melody.empty(), "every lane cleared");

        check (notesText (melodyNotesIn (p, 0, 400, 0, 127, 1)) == "0+96:76/2 192+96:79/2" && melodyNotesIn (p, 0, 400, 0, 127, 2).empty(),
               "a box picks the lane edited's notes only");

        q = p;
        q.ghosts = { note (0, 96, 72), note (96, 96, 74) };
        check (keepGhosts (q, 2) && q.ghosts.empty() && notesText (q.melody) == "0+96:72/1 0+96:72/3 0+96:76/2 96+96:74/3 192+96:79/2",
               "Keep ghost notes puts them in the lane edited (lane 3), beside lane 1's C5: " + notesText (q.melody));

        q = p;
        const auto clip = copyMelodyNotes (q, { note (0, 96, 76, 1), note (192, 96, 79, 1) });
        const auto pasted = pasteMelodyNotes (q, clip, 384, 3);
        check (notesText (pasted) == "384+96:76/4 576+96:79/4", "a paste into lane 4 lands there: " + notesText (pasted));
        const auto again = pasteMelodyNotes (q, clip, 768);
        check (notesText (again) == "768+96:76/2 960+96:79/2", "without a lane, notes keep theirs: " + notesText (again));

        q = p;
        const auto moved = moveMelodyNotes (q, { note (0, 96, 76, 1) }, 96, 0);
        check (notesText (moved) == "96+96:76/2" && melodyLaneCount (q, 1) == 2, "a moved note keeps its lane: " + notesText (moved));

        const auto song = renderMelody (p, 120.0, 4, 4, "Melody 2", 1);
        check (song.notes.size() == 2 && song.notes[0].pitch == 76 && song.notes[1].pitch == 79 && song.name == "Melody 2",
               "the drag-out of lane 2: its two notes only");
        check (renderMelody (p, 120.0).notes.size() == 3, "without a lane, every note");
    }

    std::cout << "== the Timeline ==\n";
    {
        auto p = prog ("I");
        for (int i = 0; i < maxMelodyNotes; ++i)
        {
            p.melody.push_back (note (i * 24, 24, 60, 0));
            p.melody.push_back (note (i * 24, 24, 60, 2));
        }
        const auto t = makeTimeline (p);
        check (t.melodyCount == 2 * maxMelodyNotes && t.melody[1].lane == 2 && t.melody[0].lane == 0,
               "every lane's notes, with their lanes (" + std::to_string (t.melodyCount) + ")");
    }

    std::cout << "== playback ==\n";
    // A bar of C looping: lane 1 C5 on beat 1, lane 2 C5 too (another channel), lane 4 G3 on beat 3.
    auto loopBar = prog ("I");
    loopBar.melody = { note (0, 96, 72, 0), note (0, 192, 72, 1, 90), note (192, 96, 55, 3, 80) };
    for (const unsigned lanes : { 0xfu, 0xdu })
    {
        const bool lane2 = (lanes & 2u) != 0;
        sweep (lane2 ? "every lane on its own channel: lane 1 on 2, lane 2 on 3, lane 4 on 5"
                     : "lane 2 off (a Track plays it): nothing on channel 3, lanes 1 and 4 as before",
               [&] (const Config& c, int64_t& worst)
        {
            Host h (c.rate, c.bpm);
            h.engine->setTimeline (makeTimeline (loopBar));
            h.settings.play = true;
            h.settings.melodyLanes = lanes;
            ChannelHits m;
            m.attach (h);
            h.run (h.at (7.5), c.block);   // short of the third pass
            h.stop (c.block);
            std::string why;
            worst = 0;
            for (int ch = melodyChannel; ch < melodyChannel + maxMelodyLanes; ++ch)
            {
                Expect e (h.spq());
                for (int k = 0; k < 2; ++k)
                {
                    const double b = 4.0 * k;
                    if (ch == melodyLaneChannel (0))
                        e.note (b, b + 1.0, 72);
                    if (ch == melodyLaneChannel (1) && lane2)
                        e.note (b, b + 2.0, 72, 90);
                    if (ch == melodyLaneChannel (3))
                        e.note (b + 2.0, b + 3.0, 55, 80);
                }
                int64_t w = 0;
                const auto d = compare (m.hits[(size_t) ch], e.hits, w);
                if (! d.empty())
                    why += " channel " + std::to_string (ch + 1) + ":" + d;
                worst = std::max (worst, w);
            }
            if (! h.clean())
                why += " notes left sounding";
            return why;
        });
    }
    {
        // Switching a lane off while its note sounds ends it at once.
        Host h (48000.0, 120.0);
        h.engine->setTimeline (makeTimeline (loopBar));
        h.settings.play = true;
        ChannelHits m;
        m.attach (h);
        h.run (h.at (1.0), 128);
        h.settings.melodyLanes = 0xdu;
        const int64_t offAt = h.pos;
        h.run (h.at (4.5), 128);
        Expect e (h.spq());
        e.on (0.0, 72, 90);
        e.offAt (offAt, 72);
        int64_t worst = 0;
        const auto why = compare (m.hits[(size_t) melodyLaneChannel (1)], e.hits, worst, 0);
        check (why.empty(), "lane 2 switched off mid-note: it ends on the block's first sample, and stays silent" + why);
        h.stop (128);
        check (h.clean(), "nothing left sounding");
    }
    return testutil::finish ("test_lanes");
}
