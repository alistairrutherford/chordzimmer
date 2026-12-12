// Two-key palette tests (1.6, TwoKeys.h): the second band's scale and its palette. Every
// expected numeral and chord was worked out by hand.
#include "TestUtil.h"
#include "core/theory/TwoKeys.h"
#include <iostream>
#include <string>

using namespace chordzimmer;
using testutil::check;

namespace
{
    std::string numerals (const PaletteGrid& g)
    {
        std::string s;
        for (const auto& c : g.columns)
            s += (s.empty() ? "" : " ") + c.numeral;
        return s;
    }

    // A row's chords, "*" after one out of the home key; "-" for an empty cell.
    std::string row (const PaletteGrid& g, const char* label)
    {
        for (const auto& r : g.rows)
            if (std::string (r.label) == label)
            {
                std::string s;
                for (const auto& c : r.cells)
                    s += (s.empty() ? "" : " ") + (c.exists ? c.name + (c.inKey ? "" : "*") : std::string ("-"));
                return s;
            }
        return "?";
    }
}

int main()
{
    std::cout << "== the second band's scale ==\n";
    check (secondScaleFor (Scale::Major, secondScaleAuto) == Scale::NaturalMinor && secondScaleFor (Scale::Lydian, secondScaleAuto) == Scale::NaturalMinor
               && secondScaleFor (Scale::Mixolydian, secondScaleAuto) == Scale::NaturalMinor,
           "Automatic under a major family scale (Major, Lydian, Mixolydian): Natural Minor");
    check (secondScaleFor (Scale::NaturalMinor, secondScaleAuto) == Scale::Major && secondScaleFor (Scale::Dorian, secondScaleAuto) == Scale::Major
               && secondScaleFor (Scale::HarmonicMinor, secondScaleAuto) == Scale::Major && secondScaleFor (Scale::Locrian, secondScaleAuto) == Scale::Major,
           "Automatic under a minor scale or Locrian: Major");
    check (secondScaleFor (Scale::Major, (int) Scale::Dorian) == Scale::Dorian && secondScaleFor (Scale::Major, (int) Scale::Major) == Scale::Major,
           "a scale chosen is kept, even the palette's own");
    check (secondScaleChoice (-5) == secondScaleAuto && secondScaleChoice (numScales) == secondScaleAuto && secondScaleChoice (4) == 4,
           "a saved choice out of range reads back as Automatic");

    std::cout << "== the second band's palette ==\n";
    const PaletteContext home;   // C major at home
    const auto cMinor = buildPalette (secondContext (home, secondScaleAuto));
    check (numerals (cMinor) == "i ii° bIII iv v bVI bVII", "under C major: C minor, numerals against C major (" + numerals (cMinor) + ")");
    check (row (cMinor, "triad") == "Cm* Ddim* Eb* Fm* Gm* Ab* Bb*", "its triads, all out of C major (" + row (cMinor, "triad") + ")");
    check (row (cMinor, "7") == "Cm7* Dm7b5* - Fm7* Gm7* - Bb7*", "its 7ths: none on bIII or bVI (" + row (cMinor, "7") + ")");

    const PaletteContext f { 5, Scale::Major, 0, Scale::Major, -1 };   // a fifth down
    const auto fMinor = buildPalette (secondContext (f, secondScaleAuto));
    check (numerals (fMinor) == "iv v° bVI bvii i bII bIII" && row (fMinor, "triad") == "Fm* Gdim* Ab* Bbm* Cm* Db* Eb*",
           "a fifth down: F minor under F major, still against C (" + numerals (fMinor) + " / " + row (fMinor, "triad") + ")");

    const PaletteContext aMinor { 9, Scale::NaturalMinor, 9, Scale::NaturalMinor, 0 };
    const auto aMajor = buildPalette (secondContext (aMinor, secondScaleAuto));
    check (numerals (aMajor) == "I ii #iii IV V #vi #vii°" && row (aMajor, "triad") == "A* Bm* C#m* D* E* F#m* G#dim*",
           "home A minor: A major under it, every triad with F# or G# out of key (" + numerals (aMajor) + " / " + row (aMajor, "triad") + ")");

    const auto cDorian = buildPalette (secondContext (home, (int) Scale::Dorian));
    check (numerals (cDorian) == "i ii bIII IV v vi° bVII" && row (cDorian, "triad") == "Cm* Dm Eb* F Gm* Adim* Bb*",
           "C Dorian chosen: Dm and F in C major (" + row (cDorian, "triad") + ")");
    const auto same = secondContext (home, secondScaleAuto);
    check (same.paletteKey == 0 && same.homeKey == 0 && same.homeScale == Scale::Major && same.fifths == 0,
           "the second context keeps the palette's key, the home key and the spelling");
    return testutil::finish ("test_twokeys");
}
