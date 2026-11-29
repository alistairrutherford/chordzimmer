// The timeline's next slot (1.3, PLAN.md §3.5: Next ▸ on the timeline). A faded chord after
// the last chord (TimelinePanel; any insert point here) suggests what goes there, from the chords
// around it, always in the home key and never on the root of the chord before or after it:
//
//   ranked     Next ▸'s list for the chord before the slot (nextChords, Relations.h), all seven
//              degrees; with no chord before (the start), I vi IV V ii iii vii° (minor homes:
//              i VI iv VII v III ii°)
//   cadence    where the slot's chord ends a 4-bar phrase of its section (a bar each, counted
//              from the section's start), after a chord of the home scale: after V (or vii°,
//              VII) the tonic comes first (a full close), after anything else V does (a half
//              close)
//   no bounce  otherwise the chord two back (C F → C) isn't first: it moves to second
//   after      a chord on the root of the chord after the slot goes last
//
// Plain C++, no JUCE; header-only, for the message thread and tests (Tests/test_next.cpp).
#pragma once

#include "Relations.h"
#include "TimelineLayout.h"
#include <algorithm>
#include <vector>

namespace chordzimmer
{
    // What the slot at an insert point sees.
    struct NextSlot
    {
        InsertPoint at;
        ChordId before, twoBack, after;   // the chords before it, two before, after it (invalid: none)
        int ticksBefore = 0;              // its section's chords before it (0 for a new section)

        bool operator== (const NextSlot& o) const noexcept
        {
            return at == o.at && before == o.before && twoBack == o.twoBack && after == o.after && ticksBefore == o.ticksBefore;
        }
        bool operator!= (const NextSlot& o) const noexcept { return ! (*this == o); }
    };

    inline NextSlot nextSlotAt (const ChordProgression& p, InsertPoint at)
    {
        NextSlot slot;
        slot.at = clampInsertPoint (p, at);
        int n = 0;                        // the order of the first chord after the slot
        for (int s = 0; s < slot.at.section && s < p.numSections(); ++s)
            n += (int) p.sections[(size_t) s].chords.size();
        if (slot.at.kind == InsertPoint::Kind::InSection)
        {
            n += slot.at.index;
            const auto& chords = p.sections[(size_t) slot.at.section].chords;
            for (int i = 0; i < slot.at.index; ++i)
                slot.ticksBefore += chords[(size_t) i].ticks;
        }
        const auto id = [&p] (int order)
        {
            const auto* c = p.chord (chordAtOrder (p, order));
            return c != nullptr ? ChordId::of (*c) : ChordId {};
        };
        slot.before = id (n - 1);
        slot.twoBack = id (n - 2);
        slot.after = id (n);
        return slot;
    }

    // Up to `count` chords for the slot, best first (see above). The new chord is taken to be a
    // bar of 4/4 (defaultChordTicks, as the palette adds it).
    inline std::vector<PaletteCell> slotSuggestions (const NextSlot& slot, int homeKey, Scale homeScale, int beatsPerBar = 4, int count = 5)
    {
        using namespace relations_detail;
        const PaletteGrid grid = homeGrid (homeKey, homeScale);
        const bool minorHome = scaleInfo (homeScale).semitones[2] == 3;
        std::vector<PaletteCell> ranked;
        if (slot.before.valid())
            ranked = nextChords (slot.before, homeKey, homeScale, 7);
        else
            for (int d : minorHome ? std::initializer_list<int> { 0, 5, 3, 6, 4, 2, 1 } : std::initializer_list<int> { 0, 5, 3, 4, 1, 2, 6 })
                if (const auto* c = homeChord (grid, d))
                    ranked.push_back (*c);

        const auto rootOf = [] (const ChordId& c) { return c.valid() ? mod12 (c.root) : -1; };
        const auto find = [&ranked] (int root)
        {
            return std::find_if (ranked.begin(), ranked.end(), [root] (const PaletteCell& c) { return mod12 (c.root) == root; });
        };
        const auto toFront = [&] (int root)
        {
            if (auto it = find (root); it != ranked.end())
                std::rotate (ranked.begin(), it, it + 1);
        };

        // The cadence at a phrase's end.
        const int phrase = 4 * ticksPerBeat * std::max (1, beatsPerBar);
        const int ends = slot.ticksBefore + defaultChordTicks;
        const bool phraseEnd = slot.at.kind == InsertPoint::Kind::InSection && ends % phrase == 0;
        const int before = rootOf (slot.before);
        bool beforeIsDegree = false;
        for (int d = 0; d < 7; ++d)
            beforeIsDegree = beforeIsDegree || grid.columns[(size_t) d].root == before;
        const bool beforeDiatonic = beforeIsDegree && (slot.before.pcs & ~scalePitchClasses (mod12 (homeKey), homeScale)) == 0;
        if (phraseEnd && beforeDiatonic)
        {
            const int tonic = grid.columns[0].root, dominant = grid.columns[4].root, seventh = grid.columns[6].root;
            toFront (before == dominant || before == seventh ? tonic : dominant);
        }
        else if (const int back = rootOf (slot.twoBack); back >= 0 && back != before && ranked.size() > 1 && mod12 (ranked.front().root) == back)
        {
            std::swap (ranked[0], ranked[1]);
        }

        // Not the root of the chord after it either.
        if (const int after = rootOf (slot.after); after >= 0)
            std::stable_partition (ranked.begin(), ranked.end(), [after] (const PaletteCell& c) { return mod12 (c.root) != after; });

        if ((int) ranked.size() > count)
            ranked.resize ((size_t) std::max (0, count));
        return ranked;
    }
}
