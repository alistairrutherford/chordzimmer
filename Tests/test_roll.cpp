// The piano roll's edits (1.9, Melody.h): notes found by start and pitch, groups moved and copied
// as a whole (held back at the timeline's start and the MIDI range), resized from either edge,
// velocity, removal, the selection box, copy and paste, a chord from notes, and (1.11) the last
// chord holding on for notes put past the end. Expectations
// worked out by hand (96 ticks a beat; MIDI 60 is C3).
#include "TestUtil.h"
#include "core/model/ChordSets.h"
#include "core/model/Melody.h"
#include "core/theory/ChordNamer.h"

using namespace chordzimmer;
using testutil::check;

namespace
{
    MelodyNote note (int start, int ticks, int pitch, int velocity = 100) { return { start, ticks, (uint8_t) pitch, (uint8_t) velocity }; }

    std::string text (const std::vector<MelodyNote>& notes)
    {
        std::string s;
        for (const auto& n : notes)
            s += (s.empty() ? "" : " ") + std::to_string (n.start) + "+" + std::to_string (n.ticks) + ":" + std::to_string ((int) n.pitch)
               + (n.velocity != 100 ? "v" + std::to_string ((int) n.velocity) : "");
        return s;
    }

    ChordProgression withNotes (std::vector<MelodyNote> notes)
    {
        ChordProgression p;
        for (const auto& n : notes)
            addMelodyNote (p, n);
        return p;
    }
}

int main()
{
    std::cout << "== finding notes ==\n";
    {
        const auto p = withNotes ({ note (0, 96, 60), note (96, 96, 64), note (96, 48, 67) });
        check (findMelodyNote (p, note (96, 1, 67, 5)) == 2 && findMelodyNote (p, note (96, 96, 65)) == -1,
               "a note is found by its start and pitch, whatever its length and velocity");
        check (text (presentMelodyNotes (p, { note (96, 0, 67), note (0, 0, 60), note (0, 0, 60), note (5, 0, 60) })) == "0+96:60 96+48:67",
               "the ones of a selection still there, once each, in order, as they are now");
    }

    std::cout << "== moving and copying ==\n";
    {
        auto p = withNotes ({ note (0, 96, 60), note (96, 96, 64), note (192, 96, 67) });
        auto moved = moveMelodyNotes (p, { note (0, 0, 60), note (96, 0, 64) }, 48, 2);
        check (text (moved) == "48+96:62 144+96:66" && text (p.melody) == "48+96:62 144+96:66 192+96:67",
               "two notes moved half a beat later and a tone up together; the third stays");
        moved = moveMelodyNotes (p, moved, -200, 0);
        check (text (moved) == "0+96:62 96+96:66", "moved back further than the start: the group stops at tick 0 (its shape kept)");
        moved = moveMelodyNotes (p, { note (192, 0, 67) }, 0, 100);
        check (text (moved) == "192+96:127", "moved up past the top: the highest note stops at 127");
        check (moveMelodyNotes (p, { note (0, 0, 62) }, 0, 0).empty(), "no shift: nothing changes");

        auto q = withNotes ({ note (0, 96, 60), note (96, 96, 64) });
        const auto copies = duplicateMelodyNotes (q, q.melody, 192, 0);
        check (text (copies) == "192+96:60 288+96:64" && q.melody.size() == 4, "Alt-drag: copies two beats later, the originals kept");
        const auto over = moveMelodyNotes (q, { note (192, 0, 60) }, -144, 0);
        check (text (over) == "48+96:60" && text (q.melody) == "0+48:60 48+96:60 96+96:64 288+96:64",
               "moved onto another of its pitch: the earlier note is cut short where it starts");
    }

    std::cout << "== resizing, velocity, removal ==\n";
    {
        auto p = withNotes ({ note (96, 96, 60), note (96, 192, 64) });
        auto r = resizeMelodyNotes (p, p.melody, false, 48, 24);
        check (text (r) == "96+144:60 96+240:64", "both ends half a beat later");
        r = resizeMelodyNotes (p, r, false, -1000, 24);
        check (text (r) == "96+24:60 96+24:64", "shortened past nothing: each stops at the shortest (the snap's 24)");
        r = resizeMelodyNotes (p, r, true, -48, 24);
        check (text (r) == "48+72:60 48+72:64", "from the start half a beat earlier: the ends stay");
        r = resizeMelodyNotes (p, r, true, -500, 24);
        check (text (r) == "0+120:60 0+120:64", "the start stops at the timeline's start");
        r = resizeMelodyNotes (p, r, true, 500, 24);
        check (text (r) == "96+24:60 96+24:64", "and later than the end: each keeps the shortest length, ending where it did");

        r = changeMelodyVelocity (p, r, 20);
        check (text (r) == "96+24:60v120 96+24:64v120", "velocity up 20");
        r = changeMelodyVelocity (p, r, 50);
        check (text (r) == "96+24:60v127 96+24:64v127" && changeMelodyVelocity (p, r, 10).empty(), "held at 127; another push changes nothing");
        r = changeMelodyVelocity (p, r, -500);
        check (text (r) == "96+24:60v1 96+24:64v1", "and at 1");

        check (removeMelodyNotes (p, { note (96, 0, 64), note (0, 0, 50) }) && text (p.melody) == "96+24:60v1"
                   && ! removeMelodyNotes (p, { note (0, 0, 50) }),
               "removing a selection: what's there goes; nothing there, no change");
    }

    std::cout << "== the selection box, copy and paste ==\n";
    {
        const auto p = withNotes ({ note (0, 96, 60), note (96, 96, 64), note (192, 96, 67), note (384, 48, 72) });
        check (text (melodyNotesIn (p, 50, 200, 62, 70)) == "96+96:64 192+96:67", "a box from tick 50 to 200 over 62 … 70: E and G");
        check (text (melodyNotesIn (p, 200, 50, 70, 62)) == "96+96:64 192+96:67", "drawn the other way: the same");
        check (text (melodyNotesIn (p, 96, 96, 0, 127)) == "96+96:64",
               "a zero-width box at a note's start catches the note starting there, not the one ending there");

        auto q = p;
        const auto clip = copyMelodyNotes (q, { note (96, 0, 64), note (192, 0, 67) });
        check (text (clip.notes) == "0+96:64 96+96:67" && clip.length == 192, "copied: from the first note's start, two beats long");
        const auto pasted = pasteMelodyNotes (q, clip, 480);
        check (text (pasted) == "480+96:64 576+96:67" && q.melody.size() == 6, "pasted at beat 6, pitches as they were");
        const auto again = pasteMelodyNotes (q, clip, 480);
        check (again.empty(), "the same paste again: nothing new");
        check (pasteMelodyNotes (q, MelodyClip {}, 0).empty(), "an empty clipboard pastes nothing");
    }

    std::cout << "== a chord from notes ==\n";
    {
        const auto notes = std::vector<MelodyNote> { note (0, 96, 62), note (0, 96, 65), note (0, 96, 69), note (0, 96, 72) };
        const auto c = chordFromMelodyNotes (notes, 62, 384);
        const auto name = nameChord (c.pitchClasses(), c.bass < 0 ? c.root() : c.bass, makeSpelling (0, Scale::Major), c.root());
        check (c.root() == 2 && c.bass < 0 && c.ticks == 384 && name.text() == "Dm7", "D F A C, D as the root: Dm7, a bar long (" + name.text() + ")");
        const auto slash = chordFromMelodyNotes ({ note (0, 96, 52), note (0, 96, 60), note (0, 96, 67) }, 60);
        check (slash.root() == 0 && slash.bass == 4, "E C G with C as the root: C over its lowest note, E");
        check (chordFromMelodyNotes ({}, 60).chord.empty(), "no notes: no chord");
    }
    std::cout << "== notes past the end (1.11) ==\n";
    {
        const auto iv = [] { Pattern pat; std::string error; parseProgression ("I V", 0, pat, error); return progressionFromPattern (pat, "S"); };
        auto p = iv();   // C, G: a bar each, 768 ticks
        check (! holdForMelody (p, { note (600, 96, 72) }, 4) && p.totalTicks() == 768, "a note inside: nothing changes");
        check (holdForMelody (p, { note (768, 96, 72) }, 4) && p.sections[0].chords[1].ticks == 768 && p.totalTicks() == 1152,
               "a note just past the end: G holds on to the end of its bar (bar 3)");
        p = iv();
        check (holdForMelody (p, { note (700, 200, 72), note (100, 50, 60) }, 4) && p.totalTicks() == 1152,
               "a note ringing over the end: to the end of the bar it ends in; the latest of several counts");
        p = iv();
        check (holdForMelody (p, { note (800, 10, 72) }, 3) && p.totalTicks() == 864 && p.sections[0].chords[1].ticks == 480,
               "3/4: to the end of the 3-beat bar it ends in (beat 9)");
        p = iv();
        check (holdForMelody (p, { note (maxChordTicks * 2, 96, 72) }, 4) && p.sections[0].chords[1].ticks == maxChordTicks,
               "far past the end: the last chord holds as long as a chord can (16 bars)");
        check (! holdForMelody (p, { note (maxChordTicks * 2, 96, 72) }, 4), "… and no further");
        ChordProgression empty;
        check (! holdForMelody (empty, { note (0, 96, 72) }, 4) && empty.empty(), "no chords: nothing to hold");
        p = iv();
        p.sections.push_back ({ "Empty", 1, {} });
        check (holdForMelody (p, { note (768, 96, 72) }, 4) && p.sections[0].chords[1].ticks == 768, "the last chord, past an empty section");
        p = iv();
        check (melodyRole (p, note (800, 96, 71), 0, Scale::Major) == GuideRole::InKey
                   && melodyRoleHeld (p, note (800, 96, 71), 0, Scale::Major) == GuideRole::ChordTone
                   && melodyRoleHeld (p, note (800, 96, 67), 0, Scale::Major) == GuideRole::Root
                   && melodyRoleHeld (p, note (0, 96, 64), 0, Scale::Major) == GuideRole::ChordTone,
               "the outline's role past the end: over G, which will hold (B a chord tone, G its root); inside, as before");
    }
    return testutil::finish ("test_roll");
}
