// The timeline's next slot (1.3, NextSlot.h, TimelineLayout.h's TimelineGhost) and Next ▸'s
// same-root rule. Every expectation was worked out by hand from the C major (and A minor)
// palettes and Relations.h's transition table, not read back from the code.
#include "TestUtil.h"
#include "core/model/NextSlot.h"
#include <iostream>

using namespace chordzimmer;
using testutil::check;

namespace
{
    constexpr int C = 0, F = 5, G = 7, A = 9, Bb = 10;

    unsigned mask (std::initializer_list<int> pcs)
    {
        unsigned m = 0;
        for (int p : pcs)
            m |= 1u << (((p % 12) + 12) % 12);
        return m;
    }

    std::string names (const std::vector<PaletteCell>& cells)
    {
        std::string s;
        for (const auto& c : cells)
            s += (s.empty() ? "" : " ") + c.name;
        return s;
    }

    // The home palette's triad on a degree of C major (or `scale` on `key`), a bar long.
    ProgressionChord triad (int degree, int key = C, Scale scale = Scale::Major)
    {
        PaletteContext ctx;
        ctx.homeKey = ctx.paletteKey = key;
        ctx.homeScale = ctx.paletteScale = scale;
        const auto grid = buildPalette (ctx);
        return progressionChordFromCell (grid.row ("triad")->cells[(size_t) degree]);
    }

    ProgressionChord seventh (int degree)
    {
        PaletteContext ctx;
        const auto grid = buildPalette (ctx);
        return progressionChordFromCell (grid.row ("7")->cells[(size_t) degree]);
    }

    ProgressionChord borrowed (std::initializer_list<int> pcs, int root)
    {
        int rel[8] {};
        int n = 0;
        for (int p : pcs)
            rel[n++] = ((p - root) % 12 + 12) % 12;
        std::sort (rel, rel + n);
        return makeProgressionChord (makeWorkspaceChord (root, rel, n));
    }

    ChordProgression sections (std::initializer_list<std::vector<ProgressionChord>> secs)
    {
        ChordProgression p;
        int i = 0;
        for (const auto& chords : secs)
            p.sections.push_back ({ "S" + std::to_string (++i), 0, chords });
        return p;
    }

    std::string suggest (const ChordProgression& p, InsertPoint at, int key = C, Scale scale = Scale::Major)
    {
        return names (slotSuggestions (nextSlotAt (p, at), key, scale));
    }
}

static void testSameRoot()
{
    std::cout << "== Next ▸: never the focus's own root ==\n";
    // Cm (borrowed i) went on to C before; now the tonic row without C.
    check (names (nextChords ({ mask ({ C, 3, G }), C }, C, Scale::Major)) == "F G7 Am Dm Em", "after Cm: F G7 Am Dm Em, no C");
    // C7 (V7/IV): F first, then the rest without C.
    check (names (nextChords ({ mask ({ C, 4, G, Bb }), C }, C, Scale::Major)) == "F G7 Am Dm Em", "after C7: F G7 Am Dm Em, no C");
    // Asked for seven: the table's five, then vii° (the rest are there already, or on C).
    check (names (nextChords (ChordId::of (triad (0)), C, Scale::Major, 7)) == "F G7 Am Dm Em Bdim", "after C, seven: F G7 Am Dm Em Bdim");
}

static void testSlot()
{
    std::cout << "== the slot's neighbours ==\n";
    const auto p = sections ({ { triad (0), triad (3) }, { triad (4) } });
    auto s = nextSlotAt (p, InsertPoint::inSection (1, 0));
    check (s.before == ChordId::of (triad (3)) && s.twoBack == ChordId::of (triad (0)) && s.after == ChordId::of (triad (4)) && s.ticksBefore == 0,
           "the start of the 2nd section: F before, C two back, G after, nothing before it in its section");
    s = nextSlotAt (p, InsertPoint::inSection (0, 2));
    check (s.before == ChordId::of (triad (3)) && s.after == ChordId::of (triad (4)) && s.ticksBefore == 2 * defaultChordTicks,
           "the end of the 1st section: F before, G after, two bars before it");
    s = nextSlotAt (p, InsertPoint::newSection (2));
    check (s.before == ChordId::of (triad (4)) && s.twoBack == ChordId::of (triad (3)) && ! s.after.valid(), "a new section at the end: G before, F two back, nothing after");
    s = nextSlotAt ({}, InsertPoint::newSection (0));
    check (! s.before.valid() && ! s.after.valid(), "an empty timeline: nothing either side");
}

static void testSuggestions()
{
    std::cout << "== suggestions ==\n";
    check (suggest ({}, InsertPoint::newSection (0)) == "C Am F G7 Dm", "the start: C Am F G7 Dm (I vi IV V ii)");
    check (suggest ({}, InsertPoint::newSection (0), A, Scale::NaturalMinor) == "Am F Dm G Em", "the start in A minor: Am F Dm G Em (i VI iv VII v)");

    check (suggest (sections ({ { triad (0) } }), InsertPoint::inSection (0, 1)) == "F G7 Am Dm Em", "after C: Next ▸'s F G7 Am Dm Em");
    check (suggest (sections ({ { triad (0), triad (3) } }), InsertPoint::inSection (0, 2)) == "G7 C Dm Bdim Am", "after C F: G7 C Dm Bdim Am (IV's row)");

    // No bounce: after C G, the table's C goes second.
    check (suggest (sections ({ { triad (0), triad (4) } }), InsertPoint::inSection (0, 2)) == "Am C F Em Dm", "after C G: Am first, C (two back) second");

    // The 4th bar of a section: a full close after V, though the tonic was two back.
    check (suggest (sections ({ { triad (3), triad (0), triad (4) } }), InsertPoint::inSection (0, 3)) == "C Am F Em Dm", "F C G, bar 4: C first (a full close)");
    // … a half close after anything else.
    check (suggest (sections ({ { triad (0), triad (2), triad (5) } }), InsertPoint::inSection (0, 3)) == "G7 Dm F Em C", "C Em Am, bar 4: G7 first (a half close), then Am's Dm F Em C");
    // Bar 8 too, and with longer chords: C (2 bars) Am (2 bars) F (2 bars) Dm: the slot's bar ends 8.
    {
        auto two = [] (ProgressionChord c) { c.ticks = 2 * defaultChordTicks; return c; };
        check (suggest (sections ({ { two (triad (0)), two (triad (5)), two (triad (3)), triad (1) } }), InsertPoint::inSection (0, 4)) == "G7 Bdim F C Am",
               "C Am F (2 bars each) Dm, bar 8: G7 first");
    }
    // Not at a phrase's end after a borrowed chord: Bb's own list.
    check (suggest (sections ({ { triad (0), triad (3), borrowed ({ Bb, 2, F }, Bb) } }), InsertPoint::inSection (0, 3)) == "C F G7 Am Dm",
           "C F Bb, bar 4: Bb's C F G7 Am Dm (no cadence after a borrowed chord)");
    // After G7 (V7), as after G.
    check (suggest (sections ({ { triad (5), seventh (4) } }), InsertPoint::inSection (0, 2)) == "C Am F Em Dm", "after Am G7: C Am F Em Dm");

    // The chord after the slot: not its root either; G7 goes last.
    check (suggest (sections ({ { triad (0), triad (4) } }), InsertPoint::inSection (0, 1)) == "F Am Dm Em Bdim", "between C and G: F Am Dm Em Bdim (no G7)");
    // A new section after C F: from F, two back C isn't first anyway.
    check (suggest (sections ({ { triad (0), triad (3) } }), InsertPoint::newSection (1)) == "G7 C Dm Bdim Am", "a new section after C F: G7 C Dm Bdim Am");
    check (slotSuggestions (nextSlotAt (sections ({ { triad (0) } }), InsertPoint::inSection (0, 1)), C, Scale::Major, 4, 2).size() == 2, "count: two");
}

static void testLayout()
{
    std::cout << "== the layout makes room ==\n";
    // C F | G, a bar each; 24 px a beat (96 a bar), from x 0, gaps of 14.
    auto p = sections ({ { triad (0), triad (3) }, { triad (4) } });
    TimelineGeometry g;
    g.origin = 0.0;
    const auto plain = TimelineLayout::make (p, g);
    check (! plain.hasGhost && plain.sections[1].x0 == 206.0, "no slot: the 2nd section at 192 + 14");

    TimelineGhost ghost { true, InsertPoint::inSection (0, 1), 60.0 };
    auto l = TimelineLayout::make (p, g, ghost);
    check (l.hasGhost && l.ghost.x0 == 96.0 && l.ghost.x1 == 156.0 && l.ghostSection == 0 && l.ghostTick == defaultChordTicks, "between C and F: 96 to 156");
    check (l.chords[0][1].x0 == 156.0 && l.sections[0].x1 == 252.0 && l.sections[1].x0 == 266.0, "F after it; the section to 252; the next from 266");
    check (l.xOfTick (defaultChordTicks) == 156.0 && l.xOfTick (defaultChordTicks, true) == 96.0, "the tick at the slot: F's start, or C's end as a range's end");
    check (l.xOfTick (2 * defaultChordTicks) == 266.0, "the 2nd section's start tick: 266");
    check (hitTest (l, 120.0, TimelineRow::Chords).kind == TimelineHit::Kind::Ghost, "a click at 120: the slot");
    check (hitTest (l, 96.0, TimelineRow::Chords).kind == TimelineHit::Kind::ChordEdge, "at 96: still C's right edge");
    check (dropPoint (l, 130.0) == InsertPoint::inSection (0, 1), "a drop on it lands at its insert point");
    check (insertX (l, InsertPoint::inSection (0, 1)) == 96.0, "the marker at its left");
    check (resizeSectionToX (p, l, 0, 348.0) && p.sections[0].ticks() == 3 * defaultChordTicks, "the 1st section's edge to 348: 3 bars (the slot's 60 px don't count)");

    p = sections ({ { triad (0), triad (3) }, { triad (4) } });
    l = TimelineLayout::make (p, g, { true, InsertPoint::newSection (2), 60.0 });
    check (l.ghost.x0 == 316.0 && l.ghost.x1 == 376.0 && l.ghostSection == -1 && l.end() == 376.0, "a new section at the end: 302 + 14 to 376, the end");
    check (hitTest (l, 330.0, TimelineRow::Chords).kind == TimelineHit::Kind::Ghost && dropPoint (l, 330.0) == InsertPoint::newSection (2), "a click on it, a drop on it");

    l = TimelineLayout::make (p, g, { true, InsertPoint::newSection (1), 60.0 });
    check (l.ghost.x0 == 206.0 && l.sections[1].x0 == 280.0 && l.xOfTick (2 * defaultChordTicks) == 280.0, "a new section between: 206 to 266, the 2nd section from 280");
    check (dropPoint (l, 230.0) == InsertPoint::newSection (1), "a drop on it: a new section there");
}

int main()
{
    testSameRoot();
    testSlot();
    testSuggestions();
    testLayout();
    return testutil::finish ("test_next");
}
