// The melody lane's tests (1.7, Melody.h, MelodyPlayer.h): the saved text (czp1 kept without
// notes, czp2 with them, strict reading), the edits (overlaps of one pitch, limits), ghost notes
// from a MIDI file (drums left out), each note's role over its chord, the drag-out render, and
// playback through the engine on MIDI channel 2 under the fake host: Sync with a loop wrap at
// every block size, a note held over the wrap, Preview played once to the end, Play off, and a
// locate. Every expected note and text was worked out by hand.
#include "FakeHost.h"
#include "core/model/ChordSets.h"
#include "core/model/Melody.h"
#include "core/model/TimelineLayout.h"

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

    std::string notesText (const std::vector<MelodyNote>& notes)
    {
        std::string s;
        for (const auto& n : notes)
            s += (s.empty() ? "" : " ") + std::to_string (n.start) + "+" + std::to_string (n.ticks) + ":" + std::to_string ((int) n.pitch);
        return s;
    }

    MelodyNote note (int start, int ticks, int pitch, int velocity = 100)
    {
        return { start, ticks, (uint8_t) pitch, (uint8_t) velocity };
    }

    // The engine's channel-2 notes while a host plays.
    struct MelodyHits
    {
        std::vector<Hit> hits;
        int otherChannel = 0;             // melody pitches on another channel (none expected)

        void attach (Host& h)
        {
            h.observe = [this, &h] (const Transport&, int, const BlockEvents& out)
            {
                for (const auto& e : out)
                {
                    if (! (e.isNoteOn() || e.isNoteOff()))
                        continue;
                    if (e.channel() == melodyChannel)
                        hits.push_back ({ h.pos + e.sample, e.note(), e.isNoteOn(), e.isNoteOn() ? e.velocity() : 0 });
                    else if (e.note() >= 70)
                        ++otherChannel;
                }
            };
        }
    };
}

int main()
{
    std::cout << "== the saved text ==\n";
    auto p = prog ("I V");
    check (progressionToText (p).rfind ("czp1 ", 0) == 0, "without notes the text stays czp1");
    p.melody = { note (0, 96, 72), note (96, 192, 76, 90) };
    p.ghosts = { note (0, 48, 79, 64) };
    const auto text = progressionToText (p);
    ChordProgression back;
    check (text.rfind ("czp2 ", 0) == 0 && text.find (" M:0:96:72:100 M:96:192:76:90 G:0:48:79:64") != std::string::npos
               && progressionFromText (text, back) && back == p,
           "with notes: czp2, M: then G: tokens after the sections; read back the same");
    const auto bad = [&] (const std::string& t) { ChordProgression q; return ! progressionFromText (t, q); };
    const std::string head = "czp2 S:0:S C:0:0.4.7:384:0:0:-1";
    check (bad ("czp1 S:0:S C:0:0.4.7:384:0:0:-1 M:0:96:72:100") && bad (head) && bad (head + " M:96:96:72:100 M:0:96:72:100")
               && bad (head + " M:0:96:72:100 M:0:96:72:100") && bad (head + " G:0:96:72:100 M:96:96:72:100")
               && bad (head + " M:0:0:72:100") && bad (head + " M:0:96:128:100") && bad (head + " M:0:96:72:0") && bad (head + " M:-1:96:72:100")
               && bad (head + " M:0:96:72"),
           "rejected: notes in czp1, czp2 without notes, out of order, repeated, M after G, a zero length, pitch 128, velocity 0, "
           "a negative start, a missing field");
    ChordProgression onlyMelody;
    onlyMelody.melody = { note (0, 96, 60) };
    check (progressionFromText (progressionToText (onlyMelody), back) && back == onlyMelody, "a melody with no chords reads back");

    std::cout << "== edits ==\n";
    ChordProgression q = prog ("I");
    check (addMelodyNote (q, note (96, 96, 72)) == 0 && addMelodyNote (q, note (0, 96, 76)) == 0 && notesText (q.melody) == "0+96:76 96+96:72",
           "added notes stay in order (" + notesText (q.melody) + ")");
    check (addMelodyNote (q, note (48, 96, 76)) == 1 && notesText (q.melody) == "0+48:76 48+96:76 96+96:72",
           "a note over the end of one of its pitch cuts that one short (" + notesText (q.melody) + ")");
    check (addMelodyNote (q, note (0, 192, 76)) == 0 && notesText (q.melody) == "0+192:76 96+96:72",
           "one over notes of its pitch starting inside it replaces them (" + notesText (q.melody) + ")");
    check (moveMelodyNote (q, 0, 192, 79) == 1 && notesText (q.melody) == "96+96:72 192+192:79", "moved: start and pitch (" + notesText (q.melody) + ")");
    check (resizeMelodyNote (q, 0, 144) == 0 && notesText (q.melody) == "96+144:72" + std::string (" 192+192:79") && resizeMelodyNote (q, 9, 10) == -1,
           "resized; a bad index does nothing");
    check (moveMelodyNote (q, 1, 96, 72) == 0 && notesText (q.melody) == "96+192:72", "moved onto another of its pitch: it replaces it");
    check (removeMelodyNote (q, 0) && q.melody.empty() && ! removeMelodyNote (q, 0), "removed; nothing left to remove");
    for (int i = 0; i < maxMelodyNotes; ++i)
        addMelodyNote (q, note (i * 24, 24, 60));
    check ((int) q.melody.size() == maxMelodyNotes && addMelodyNote (q, note (0, 24, 61)) == -1, "512 notes at most");
    check (clearMelody (q) && q.melody.empty() && ! clearMelody (q), "Clear melody");
    q.ghosts = { note (0, 96, 72), note (0, 96, 76), note (96, 96, 74) };
    addMelodyNote (q, note (48, 96, 72));
    check (keepGhosts (q) && q.ghosts.empty() && notesText (q.melody) == "0+96:72 0+96:76 96+96:74",
           "Keep ghost notes: they become the melody, over the melody notes they overlap (" + notesText (q.melody) + ")");
    q.ghosts = { note (0, 96, 72) };
    check (clearGhosts (q) && q.ghosts.empty() && ! clearGhosts (q) && ! keepGhosts (q), "Clear ghost notes");

    std::cout << "== ghost notes from a file ==\n";
    MidiSong song;
    song.ppq = 480;
    song.notes = { { 0, 480, 72, 100, 0, 0 }, { 240, 960, 72, 90, 0, 0 }, { 480, 720, 76, 80, 0, 0 }, { 480, 720, 76, 70, 1, 0 },
                   { 0, 60, 36, 100, 9, 0 }, { 480, 540, 38, 100, 9, 0 } };
    const auto g = ghostsFromSong (song, 384);
    check (notesText (g.notes) == "384+48:72 432+144:72 480+48:76" && g.drumNotes == 2 && g.dropped == 1,
           "a file's notes from bar 2: ppq 480 to 96 a beat; the held C5 cut where it repeats; the same E5 twice once; the drums out ("
               + notesText (g.notes) + ")");

    std::cout << "== roles and the drag-out ==\n";
    auto r = prog ("I V");     // C for a bar, then G
    const auto role = [&] (int start, int pitch) { return melodyRole (r, note (start, 96, pitch), 0, Scale::Major); };
    check (role (0, 72) == GuideRole::Root && role (0, 76) == GuideRole::ChordTone && role (0, 74) == GuideRole::InKey && role (0, 73) == GuideRole::None
               && role (384, 74) == GuideRole::ChordTone && role (384, 77) == GuideRole::InKey && role (900, 72) == GuideRole::InKey,
           "roles over the chord at each start: C5 root and E5 over C, D5 in key, C#5 out; D5 a chord tone over G; past the end, the key");
    r.melody = { note (0, 96, 72), note (192, 48, 76, 90) };
    const auto clip = renderMelody (r, 100.0, 3, 4);
    check (clip.ppq == 960 && clip.bpm == 100.0 && clip.numerator == 3 && clip.notes.size() == 2 && clip.notes[1].start == 1920
               && clip.notes[1].end == 2400 && clip.notes[1].velocity == 90 && clip.name == "Melody",
           "the drag-out: the melody at 960 a beat, the tempo and meter, named Melody");
    const auto tl = makeTimeline (r);
    check (tl.melodyCount == 2 && tl.melody[1].start == 192 && tl.melody[1].pitch == 76 && makeTimeline (r) == tl && tl != makeTimeline (prog ("I V")),
           "the timeline carries the melody; a change of melody is a change of timeline");

    std::cout << "== the lane's x and tick ==\n";
    {
        auto two = prog ("I V");          // two bars: one section
        two.sections.push_back (prog ("IV").sections[0]);   // and a bar more as a second
        TimelineGeometry geo;
        geo.origin = 10.0;                // 24 px a beat, a 14 px gap
        const auto l = TimelineLayout::make (two, geo);
        bool round = true;
        for (int t : { 0, 48, 384, 767, 768, 1000, 1152 })
            round = round && std::abs (l.tickOfX (l.xOfTick (t)) - t) < 1.0e-6;
        check (round && l.tickOfX (5.0) == 0.0 && l.tickOfX (l.sections[0].x1 + 7.0) == 768.0 && l.tickOfX (l.sections[1].x1 + 24.0) == 1152.0 + 96.0,
               "tickOfX undoes xOfTick; before the start 0, a gap its section's end, past the end at the same scale");
    }

    std::cout << "== playback ==\n";
    // A bar of C looping; E5 held over the wrap ends there; channel 2, the notes' velocities.
    auto loopBar = prog ("I");
    loopBar.melody = { note (0, 96, 72), note (96, 144, 76, 90), note (288, 144, 79, 80) };
    sweep ("Sync, Loop: every note on its beat, the one held over the wrap ends at it", [&] (const Config& c, int64_t& worst)
    {
        Host h (c.rate, c.bpm);
        h.engine->setTimeline (makeTimeline (loopBar));
        h.settings.play = true;
        MelodyHits m;
        m.attach (h);
        h.run (h.at (11.5), c.block);
        const int64_t stopAt = h.pos;
        h.stop (c.block);
        Expect e (h.spq());
        for (int k = 0; k < 3; ++k)
        {
            const double b = 4.0 * k;
            e.note (b, b + 1.0, 72);
            e.note (b + 1.0, b + 2.5, 76, 90);
            e.on (b + 3.0, 79, 80);
            if (k < 2)
                e.off (b + 4.0, 79);
        }
        e.offAt (stopAt, 79);
        auto why = compare (m.hits, e.hits, worst);
        if (m.otherChannel != 0)
            why += " melody on another channel";
        if (! h.clean())
            why += " notes left sounding";
        return why;
    });

    // Preview, Loop off, two bars: the note over the end ends at the end.
    auto twoBars = prog ("I V");
    twoBars.melody = { note (0, 96, 72), note (672, 192, 84) };
    {
        Host h (48000.0, 120.0);
        h.engine->setTimeline (makeTimeline (twoBars));
        h.settings.play = true;
        h.settings.sync = SyncMode::Preview;
        h.settings.loop = false;
        h.playing = false;
        MelodyHits m;
        m.attach (h);
        h.run (h.at (10.0), 256);
        Expect e (h.spq());
        e.note (0.0, 1.0, 72);
        e.note (7.0, 8.0, 84);
        int64_t worst = 0;
        const auto why = compare (m.hits, e.hits, worst, 2);
        check (why.empty(), "Preview, played once: C5, then C6 ended at the end of the timeline" + why);
    }

    // Play off mid-note; a locate into the middle of a note doesn't start it.
    {
        Host h (48000.0, 120.0);
        h.engine->setTimeline (makeTimeline (loopBar));
        h.settings.play = true;
        MelodyHits m;
        m.attach (h);
        h.run (h.at (1.5), 128);
        const int64_t offAt = h.pos;
        h.settings.play = false;
        h.run (h.pos + 512, 128);
        h.settings.play = true;
        h.ppq = 5.5;                      // a locate: into E5 (1-2.5 of the loop)
        const int64_t locateAt = h.pos;
        h.run (h.pos + h.at (1.0), 128);  // to 6.5: G5 (3-4.5) not reached
        Expect e (h.spq());
        e.note (0.0, 1.0, 72);
        e.on (1.0, 76, 90);
        e.offAt (offAt, 76);
        int64_t worst = 0;
        auto why = compare (m.hits, e.hits, worst, 2);
        check (why.empty() && locateAt > 0, "Play off ends the note sounding; a locate into a note leaves it silent" + why);
        h.stop (128);
        check (h.clean(), "nothing left sounding");
    }
    return testutil::finish ("test_melody");
}
