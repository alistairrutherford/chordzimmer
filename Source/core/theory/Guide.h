// The guide keyboard (1.5; our own design). Plain C++, no JUCE.
//
// For a chord (its pitch classes and root) and the home scale, every pitch class gets a role,
// which the on-screen keyboard shows as a colour band, so a bassline or a melody can be found by
// eye:
//
//   Root        the chord's root
//   ChordTone   the 3rd and 5th: a minor or major 3rd, and a perfect, diminished or augmented
//               5th (the diminished and augmented ones only when the chord has no perfect 5th);
//               a sus chord's 2nd or 4th stands in for its 3rd (only when it has no 3rd)
//   Extension   any other chord note: 6ths, 7ths, 9ths, 11ths, 13ths, altered tones
//   InKey       not in the chord, but in the home scale: passing notes
//   None        neither: out of key
//
// With no chord (pitch classes 0 or no root) the home scale's notes are InKey and the rest None.
#pragma once

#include "PaletteBuilder.h"
#include <array>
#include <cstdint>

namespace chordzimmer
{
    enum class GuideRole : uint8_t { None, InKey, Extension, ChordTone, Root };

    inline const char* guideRoleName (GuideRole r) noexcept
    {
        switch (r)
        {
            case GuideRole::Root:      return "root";
            case GuideRole::ChordTone: return "chord";
            case GuideRole::Extension: return "extension";
            case GuideRole::InKey:     return "in key";
            default:                   return "out of key";
        }
    }

    using GuideRoles = std::array<GuideRole, 12>;

    inline GuideRoles guideRoles (unsigned chordPcs, int root, unsigned scalePcs) noexcept
    {
        const auto mod12 = [] (int v) { return ((v % 12) + 12) % 12; };
        const auto has = [] (unsigned m, int pc) { return ((m >> pc) & 1u) != 0; };
        GuideRoles roles {};
        const bool chord = chordPcs != 0 && root >= 0;
        unsigned rel = 0;                                   // the chord's intervals above its root
        if (chord)
            for (int pc = 0; pc < 12; ++pc)
                if (has (chordPcs, pc))
                    rel |= 1u << mod12 (pc - root);
        const bool third = has (rel, 3) || has (rel, 4), fifth = has (rel, 7);
        for (int pc = 0; pc < 12; ++pc)
        {
            GuideRole r = has (scalePcs, pc) ? GuideRole::InKey : GuideRole::None;
            if (chord && has (chordPcs, pc))
            {
                const int i = mod12 (pc - root);
                if (i == 0)
                    r = GuideRole::Root;
                else if (i == 3 || i == 4 || i == 7 || ((i == 6 || i == 8) && ! fifth) || ((i == 2 || i == 5) && ! third))
                    r = GuideRole::ChordTone;
                else
                    r = GuideRole::Extension;
            }
            roles[(size_t) pc] = r;
        }
        return roles;
    }
}
