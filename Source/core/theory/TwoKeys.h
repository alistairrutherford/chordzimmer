// The two-key palette (1.6; our own design). Plain C++, no JUCE.
//
// With 2 Keys on, the palette shows a second band under the first: the same key (the palette's,
// so ◀ ▶ move both) in another mode, the same rows, column under column, so major and minor
// (or any two modes) can be compared and borrowed from without switching. Numerals and in-key
// marks stay measured against the home key.
//
// The second band's mode is a choice: Automatic (the parallel one: Natural Minor under a major
// family scale, Major under anything else) or any scale.
#pragma once

#include "KeyProfiles.h"
#include "PaletteBuilder.h"

namespace chordzimmer
{
    constexpr int secondScaleAuto = -1;

    // The scale the second band shows for a choice (secondScaleAuto or a Scale's index).
    inline Scale secondScaleFor (Scale paletteScale, int choice) noexcept
    {
        if (choice >= 0 && choice < numScales)
            return (Scale) choice;
        return scaleFamily (paletteScale) == ScaleFamily::Major ? Scale::NaturalMinor : Scale::Major;
    }

    // A saved choice read back: anything out of range is Automatic.
    inline int secondScaleChoice (int saved) noexcept { return saved >= 0 && saved < numScales ? saved : secondScaleAuto; }

    // The second band's context: the palette's key, the scale chosen, the same home and spelling.
    inline PaletteContext secondContext (const PaletteContext& first, int choice) noexcept
    {
        PaletteContext c = first;
        c.paletteScale = secondScaleFor (first.paletteScale, choice);
        return c;
    }
}
