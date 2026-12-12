// Chord Relations (PLAN.md §3.5, Phase 6; our own design). Plain C++, no JUCE; std::vector and std::string, for the message thread and tests.
// (In core/model rather than PLAN.md §4.1's core/theory: it builds on Substitutes.h and the
// timeline's chords, which live here.)
//
// For a *focus* chord (the palette cell or timeline chord last chosen), every palette chord gets:
//
//   function     dominant    a major or dominant-7th chord a 5th above the focus: it leads to it
//                            ("V/vi", "V7/vi"; just "V" or "V7" when the focus is the home tonic)
//                subdominant a major (without a b7) or minor chord a 4th above ("IV/vi", "iv"…)
//                relative    the relative minor of a major focus (a minor 3rd below), the relative
//                            major (without a b7) of a minor one ("rel")
//                A dominant-7th chord is read only as a dominant or a tritone sub: D7b9 a 4th
//                above Am leads to G, it isn't Am's subdominant.
//                tritone sub a dominant 7th a semitone above the focus (it leads to it like V/x
//                            does), or, for a dominant focus, the 7th a tritone away that stands
//                            in for it ("sub")
//   common       the pitch classes it shares with the focus
//   distance     the voice-leading distance: the fewest semitones the voices move from one to
//                the other (every note of the larger chord moves to a note of the smaller,
//                each of those used at least once; up or down, the shorter way)
//
// Next ▸ (nextChords): five follow-ups for the focus from a small transition table of our own,
// by the focus's degree in the home scale (one table for homes with a major 3rd, one for a
// minor 3rd), as the home palette's triads; a secondary dominant (a non-diatonic major or
// dominant chord whose root a 5th down is in the home scale) suggests that target first;
// other borrowed chords suggest I (i), IV (iv), V and the rest of the tonic's row. Never a chord
// on the focus's own root (1.3: Cm in C major doesn't suggest C); asked for more than five, the
// other degrees follow (I IV V vi ii iii vii°).
//
// Replace with ▸ (replacementsFor): Substitutes.h's list (a 3rd below and above, parallel, sus,
// the 9th, the 7th, tritone sub), then the home palette's chords sharing two or more notes with
// it, nearest first by voice-leading distance; each once, at most `limit`.
//
// Lenses (1.4, PLAN.md §3.5): which relations the palette lights, and what Next ▸ and
// Replace with ▸ offer. Function is all of the above, and the default.
//
//   Smooth      voice leading: a cell lights when its voices move 1–3 semitones in all from the
//               focus; triads a single move apart are tagged P (parallel), R (relative) or L
//               (leading-tone exchange). Next ▸: the home palette's triads, 7ths and maj7s, the
//               nearest on each root (fewest semitones, then most notes in common, then the
//               simpler row), nearest first. Replace with ▸: the same chords within 3 semitones,
//               nearest first, then Substitutes.h's list.
//   Bold        contrast, still with a thread to the focus: "mix", a chord out of the home scale
//               but in one of its parallel modes on the home key (bVI, bVII, iv in major); "med",
//               a chromatic mediant (same quality, root a 3rd away, at most one note in common);
//               "bII", the major chord a semitone up; "tt", the same quality a tritone away (in
//               that order when more than one holds); never on the focus's own root (the
//               parallel chord is Smooth's P). Next ▸ and Replace with ▸ take these from
//               the triads of the home key's parallel modes and the home scale on every key round
//               the circle of fifths (nearest first, flats before sharps, so Ab is spelled Ab),
//               nearest by voice leading first, then mix, med, bII, tt, then by root.
//
// In both, Replace with ▸ takes at most 8 (maxLensReplacements) of the lens's chords, then
// Substitutes.h's list, then more of the lens's while there's room (1.4: Bold alone filled all 12).
//
// The next slot (NextSlot.h) stays on Function: it is phrase-aware and always in the home key.
#pragma once

#include "Substitutes.h"
#include "TimelineLayout.h"
#include "../theory/CircleOfFifths.h"
#include <algorithm>
#include <array>
#include <climits>
#include <string>
#include <vector>

namespace chordzimmer
{
    namespace relations_detail
    {
        inline int mod12 (int v) noexcept { return ((v % 12) + 12) % 12; }
        inline bool has (unsigned pcs, int pc) noexcept { return ((pcs >> mod12 (pc)) & 1u) != 0; }
        inline int countBits (unsigned m) noexcept
        {
            int n = 0;
            for (int i = 0; i < 12; ++i)
                n += (int) ((m >> i) & 1u);
            return n;
        }
        // The chord's intervals above its root.
        inline unsigned rel (unsigned pcs, int root) noexcept
        {
            unsigned r = 0;
            for (int pc = 0; pc < 12; ++pc)
                if (has (pcs, pc))
                    r |= 1u << mod12 (pc - root);
            return r;
        }
        inline bool majorQuality (unsigned r) noexcept { return has (r, 4) && has (r, 7) && ! has (r, 3); }
        inline bool minorQuality (unsigned r) noexcept { return has (r, 3) && has (r, 7) && ! has (r, 4); }
        inline bool dominantQuality (unsigned r) noexcept { return has (r, 4) && has (r, 10) && ! has (r, 11); }
        inline bool dominantOrMajor (unsigned r) noexcept { return (majorQuality (r) || dominantQuality (r)) && ! has (r, 11); }

        // The Roman numeral of a chord without its quality suffix ("ii7" → "ii", "bVII" → "bVII").
        inline std::string bareNumeral (const std::string& n)
        {
            size_t i = 0;
            while (i < n.size() && (n[i] == 'b' || n[i] == '#'))
                ++i;
            while (i < n.size() && (n[i] == 'I' || n[i] == 'V' || n[i] == 'i' || n[i] == 'v'))
                ++i;
            return n.substr (0, i);
        }
    }

    // A chord as relations see it: its pitch classes and root.
    struct ChordId
    {
        unsigned pcs = 0;
        int root = -1;

        bool valid() const noexcept { return pcs != 0 && root >= 0; }
        static ChordId of (const PaletteCell& c) noexcept { return c.exists ? ChordId { c.pitchClasses, c.root } : ChordId {}; }
        static ChordId of (const ProgressionChord& c) noexcept { return c.chord.empty() ? ChordId {} : ChordId { c.pitchClasses(), c.root() }; }
        bool operator== (const ChordId& o) const noexcept { return pcs == o.pcs && root == o.root; }
    };

    // The voice-leading distance between two pitch-class sets (see above); 0 for the same set,
    // -1 if either is empty.
    inline int voiceLeadingDistance (unsigned a, unsigned b)
    {
        using namespace relations_detail;
        std::vector<int> x, y;
        for (int pc = 0; pc < 12; ++pc)
        {
            if (has (a, pc)) x.push_back (pc);
            if (has (b, pc)) y.push_back (pc);
        }
        if (x.empty() || y.empty())
            return -1;
        if (x.size() < y.size())
            std::swap (x, y);                       // x: the larger; y: the smaller, all covered
        const size_t m = y.size();
        const auto step = [] (int p, int q) { const int d = mod12 (p - q); return std::min (d, 12 - d); };
        // best[mask]: the least cost of the notes of x so far, covering the notes of y in mask.
        std::vector<int> best ((size_t) 1 << m, INT_MAX);
        best[0] = 0;
        for (int p : x)
        {
            std::vector<int> next ((size_t) 1 << m, INT_MAX);
            for (size_t mask = 0; mask < best.size(); ++mask)
                if (best[mask] != INT_MAX)
                    for (size_t j = 0; j < m; ++j)
                    {
                        const size_t nm = mask | ((size_t) 1 << j);
                        next[nm] = std::min (next[nm], best[mask] + step (p, y[j]));
                    }
            best = std::move (next);
        }
        return best.back();
    }

    struct Relation
    {
        enum Flag : uint8_t { Dominant = 1, Subdominant = 2, Relative = 4, TritoneSub = 8 };
        uint8_t flags = 0;
        int common = 0;                    // shared pitch classes
        int distance = -1;                 // voice-leading distance (semitones)
        std::string label;                 // the function, as the badge reads ("V/vi", "rel"…), or ""
        bool highlighted = false;          // lit in the lens it was worked out for; the rest fade

        bool related() const noexcept { return highlighted; }
    };

    enum class RelationLens : uint8_t { Function, Smooth, Bold, Count };
    constexpr int numRelationLenses = (int) RelationLens::Count;

    inline const char* lensName (RelationLens l) noexcept
    {
        static constexpr const char* names[numRelationLenses] = { "Function", "Smooth", "Bold" };
        const int i = (int) l;
        return names[i >= 0 && i < numRelationLenses ? i : 0];
    }

    inline RelationLens lensFromIndex (int i) noexcept
    {
        return i >= 0 && i < numRelationLenses ? (RelationLens) i : RelationLens::Function;
    }

    // How `other` relates to `focus`. `focusNumeral` is the focus's numeral in the home key
    // (palette or timelineChordLabel), for the labels; `focusIsTonic` drops the "/x".
    inline Relation relationTo (const ChordId& focus, const ChordId& other, const std::string& focusNumeral, bool focusIsTonic)
    {
        using namespace relations_detail;
        Relation r;
        if (! focus.valid() || ! other.valid())
            return r;
        r.common = countBits (focus.pcs & other.pcs);
        r.distance = voiceLeadingDistance (focus.pcs, other.pcs);
        r.highlighted = r.common >= 2;
        if (focus == other)
            return r;

        const unsigned f = rel (focus.pcs, focus.root), o = rel (other.pcs, other.root);
        const int up = mod12 (other.root - focus.root);
        const std::string of = focusIsTonic ? std::string() : "/" + bareNumeral (focusNumeral);
        const bool seventh = has (o, 10);
        if (up == 7 && dominantOrMajor (o))
        {
            r.flags |= Relation::Dominant;
            r.label = (seventh ? "V7" : "V") + of;
        }
        else if (up == 5 && ((majorQuality (o) && ! seventh) || minorQuality (o)))
        {
            r.flags |= Relation::Subdominant;
            r.label = (minorQuality (o) ? "iv" : "IV") + of;
        }
        if ((majorQuality (f) && minorQuality (o) && up == 9) || (minorQuality (f) && majorQuality (o) && ! seventh && up == 3))
        {
            r.flags |= Relation::Relative;
            if (r.label.empty())
                r.label = "rel";
        }
        if (dominantQuality (o) && ((up == 1 && ! dominantQuality (f)) || (up == 6 && dominantQuality (f))))
        {
            r.flags |= Relation::TritoneSub;
            if (r.label.empty())
                r.label = "sub";
        }
        r.highlighted = r.flags != 0 || r.common >= 2;
        return r;
    }

    //==========================================================================
    // Smooth and Bold

    constexpr int maxSmoothDistance = 3;
    constexpr size_t maxLensReplacements = 8;   // Replace with ▸: the lens's chords before the substitutes

    namespace relations_detail
    {
        constexpr unsigned majorTriad = (1u << 0) | (1u << 4) | (1u << 7);
        constexpr unsigned minorTriad = (1u << 0) | (1u << 3) | (1u << 7);

        // The parallel mode of the home scale (on the home key) closest to it (fewest notes
        // changed; the family's order breaks ties) that holds `pcs` when the home scale itself
        // doesn't: Fm in C major is from C minor, Edim from C Mixolydian, Db from C Phrygian.
        // Scale::Count when none does, or the home scale does.
        inline Scale borrowedFrom (unsigned pcs, int homeKey, Scale homeScale) noexcept
        {
            const int key = mod12 (homeKey);
            const unsigned home = scalePitchClasses (key, homeScale);
            if ((pcs & ~home) == 0)
                return Scale::Count;
            Scale best = Scale::Count;
            int bestChanged = INT_MAX;
            for (Scale m : parallelModes (homeScale))
            {
                const unsigned mode = scalePitchClasses (key, m);
                const int changed = countBits (mode ^ home);
                if (m != homeScale && (pcs & ~mode) == 0 && changed < bestChanged)
                {
                    best = m;
                    bestChanged = changed;
                }
            }
            return best;
        }

        // Bold's kinds, in the order they are tried (and offered, at the same distance).
        enum BoldKind : int { Mix, Mediant, Neapolitan, Tritone, NotBold };
        inline const char* boldLabel (int k) noexcept
        {
            static constexpr const char* labels[] = { "mix", "med", "bII", "tt", "" };
            return labels[k >= 0 && k <= NotBold ? k : NotBold];
        }

        inline int boldKind (const ChordId& focus, const ChordId& other, int common, int homeKey, Scale homeScale) noexcept
        {
            if (borrowedFrom (other.pcs, homeKey, homeScale) != Scale::Count)
                return Mix;
            const unsigned f = rel (focus.pcs, focus.root), o = rel (other.pcs, other.root);
            const int up = mod12 (other.root - focus.root);
            const bool sameQuality = (majorQuality (f) && majorQuality (o)) || (minorQuality (f) && minorQuality (o));
            if (sameQuality && (up == 3 || up == 4 || up == 8 || up == 9) && common <= 1)
                return Mediant;
            if (up == 1 && majorQuality (o) && ! dominantQuality (o))
                return Neapolitan;
            if (up == 6 && sameQuality)
                return Tritone;
            return NotBold;
        }
    }

    // Smooth: how `other` relates to `focus` by voice leading.
    inline Relation smoothRelationTo (const ChordId& focus, const ChordId& other)
    {
        using namespace relations_detail;
        Relation r;
        if (! focus.valid() || ! other.valid())
            return r;
        r.common = countBits (focus.pcs & other.pcs);
        r.distance = voiceLeadingDistance (focus.pcs, other.pcs);
        if (focus == other)
            return r;
        r.highlighted = r.distance >= 1 && r.distance <= maxSmoothDistance;
        const unsigned f = rel (focus.pcs, focus.root), o = rel (other.pcs, other.root);
        const int up = mod12 (other.root - focus.root);
        const bool majorToMinor = f == majorTriad && o == minorTriad, minorToMajor = f == minorTriad && o == majorTriad;
        if ((majorToMinor || minorToMajor) && up == 0)
            r.label = "P";
        else if ((majorToMinor && up == 9) || (minorToMajor && up == 3))
            r.label = "R";
        else if ((majorToMinor && up == 4) || (minorToMajor && up == 8))
            r.label = "L";
        return r;
    }

    // Bold: how `other` contrasts with `focus` (home key and scale for "mix").
    inline Relation boldRelationTo (const ChordId& focus, const ChordId& other, int homeKey, Scale homeScale)
    {
        using namespace relations_detail;
        Relation r;
        if (! focus.valid() || ! other.valid())
            return r;
        r.common = countBits (focus.pcs & other.pcs);
        r.distance = voiceLeadingDistance (focus.pcs, other.pcs);
        if (focus == other || mod12 (focus.root) == mod12 (other.root))
            return r;
        r.label = boldLabel (boldKind (focus, other, r.common, homeKey, homeScale));
        r.highlighted = ! r.label.empty();
        return r;
    }

    // `other` against `focus` in a lens; `focusNumeral` and `focusIsTonic` are Function's.
    inline Relation relationInLens (RelationLens lens, const ChordId& focus, const ChordId& other, const std::string& focusNumeral,
                                    bool focusIsTonic, int homeKey, Scale homeScale)
    {
        switch (lens)
        {
            case RelationLens::Smooth: return smoothRelationTo (focus, other);
            case RelationLens::Bold:   return boldRelationTo (focus, other, homeKey, homeScale);
            default:                   return relationTo (focus, other, focusNumeral, focusIsTonic);
        }
    }

    // Each cell of `grid` against `focus` (empty relations for empty cells), in `lens`; the
    // grid's context gives the home key.
    inline std::array<std::array<Relation, numPaletteColumns>, numTierVariants> paletteRelations (const PaletteGrid& grid, const ChordId& focus,
                                                                                                   const std::string& focusNumeral, bool focusIsTonic,
                                                                                                   RelationLens lens = RelationLens::Function)
    {
        std::array<std::array<Relation, numPaletteColumns>, numTierVariants> out {};
        for (size_t v = 0; v < grid.rows.size(); ++v)
            for (size_t d = 0; d < (size_t) numPaletteColumns; ++d)
                out[v][d] = relationInLens (lens, focus, ChordId::of (grid.rows[v].cells[d]), focusNumeral, focusIsTonic,
                                            grid.context.homeKey, grid.context.homeScale);
        return out;
    }

    namespace relations_detail
    {
        struct Ranked
        {
            PaletteCell cell;
            Relation relation;
            int kind = 0;                  // Bold's kind; 0 elsewhere
        };

        inline bool sameChord (const PaletteCell& a, const PaletteCell& b) noexcept
        {
            return a.pitchClasses == b.pitchClasses && mod12 (a.root) == mod12 (b.root);
        }

        // Smooth's chords for `focus`: the home palette's triads, 7ths and maj7s, not on the
        // focus's root, nearest first (fewest semitones, most notes in common, simpler row,
        // lower degree). With `onePerRoot` only the nearest on each root; `maxDistance` < 0: any.
        inline std::vector<Ranked> smoothCandidates (const ChordId& focus, int homeKey, Scale homeScale, bool onePerRoot, int maxDistance)
        {
            std::vector<Ranked> out;
            if (! focus.valid())
                return out;
            PaletteContext ctx;
            ctx.paletteKey = ctx.homeKey = mod12 (homeKey);
            ctx.paletteScale = ctx.homeScale = homeScale;
            const PaletteGrid grid = buildPalette (ctx);
            for (const char* label : { "triad", "7", "maj7" })
                if (const PaletteRow* row = grid.row (label))
                    for (const auto& c : row->cells)
                        if (c.exists && mod12 (c.root) != mod12 (focus.root))
                        {
                            const Relation r = smoothRelationTo (focus, ChordId::of (c));
                            if (maxDistance < 0 || (r.distance >= 0 && r.distance <= maxDistance))
                                out.push_back ({ c, r, 0 });
                        }
            std::stable_sort (out.begin(), out.end(), [] (const Ranked& a, const Ranked& b)
            {
                if (a.relation.distance != b.relation.distance) return a.relation.distance < b.relation.distance;
                if (a.relation.common != b.relation.common)     return a.relation.common > b.relation.common;
                if (a.cell.variant != b.cell.variant)           return a.cell.variant < b.cell.variant;
                return a.cell.degree < b.cell.degree;
            });
            if (onePerRoot)
            {
                std::vector<Ranked> kept;
                for (const auto& x : out)
                    if (std::none_of (kept.begin(), kept.end(), [&] (const Ranked& k) { return mod12 (k.cell.root) == mod12 (x.cell.root); }))
                        kept.push_back (x);
                out = std::move (kept);
            }
            return out;
        }

        // Bold's chords for `focus`: the triads of the home key's parallel modes, then of the
        // home scale on each key round the circle (0, -1, +1, -2 … +6), each chord once as first
        // found (so in its flattest spelling), the Bold ones only, nearest first, then by kind,
        // then by root above the focus.
        inline std::vector<Ranked> boldCandidates (const ChordId& focus, int homeKey, Scale homeScale)
        {
            std::vector<Ranked> out;
            if (! focus.valid())
                return out;
            const int key = mod12 (homeKey);
            std::vector<PaletteCell> seen;
            const auto scan = [&] (int paletteKey, Scale paletteScale, int fifths)
            {
                PaletteContext ctx;
                ctx.paletteKey = paletteKey;
                ctx.paletteScale = paletteScale;
                ctx.homeKey = key;
                ctx.homeScale = homeScale;
                ctx.fifths = fifths;
                const PaletteGrid grid = buildPalette (ctx);
                if (const PaletteRow* row = grid.row ("triad"))
                    for (const auto& c : row->cells)
                    {
                        if (! c.exists || std::any_of (seen.begin(), seen.end(), [&] (const PaletteCell& s) { return sameChord (s, c); }))
                            continue;
                        seen.push_back (c);
                        const Relation r = boldRelationTo (focus, ChordId::of (c), key, homeScale);
                        if (r.highlighted)
                            out.push_back ({ c, r, boldKind (focus, ChordId::of (c), r.common, key, homeScale) });
                    }
            };
            for (Scale m : parallelModes (homeScale))
                scan (key, m, 0);
            for (int step = 1; step <= 6; ++step)
            {
                scan (keyAtFifths (key, -step), homeScale, -step);
                scan (keyAtFifths (key, step), homeScale, step);
            }
            std::stable_sort (out.begin(), out.end(), [&] (const Ranked& a, const Ranked& b)
            {
                if (a.relation.distance != b.relation.distance) return a.relation.distance < b.relation.distance;
                if (a.kind != b.kind)                           return a.kind < b.kind;
                return mod12 (a.cell.root - focus.root) < mod12 (b.cell.root - focus.root);
            });
            return out;
        }
    }

    //==========================================================================
    // Next ▸

    namespace relations_detail
    {
        // Our transition table: from a degree (0..6) of the home scale, five degrees to go to,
        // most usual first. Built from common-practice tendencies (PLAN.md §3.5), not copied.
        constexpr int majorNext[7][5] = {
            { 3, 4, 5, 1, 2 },        // I    → IV V vi ii iii
            { 4, 6, 3, 0, 5 },        // ii   → V vii° IV I vi
            { 5, 3, 1, 0, 4 },        // iii  → vi IV ii I V
            { 4, 0, 1, 6, 5 },        // IV   → V I ii vii° vi
            { 0, 5, 3, 2, 1 },        // V    → I vi IV iii ii
            { 1, 3, 4, 2, 0 },        // vi   → ii IV V iii I
            { 0, 2, 5, 4, 3 },        // vii° → I iii vi V IV
        };
        constexpr int minorNext[7][5] = {
            { 3, 5, 6, 4, 2 },        // i    → iv VI VII v III
            { 4, 0, 6, 3, 5 },        // ii°  → v i VII iv VI
            { 5, 3, 6, 0, 1 },        // III  → VI iv VII i ii°
            { 4, 0, 6, 1, 5 },        // iv   → v i VII ii° VI
            { 0, 5, 3, 2, 6 },        // v    → i VI iv III VII
            { 3, 6, 1, 0, 2 },        // VI   → iv VII ii° i III
            { 2, 0, 5, 3, 4 },        // VII  → III i VI iv v
        };
    }

    namespace relations_detail
    {
        // The home palette's chord for degree d (0..6) as Next ▸ offers it: the triad, or the
        // dominant degree as its 7th chord when that is a dominant 7th (G7 in C major); null
        // when the palette has none there.
        inline const PaletteCell* homeChord (const PaletteGrid& grid, int d) noexcept
        {
            const PaletteRow* triads = grid.row ("triad");
            const PaletteRow* sevenths = grid.row ("7");
            if (triads == nullptr || d < 0 || d >= 7)
                return nullptr;
            const PaletteCell* c = &triads->cells[(size_t) d];
            if (d == 4 && sevenths != nullptr && sevenths->cells[(size_t) d].exists
                && dominantQuality (rel (sevenths->cells[(size_t) d].pitchClasses, sevenths->cells[(size_t) d].root)))
                c = &sevenths->cells[(size_t) d];
            return c->exists ? c : nullptr;
        }

        inline PaletteGrid homeGrid (int homeKey, Scale homeScale)
        {
            PaletteContext ctx;
            ctx.paletteKey = ctx.homeKey = mod12 (homeKey);
            ctx.paletteScale = ctx.homeScale = homeScale;
            return buildPalette (ctx);
        }
    }

    // Up to `count` palette cells to follow `focus`. Function: the home palette's triads (the
    // dominant degree as its 7th chord when the palette has one); Smooth and Bold: their lists
    // (see the top of this file).
    inline std::vector<PaletteCell> nextChords (const ChordId& focus, int homeKey, Scale homeScale, int count = 5,
                                                RelationLens lens = RelationLens::Function)
    {
        using namespace relations_detail;
        std::vector<PaletteCell> out;
        if (! focus.valid())
            return out;
        if (lens != RelationLens::Function)
        {
            const auto ranked = lens == RelationLens::Smooth ? smoothCandidates (focus, homeKey, homeScale, true, -1)
                                                             : boldCandidates (focus, homeKey, homeScale);
            for (const auto& r : ranked)
                if ((int) out.size() < count)
                    out.push_back (r.cell);
            return out;
        }
        const PaletteGrid grid = homeGrid (homeKey, homeScale);
        const bool minorHome = scaleInfo (homeScale).semitones[2] == 3;

        int degree = -1;
        for (int d = 0; d < 7; ++d)
            if (grid.columns[(size_t) d].root == mod12 (focus.root))
                degree = d;

        const auto add = [&] (int d)
        {
            if ((int) out.size() >= count)
                return;
            const PaletteCell* c = homeChord (grid, d);
            if (c == nullptr || mod12 (c->root) == mod12 (focus.root))
                return;
            for (const auto& x : out)
                if (x.pitchClasses == c->pitchClasses && x.root == c->root)
                    return;
            out.push_back (*c);
        };

        const unsigned f = rel (focus.pcs, focus.root);
        const bool diatonicChord = degree >= 0 && (focus.pcs & ~scalePitchClasses (mod12 (homeKey), homeScale)) == 0;
        if (! diatonicChord)
        {
            // A secondary dominant first resolves to its target.
            if (dominantOrMajor (f))
                for (int d = 0; d < 7; ++d)
                    if (grid.columns[(size_t) d].root == mod12 (focus.root + 5))
                        add (d);
            for (int d : { 0, 3, 4, 5, 1, 2, 6 })
                add (d);
            return out;
        }
        for (int d : (minorHome ? minorNext : majorNext)[degree])
            add (d);
        for (int d : { 0, 3, 4, 5, 1, 2, 6 })
            add (d);
        return out;
    }

    //==========================================================================
    // Replace with ▸

    struct Replacement
    {
        WorkspaceChord chord;
        std::string reason;
    };

    inline std::vector<Replacement> replacementsFor (const ProgressionChord& c, int homeKey, Scale homeScale, size_t limit = 12,
                                                     RelationLens lens = RelationLens::Function)
    {
        std::vector<Replacement> out;
        if (c.chord.empty())
            return out;
        const auto seen = [&] (const WorkspaceChord& w)
        {
            if (w.root == c.chord.root && w.relativeMask() == c.chord.relativeMask())
                return true;
            return std::any_of (out.begin(), out.end(), [&] (const Replacement& r)
                                { return r.chord.root == w.root && r.chord.relativeMask() == w.relativeMask(); });
        };
        const auto substitutes = [&]
        {
            for (const auto& s : substitutesFor (c.chord, homeKey, homeScale))
                if (! seen (s.chord) && out.size() < limit)
                    out.push_back ({ s.chord, s.reason });
        };
        const auto semitones = [] (int n) { return std::to_string (n) + (n == 1 ? " semitone" : " semitones"); };
        if (lens == RelationLens::Smooth || lens == RelationLens::Bold)
        {
            const ChordId id = ChordId::of (c);
            const auto ranked = lens == RelationLens::Smooth ? relations_detail::smoothCandidates (id, homeKey, homeScale, false, maxSmoothDistance)
                                                             : relations_detail::boldCandidates (id, homeKey, homeScale);
            const Spelling sp = makeSpelling (relations_detail::mod12 (homeKey), homeScale);
            // At most `maxLensReplacements` from the lens first, so the substitutes keep a place;
            // then the substitutes; then the rest of the lens's chords while there's room.
            const auto addLens = [&] (size_t upTo)
            {
                for (const auto& r : ranked)
                {
                    if (out.size() >= upTo)
                        break;
                    const WorkspaceChord w = progressionChordFromCell (r.cell).chord;
                    if (seen (w))
                        continue;
                    std::string reason;
                    if (lens == RelationLens::Smooth)
                        reason = (r.relation.label.empty() ? std::string() : r.relation.label + ": ") + semitones (r.relation.distance) + " apart, "
                               + std::to_string (r.relation.common) + " in common";
                    else
                    {
                        using namespace relations_detail;
                        const Scale from = borrowedFrom (r.cell.pitchClasses, homeKey, homeScale);
                        reason = r.kind == Mix        ? "borrowed from " + std::string (sp.name (mod12 (homeKey))) + " " + scaleInfo (from).name
                               : r.kind == Mediant    ? std::string ("chromatic mediant")
                               : r.kind == Neapolitan ? std::string ("a semitone up (bII)")
                                                      : std::string ("a tritone away");
                        reason += ", " + semitones (r.relation.distance) + " apart";
                    }
                    out.push_back ({ w, reason });
                }
            };
            addLens (std::min (limit, maxLensReplacements));
            substitutes();
            addLens (limit);
            return out;
        }
        substitutes();

        // The home palette's chords sharing two or more notes, nearest first.
        PaletteContext ctx;
        ctx.paletteKey = ctx.homeKey = relations_detail::mod12 (homeKey);
        ctx.paletteScale = ctx.homeScale = homeScale;
        const PaletteGrid grid = buildPalette (ctx);
        struct Near { int distance, common; PaletteCell cell; };
        std::vector<Near> near;
        const unsigned pcs = c.pitchClasses();
        for (const auto& row : grid.rows)
            for (const auto& cell : row.cells)
                if (cell.exists)
                {
                    const int common = relations_detail::countBits (pcs & cell.pitchClasses);
                    if (common >= 2)
                        near.push_back ({ voiceLeadingDistance (pcs, cell.pitchClasses), common, cell });
                }
        std::stable_sort (near.begin(), near.end(), [] (const Near& a, const Near& b)
        {
            return a.distance != b.distance ? a.distance < b.distance : a.common > b.common;
        });
        for (const auto& n : near)
        {
            if (out.size() >= limit)
                break;
            const WorkspaceChord w = progressionChordFromCell (n.cell).chord;
            if (seen (w))
                continue;
            out.push_back ({ w, std::to_string (n.common) + " notes in common, " + std::to_string (n.distance)
                                    + (n.distance == 1 ? " semitone" : " semitones") + " apart" });
        }
        return out;
    }
}
