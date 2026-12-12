// Guide keyboard tests (1.5, Guide.h): each pitch class's role for a chord in a home scale. Every
// expectation was worked out by hand.
#include "TestUtil.h"
#include "core/theory/Guide.h"
#include <iostream>
#include <string>

using namespace chordzimmer;
using testutil::check;

namespace
{
    enum { C = 0, Db = 1, D = 2, Eb = 3, E = 4, F = 5, Gb = 6, G = 7, Ab = 8, A = 9, Bb = 10, B = 11 };

    unsigned mask (std::initializer_list<int> pcs)
    {
        unsigned m = 0;
        for (int p : pcs)
            m |= 1u << (((p % 12) + 12) % 12);
        return m;
    }

    // One letter per pitch class from C: R root, c chord tone, x extension, k in key, . out.
    std::string roles (std::initializer_list<int> chord, int root, unsigned scale)
    {
        const auto r = guideRoles (mask (chord), root, scale);
        std::string s;
        for (auto role : r)
            s += role == GuideRole::Root ? 'R' : role == GuideRole::ChordTone ? 'c' : role == GuideRole::Extension ? 'x' : role == GuideRole::InKey ? 'k' : '.';
        return s;
    }
}

int main()
{
    const unsigned cMajor = scalePitchClasses (C, Scale::Major);
    std::cout << "== C major ==\n";
    //                                                     C C# D D# E F F# G G# A A# B
    check (roles ({ C, E, G }, C, cMajor) == "R.k.ck.c.k.k", "C: C root, E G chord, D F A B in key, the black keys out");
    check (roles ({ G, B, D, F }, G, cMajor) == "k.c.kx.R.k.c", "G7: G root, B D chord, F an extension");
    check (roles ({ A, C, E }, A, cMajor) == "c.k.ck.k.R.k", "Am: A root, C E chord");
    check (roles ({ C, E, G, B, D }, C, cMajor) == "R.x.ck.c.k.x", "Cmaj9: B and D extensions");
    check (roles ({ C, E, G, A }, C, cMajor) == "R.k.ck.c.x.k", "C6: A an extension");
    check (roles ({ C, F, G }, C, cMajor) == "R.k.kc.c.k.k", "Csus4: F stands in for the 3rd");
    check (roles ({ C, D, G }, C, cMajor) == "R.c.kk.c.k.k", "Csus2: D stands in for the 3rd");
    check (roles ({ B, D, F }, B, cMajor) == "k.c.kc.k.k.R", "Bdim: F, the diminished 5th, is a chord tone (no perfect 5th)");
    check (roles ({ C, E, Ab }, C, cMajor) == "R.k.ck.kck.k", "Caug: G#, the augmented 5th, is a chord tone; G stays in key");
    check (roles ({ C, E, Gb, G }, C, cMajor) == "R.k.ckxc.k.k", "C(#11) with its 5th: F# an extension");
    check (roles ({ G, B, D, F, Ab }, G, cMajor) == "k.c.kx.Rxk.c", "G7b9: Ab an extension, out of key or not");
    check (roles ({ Bb, D, F }, Bb, cMajor) == "k.c.kc.k.kRk", "Bb (borrowed): its root out of key but still the root");

    std::cout << "== no chord, other scales ==\n";
    check (roles ({}, -1, cMajor) == "k.k.kk.k.k.k" && roles ({ C, E, G }, -1, cMajor) == "k.k.kk.k.k.k",
           "no chord (or no root): the scale alone");
    const unsigned aHarm = scalePitchClasses (A, Scale::HarmonicMinor);   // A B C D E F G#
    check (roles ({ E, Ab, B, D }, E, aHarm) == "k.x.Rk..ck.c", "E7 in A harmonic minor: G# chord tone, D extension, G out");
    check (std::string (guideRoleName (GuideRole::InKey)) == "in key" && std::string (guideRoleName (GuideRole::None)) == "out of key",
           "role names");
    return testutil::finish ("test_guide");
}
