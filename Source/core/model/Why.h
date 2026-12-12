// "Why" (1.10, PLAN.md §3.5): one line saying why a chord is lit in Chord Relations, or why
// Next ▸ suggests it. Plain C++, no JUCE; for the message thread and tests.
//
// whyRelated (lens, focus, other): how `other` relates to the focus, in the lens's own terms.
//   Function   the dominant (its leading note up to the focus's root; its 7th down to the
//              focus's 3rd), the subdominant (the plagal close; in minor, its b3 down to the
//              focus's 5th), the relative (the notes and key signature they share), the tritone
//              sub (the same tritone as the dominant; its root a semitone above), else the
//              notes in common.
//   Smooth     each voice's move (P, R, L named), or how much further than Smooth's 3 semitones.
//   Bold       the mode it's borrowed from and the notes the home scale hasn't; the chromatic
//              mediant, bII or tritone, and what makes it one.
// whyNext (lens, focus, next): why Next ▸ offers `next`: a secondary dominant resolving to its
//   target, a borrowed chord going home, or the usual move between the two degrees with its
//   root motion (Function); the voices' moves (Smooth); as whyRelated (Bold).
//
// Chords go by the names given; a chord's notes are spelled in its own key (a major key on its
// root, or minor for a minor chord, leaning as its name does: C#7 has E#), so E7's leading note is
// G#, not Ab; notes borrowed from a parallel mode are spelled in the home key.
#pragma once

#include "Relations.h"
#include "../theory/ChordNamer.h"
#include <cctype>
#include <string>
#include <vector>

namespace chordzimmer
{
    // A chord as the explanations see it: its notes, its name and its numeral in the home key.
    struct WhyChord
    {
        ChordId id;
        std::string name;
        std::string numeral;
    };

    struct WhyContext
    {
        int homeKey = 0;
        Scale homeScale = Scale::Major;
        bool focusTonic = false;           // the focus is the home tonic (V, not V/I)
    };

    namespace why_detail
    {
        using relations_detail::mod12;
        using relations_detail::has;
        using relations_detail::countBits;
        using relations_detail::rel;

        // One voice's move: from a pitch class to another, by `steps` semitones (+ up, - down;
        // a tritone counts as up).
        struct Move
        {
            int from = 0, to = 0, steps = 0;
            bool added = false;            // `from` also stays: a voice splits off to `to`
            bool dropped = false;          // `to` is also reached by a voice that stays: `from` goes
        };

        inline int signedSteps (int from, int to) noexcept
        {
            const int d = mod12 (to - from);
            return d <= 6 ? d : d - 12;
        }

        // The moves of the smallest voice leading from `a` to `b` (as voiceLeadingDistance):
        // every note of the larger set goes to a note of the smaller, each of those used; the
        // notes that stay are left out.
        inline std::vector<Move> voiceMoves (unsigned a, unsigned b)
        {
            std::vector<int> x, y;
            for (int pc = 0; pc < 12; ++pc)
            {
                if (has (a, pc)) x.push_back (pc);
                if (has (b, pc)) y.push_back (pc);
            }
            std::vector<Move> out;
            if (x.empty() || y.empty())
                return out;
            const bool swapped = x.size() < y.size();
            if (swapped)
                std::swap (x, y);
            const size_t n = x.size(), m = y.size(), masks = (size_t) 1 << m;
            const auto cost = [] (int p, int q) { const int d = mod12 (p - q); return std::min (d, 12 - d); };
            constexpr int none = INT_MAX;
            // best[i][mask]: the least cost of x[0..i) covering y's notes in mask; via[i][mask]: (previous mask, j).
            std::vector<std::vector<int>> best (n + 1, std::vector<int> (masks, none));
            std::vector<std::vector<std::pair<size_t, size_t>>> via (n + 1, std::vector<std::pair<size_t, size_t>> (masks));
            best[0][0] = 0;
            for (size_t i = 0; i < n; ++i)
                for (size_t mask = 0; mask < masks; ++mask)
                    if (best[i][mask] != none)
                        for (size_t j = 0; j < m; ++j)
                        {
                            const size_t nm = mask | ((size_t) 1 << j);
                            const int c = best[i][mask] + cost (x[i], y[j]);
                            if (c < best[i + 1][nm])
                            {
                                best[i + 1][nm] = c;
                                via[i + 1][nm] = { mask, j };
                            }
                        }
            size_t mask = masks - 1;
            for (size_t i = n; i > 0; --i)
            {
                const auto [prev, j] = via[i][mask];
                const int from = swapped ? y[j] : x[i - 1], to = swapped ? x[i - 1] : y[j];
                if (from != to)
                    out.push_back ({ from, to, signedSteps (from, to), has (b, from) && has (a, from), has (a, to) && has (b, to) });
                mask = prev;
            }
            std::reverse (out.begin(), out.end());
            std::stable_sort (out.begin(), out.end(), [] (const Move& p, const Move& q) { return p.from < q.from; });
            return out;
        }

        inline const char* interval (int semitones) noexcept
        {
            static constexpr const char* names[] = { "a unison", "a semitone", "a tone", "a minor 3rd", "a major 3rd", "a 4th", "a tritone" };
            semitones = semitones < 0 ? -semitones : semitones;
            return names[semitones <= 6 ? semitones : 0];
        }

        // A key to spell a chord's notes in: major on its root (minor for a minor chord), its
        // scale's notes on the letters from its name's (C#7: C# major, so E#, where makeSpelling
        // would choose Db major); then each of the chord's own notes on its interval's letter (the
        // b5 of Edim is Bb, not A#; the #5 of C+ is G#; the #9 of C7#9 is D#).
        inline Spelling spellingOf (const ChordId& id, const std::string& name)
        {
            const unsigned r = rel (id.pcs, id.root);
            const bool minor = has (r, 3) && ! has (r, 4);
            const Scale scale = minor ? Scale::NaturalMinor : Scale::Major;
            const int root = mod12 (id.root);
            Spelling sp = makeSpelling (root, scale);
            if (name.empty() || name[0] < 'A' || name[0] > 'G')
                return sp;
            const int letter = (name[0] - 'C' + 7) % 7;   // C = 0 … B = 6
            for (int i = 0; i < 7; ++i)
            {
                const int pc = mod12 (root + scaleInfo (scale).semitones[(size_t) i]), l = (letter + i) % 7;
                const int accidental = naming::wrap (pc - naming::naturalPc[l]);
                if (accidental >= -2 && accidental <= 2)
                {
                    sp.letter[(size_t) pc] = (int8_t) l;
                    sp.accidental[(size_t) pc] = (int8_t) accidental;
                }
            }
            for (int i = 1; i < 12; ++i)
            {
                if (! has (r, i))
                    continue;
                int steps = 0;   // letters above the root
                switch (i)
                {
                    case 1: case 2: steps = 1; break;
                    case 3:  steps = has (r, 4) ? 1 : 2; break;            // #9 beside a major 3rd
                    case 4:  steps = 2; break;
                    case 5:  steps = 3; break;
                    case 6:  steps = has (r, 7) ? 3 : 4; break;            // #11 beside a 5th, else b5
                    case 7:  steps = 4; break;
                    case 8:  steps = has (r, 7) ? 5 : 4; break;            // b13 beside a 5th, else #5
                    case 9:  steps = has (r, 3) && has (r, 6) && ! has (r, 10) && ! has (r, 11) ? 6 : 5; break;   // dim7's bb7
                    default: steps = 6; break;
                }
                const int pc = mod12 (root + i), l = (letter + steps) % 7;
                const int accidental = naming::wrap (pc - naming::naturalPc[l]);
                if (accidental >= -2 && accidental <= 2)
                {
                    sp.letter[(size_t) pc] = (int8_t) l;
                    sp.accidental[(size_t) pc] = (int8_t) accidental;
                }
            }
            return sp;
        }

        inline Spelling spellingOf (const WhyChord& c) { return spellingOf (c.id, c.name); }

        inline std::string moveText (const Move& v, const Spelling& from, const Spelling& to, bool withVerb)
        {
            if (v.added)
                return "adds " + to.name (v.to);
            if (v.dropped)
                return "drops " + from.name (v.from);
            return from.name (v.from) + (withVerb ? " moves " : " ") + (v.steps > 0 ? "up " : "down ") + interval (v.steps) + " to " + to.name (v.to);
        }

        // "E moves up a semitone to F, G up a tone to A" (at most `limit`, then "…").
        inline std::string movesText (const std::vector<Move>& moves, const Spelling& from, const Spelling& to, size_t limit = 4)
        {
            std::string s;
            bool verb = true;   // the first voice that moves says "moves"; the rest leave it out
            for (size_t i = 0; i < moves.size() && i < limit; ++i)
            {
                const bool plain = ! moves[i].added && ! moves[i].dropped;
                s += (i == 0 ? "" : ", ") + moveText (moves[i], from, to, plain && verb);
                verb = verb && ! plain;
            }
            if (moves.size() > limit)
                s += ", \xe2\x80\xa6";
            return s;
        }

        // "C, E and G".
        inline std::string notesText (unsigned pcs, const Spelling& sp, int from = 0)
        {
            std::vector<std::string> names;
            for (int i = 0; i < 12; ++i)
                if (has (pcs, from + i))
                    names.push_back (sp.name (from + i));
            std::string s;
            for (size_t i = 0; i < names.size(); ++i)
                s += (i == 0 ? "" : i + 1 == names.size() ? " and " : ", ") + names[i];
            return s;
        }

        // "C major", "A minor", "E harmonic minor", "D Dorian".
        inline std::string keyName (int key, Scale scale)
        {
            std::string s = scale == Scale::NaturalMinor ? "minor" : scaleInfo (scale).name;
            const auto endsWith = [&s] (const char* w) { const std::string t (w); return s.size() >= t.size() && s.compare (s.size() - t.size(), t.size(), t) == 0; };
            if (endsWith ("Major") || endsWith ("Minor"))
                for (auto& ch : s)
                    ch = (char) std::tolower ((unsigned char) ch);
            return makeSpelling (key, scale).name (key) + " " + s;
        }

        inline std::string focusLine (const WhyChord& f)
        {
            return f.name + " is the chord the others are measured against: they light by how they relate to it.";
        }

        inline std::string commonText (const WhyChord& focus, const WhyChord& other)
        {
            const unsigned shared = focus.id.pcs & other.id.pcs;
            if (shared == 0)
                return other.name + " shares no notes with " + focus.name;
            return other.name + " shares " + notesText (shared, spellingOf (focus), focus.id.root) + " with " + focus.name;
        }
    }

    // Why `other` is (or isn't) lit against `focus` in `lens`.
    inline std::string whyRelated (RelationLens lens, const WhyChord& focus, const WhyChord& other, const WhyContext& ctx)
    {
        using namespace why_detail;
        using namespace relations_detail;
        if (! focus.id.valid() || ! other.id.valid())
            return {};
        if (focus.id == other.id)
            return focusLine (focus);
        const Spelling fs = spellingOf (focus), os = spellingOf (other);
        const int fr = focus.id.root, orr = other.id.root;
        const unsigned f = rel (focus.id.pcs, fr), o = rel (other.id.pcs, orr);
        const int up = mod12 (orr - fr);

        if (lens == RelationLens::Smooth)
        {
            const Relation r = smoothRelationTo (focus.id, other.id);
            const auto moves = voiceMoves (focus.id.pcs, other.id.pcs);
            if (r.distance == 0)
                return other.name + " has the same notes as " + focus.name + ": nothing moves.";
            const char* named = r.label == "P" ? "parallel (P)" : r.label == "R" ? "relative (R)" : r.label == "L" ? "leading-tone exchange (L)" : nullptr;
            if (named != nullptr && moves.size() == 1 && ! moves[0].added && ! moves[0].dropped)
                return other.name + " is " + focus.name + "\xe2\x80\x99s " + named + ": only " + moveText (moves[0], fs, os, true) + ".";
            const std::string steps = std::to_string (r.distance) + (r.distance == 1 ? " semitone" : " semitones");
            if (r.highlighted)
                return other.name + " is " + steps + " from " + focus.name + ": " + movesText (moves, fs, os) + ".";
            return other.name + " is " + steps + " from " + focus.name + ", more than Smooth\xe2\x80\x99s " + std::to_string (maxSmoothDistance) + ": "
                 + movesText (moves, fs, os) + ".";
        }

        if (lens == RelationLens::Bold)
        {
            const Relation r = boldRelationTo (focus.id, other.id, ctx.homeKey, ctx.homeScale);
            const std::string home = keyName (ctx.homeKey, ctx.homeScale);
            if (r.label == "mix")
            {
                const Scale from = borrowedFrom (other.id.pcs, ctx.homeKey, ctx.homeScale);
                const unsigned outside = other.id.pcs & ~scalePitchClasses (mod12 (ctx.homeKey), ctx.homeScale);
                const int n = countBits (outside);
                return other.name + (other.numeral.empty() ? "" : " (" + other.numeral + ")") + " is borrowed from " + keyName (ctx.homeKey, from) + ": "
                     + notesText (outside, os, ctx.homeKey) + (n == 1 ? " isn\xe2\x80\x99t" : " aren\xe2\x80\x99t") + " in " + home + ".";
            }
            if (r.label == "med")
            {
                const int apart = std::min (up, 12 - up);
                const unsigned shared = focus.id.pcs & other.id.pcs;
                return other.name + " is a chromatic mediant of " + focus.name + ": both " + (majorQuality (o) ? "major" : "minor") + ", roots "
                     + interval (apart) + " apart, " + (shared == 0 ? std::string ("no notes in common") : "sharing only " + notesText (shared, fs)) + ".";
            }
            if (r.label == "bII")
                return other.name + " is the major chord a semitone above " + focus.name + " (bII): its root slides down to " + fs.name (fr) + ".";
            if (r.label == "tt")
                return other.name + " is a tritone from " + focus.name + ", the same quality: as far round the circle of fifths as a chord goes.";
            if (mod12 (orr) == mod12 (fr))
                return other.name + " is on " + focus.name + "\xe2\x80\x99s root: Bold leaves that to Smooth\xe2\x80\x99s P.";
            return other.name + " is no contrast to " + focus.name + ": in " + home + ", and not a mediant, bII or tritone away.";
        }

        // Function.
        const Relation r = relationTo (focus.id, other.id, focus.numeral, ctx.focusTonic);
        const bool seventh = has (o, 10);
        if ((r.flags & Relation::Dominant) != 0)
        {
            std::string s = other.name + " is " + r.label + ", the dominant of " + focus.name + ": its " + os.name (fr + 11) + " leads up to " + fs.name (fr);
            if (seventh)
            {
                const int third = has (f, 4) ? fr + 4 : has (f, 3) ? fr + 3 : -1;
                if (third >= 0)
                    s += ", its " + os.name (orr + 10) + " falls to " + fs.name (third);
            }
            return s + ".";
        }
        if ((r.flags & Relation::Subdominant) != 0)
        {
            if (minorQuality (o))
                return other.name + " is " + r.label + ", the minor subdominant of " + focus.name + ": its " + os.name (fr + 8) + " falls a semitone to "
                     + fs.name (fr + 7) + ".";
            return other.name + " is " + r.label + ", the subdominant of " + focus.name + ": it holds " + fs.name (fr) + " and settles back on it (the plagal, \xe2\x80\x9c" "amen\xe2\x80\x9d close).";
        }
        if ((r.flags & Relation::Relative) != 0)
            return other.name + " is the relative " + (majorQuality (o) ? "major" : "minor") + " of " + focus.name + ": they share "
                 + notesText (focus.id.pcs & other.id.pcs, fs, fr) + ", and the key signature.";
        if ((r.flags & Relation::TritoneSub) != 0)
        {
            if (up == 1)
            {
                // Named as the dominant it stands in for has them (G7's B and F, not Db7's Cb).
                const std::string dominant = fs.name (fr + 7) + "7";
                const Spelling ds = spellingOf (ChordId { (1u << mod12 (fr + 7)) | (1u << mod12 (fr + 11)) | (1u << mod12 (fr + 2)), mod12 (fr + 7) }, dominant);
                return other.name + " is a tritone sub for " + dominant + ", the dominant of " + focus.name + ": the same tritone (" + ds.name (fr + 11)
                     + " and " + ds.name (fr + 5) + "), and its root slides down a semitone to " + fs.name (fr) + ".";
            }
            const std::string tritone = fs.name (orr + 4) + " and " + fs.name (orr + 10);   // as the focus has them
            return other.name + " stands in for " + focus.name + ", a tritone away: the same tritone (" + tritone + "), so it goes where " + focus.name + " goes.";
        }
        if (r.common >= 2)
            return commonText (focus, other) + ": " + std::to_string (r.common) + " notes in common.";
        return commonText (focus, other) + (r.common == 1 ? ", only one note," : "") + " and has no function towards it.";
    }

    // Why Next ▸ offers `next` after `focus`.
    inline std::string whyNext (RelationLens lens, const WhyChord& focus, const WhyChord& next, const WhyContext& ctx)
    {
        using namespace why_detail;
        using namespace relations_detail;
        if (! focus.id.valid() || ! next.id.valid())
            return {};
        const Spelling fs = spellingOf (focus), ns = spellingOf (next);
        if (lens == RelationLens::Smooth)
        {
            const int d = voiceLeadingDistance (focus.id.pcs, next.id.pcs);
            return next.name + " is the nearest chord on " + ns.name (next.id.root) + ", " + std::to_string (d) + (d == 1 ? " semitone" : " semitones")
                 + " from " + focus.name + ": " + movesText (voiceMoves (focus.id.pcs, next.id.pcs), fs, ns) + ".";
        }
        if (lens == RelationLens::Bold)
            return whyRelated (lens, focus, next, ctx);

        const int fr = focus.id.root, nr = next.id.root;
        const unsigned f = rel (focus.id.pcs, fr);
        const unsigned scale = scalePitchClasses (mod12 (ctx.homeKey), ctx.homeScale);
        const bool diatonic = has (scale, fr) && (focus.id.pcs & ~scale) == 0;
        const std::string home = keyName (ctx.homeKey, ctx.homeScale);
        if (! diatonic)
        {
            if (dominantOrMajor (f) && mod12 (nr - fr) == 5)
                return focus.name + " resolves to " + next.name + ": it is " + next.name + "\xe2\x80\x99s " + (has (f, 10) ? "V7" : "V") + ", and its "
                     + fs.name (fr + 4) + " leads up to " + ns.name (nr) + ".";
            return focus.name + (focus.numeral.empty() ? "" : " (" + focus.numeral + ")") + " is borrowed: " + next.name
                 + (next.numeral.empty() ? "" : " (" + next.numeral + ")") + " brings it back into " + home + ".";
        }
        const int up = mod12 (nr - fr);
        const int common = countBits (focus.id.pcs & next.id.pcs);
        std::string motion;
        switch (up)
        {
            case 5:  motion = "the root falls a 5th, the strongest pull there is"; break;
            case 7:  motion = "the root rises a 5th"; break;
            case 2:  motion = "the root steps up a tone"; break;
            case 10: motion = "the root steps down a tone"; break;
            case 1:  motion = "the root steps up a semitone"; break;
            case 11: motion = "the root steps down a semitone"; break;
            case 3: case 4: motion = "the root rises a 3rd"; break;
            case 8: case 9: motion = "the root falls a 3rd"; break;
            default: motion = "the root moves a tritone"; break;
        }
        if (up == 3 || up == 4 || up == 8 || up == 9)
            motion += ", keeping " + std::to_string (common) + (common == 1 ? " note" : " notes");
        return focus.numeral + " \xe2\x86\x92 " + next.numeral + " is a usual move in " + home + ": " + motion + ".";
    }
}
