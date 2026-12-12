// "Why" (1.10, Why.h): the one-line explanations of Chord Relations and Next ▸, in each lens.
// Expectations worked out by hand; then every lit chord of every home palette, and every Next ▸
// suggestion, has a line that reads as one.
#include "TestUtil.h"
#include "core/model/Why.h"

using namespace chordzimmer;
using testutil::check;

namespace
{
    WhyChord chord (const char* name, const char* numeral, int root, std::initializer_list<int> pcs)
    {
        unsigned m = 0;
        for (int pc : pcs)
            m |= 1u << (pc % 12);
        return { ChordId { m, root }, name, numeral };
    }

    WhyContext inC (bool tonic = true)
    {
        WhyContext c;
        c.homeKey = 0;
        c.homeScale = Scale::Major;
        c.focusTonic = tonic;
        return c;
    }

    void expect (const std::string& got, const std::string& want, const std::string& what)
    {
        check (got == want, what + (got == want ? "" : "\n        got:  " + got + "\n        want: " + want));
    }

    const WhyChord C = chord ("C", "I", 0, { 0, 4, 7 });
}

int main()
{
    const auto F = RelationLens::Function, S = RelationLens::Smooth, B = RelationLens::Bold;

    std::cout << "== Function ==\n";
    expect (whyRelated (F, C, chord ("G7", "V7", 7, { 7, 11, 2, 5 }), inC()),
            "G7 is V7, the dominant of C: its B leads up to C, its F falls to E.", "G7 against C: its leading note and its 7th");
    expect (whyRelated (F, chord ("Am", "vi", 9, { 9, 0, 4 }), chord ("E7", "III7", 4, { 4, 8, 11, 2 }), inC (false)),
            "E7 is V7/vi, the dominant of Am: its G# leads up to A, its D falls to C.", "E7 against Am: V7/vi, G# (E7's own spelling, not Ab)");
    expect (whyRelated (F, C, chord ("Fm", "iv", 5, { 5, 8, 0 }), inC()),
            "Fm is iv, the minor subdominant of C: its Ab falls a semitone to G.", "Fm against C: its Ab to G");
    expect (whyRelated (F, C, chord ("F", "IV", 5, { 5, 9, 0 }), inC()),
            "F is IV, the subdominant of C: it holds C and settles back on it (the plagal, \xe2\x80\x9c" "amen\xe2\x80\x9d close).", "F against C: plagal");
    expect (whyRelated (F, C, chord ("Am", "vi", 9, { 9, 0, 4 }), inC()),
            "Am is the relative minor of C: they share C and E, and the key signature.", "Am against C: relative");
    expect (whyRelated (F, C, chord ("Db7", "bII7", 1, { 1, 5, 8, 11 }), inC()),
            "Db7 is a tritone sub for G7, the dominant of C: the same tritone (B and F), and its root slides down a semitone to C.",
            "Db7 against C: the tritone named as G7 has it");
    expect (whyRelated (F, chord ("G7", "V7", 7, { 7, 11, 2, 5 }), chord ("Db7", "bII7", 1, { 1, 5, 8, 11 }), inC (false)),
            "Db7 stands in for G7, a tritone away: the same tritone (F and B), so it goes where G7 goes.", "Db7 against G7: stands in");
    expect (whyRelated (F, C, chord ("Em", "iii", 4, { 4, 7, 11 }), inC()), "Em shares E and G with C: 2 notes in common.", "Em against C: notes in common");
    expect (whyRelated (F, C, chord ("Ab", "bVI", 8, { 8, 0, 3 }), inC()),
            "Ab shares C with C, only one note, and has no function towards it.", "Ab against C: not lit, and why");
    expect (whyRelated (F, C, C, inC()), "C is the chord the others are measured against: they light by how they relate to it.", "the focus itself");
    {
        WhyContext fsharp;
        fsharp.homeKey = 6;
        fsharp.focusTonic = true;
        expect (whyRelated (F, chord ("F#", "I", 6, { 6, 10, 1 }), chord ("C#7", "V7", 1, { 1, 5, 8, 11 }), fsharp),
                "C#7 is V7, the dominant of F#: its E# leads up to F#, its B falls to A#.", "in F# major: E# and A#, spelled in their keys");
    }

    std::cout << "== Smooth ==\n";
    expect (whyRelated (S, C, chord ("Cm", "i", 0, { 0, 3, 7 }), inC()), "Cm is C\xe2\x80\x99s parallel (P): only E moves down a semitone to Eb.", "P");
    expect (whyRelated (S, C, chord ("Am", "vi", 9, { 9, 0, 4 }), inC()), "Am is C\xe2\x80\x99s relative (R): only G moves up a tone to A.", "R");
    expect (whyRelated (S, C, chord ("Em", "iii", 4, { 4, 7, 11 }), inC()),
            "Em is C\xe2\x80\x99s leading-tone exchange (L): only C moves down a semitone to B.", "L");
    expect (whyRelated (S, C, chord ("F", "IV", 5, { 5, 9, 0 }), inC()), "F is 3 semitones from C: E moves up a semitone to F, G up a tone to A.",
            "F: two voices move");
    expect (whyRelated (S, C, chord ("D", "II", 2, { 2, 6, 9 }), inC()),
            "D is 6 semitones from C, more than Smooth\xe2\x80\x99s 3: C moves up a tone to D, E up a tone to F#, G up a tone to A.", "D: too far, and why");
    expect (whyRelated (S, chord ("Em", "iii", 4, { 4, 7, 11 }), chord ("Cmaj7", "Imaj7", 0, { 0, 4, 7, 11 }), inC (false)),
            "Cmaj7 is 1 semitone from Em: adds C.", "Cmaj7 against Em: a voice added, not B moving");
    expect (whyRelated (S, chord ("Em", "iii", 4, { 4, 7, 11 }), chord ("E5", "iii5", 4, { 4, 11 }), inC (false)),
            "E5 is 3 semitones from Em: drops G.", "E5 against Em: a voice dropped");
    expect (whyRelated (S, chord ("Am7", "vi7", 9, { 9, 0, 4, 7 }), chord ("C6", "I6", 0, { 0, 4, 7, 9 }), inC (false)),
            "C6 has the same notes as Am7: nothing moves.", "the same notes");

    std::cout << "== Bold ==\n";
    const auto ab = whyRelated (B, C, chord ("Ab", "bVI", 8, { 8, 0, 3 }), inC());
    expect (ab, "Ab (bVI) is borrowed from C minor: Eb and Ab aren\xe2\x80\x99t in C major.", "Ab: borrowed, and its notes outside C major");
    expect (whyRelated (B, C, chord ("Edim", "iii\xc2\xb0", 4, { 4, 7, 10 }), inC()),
            "Edim (iii\xc2\xb0) is borrowed from C Mixolydian: Bb isn\xe2\x80\x99t in C major.", "Edim: its b5 is Bb, not A#");
    expect (whyRelated (S, chord ("C+", "I+", 0, { 0, 4, 8 }), C, inC (false)), "C is 1 semitone from C+: G# moves down a semitone to G.",
            "C+: its #5 is G#");
    expect (whyRelated (B, C, chord ("E", "III", 4, { 4, 8, 11 }), inC()),
            "E is a chromatic mediant of C: both major, roots a major 3rd apart, sharing only E.", "E: chromatic mediant");
    expect (whyRelated (B, chord ("Em", "iii", 4, { 4, 7, 11 }), chord ("F", "IV", 5, { 5, 9, 0 }), inC (false)),
            "F is the major chord a semitone above Em (bII): its root slides down to E.", "F against Em: bII");
    expect (whyRelated (B, chord ("B", "VII", 11, { 11, 3, 6 }), chord ("F", "IV", 5, { 5, 9, 0 }), inC (false)),
            "F is a tritone from B, the same quality: as far round the circle of fifths as a chord goes.", "F against B: a tritone");
    expect (whyRelated (B, C, chord ("F#", "#IV", 6, { 6, 10, 1 }), inC()), "F# (#IV) is borrowed from C Locrian: C#, F# and A# aren\xe2\x80\x99t in C major.",
            "F# against C: in C Locrian, so borrowed before a tritone");
    expect (whyRelated (B, C, chord ("Cm", "i", 0, { 0, 3, 7 }), inC()), "Cm is on C\xe2\x80\x99s root: Bold leaves that to Smooth\xe2\x80\x99s P.", "Cm: same root");
    expect (whyRelated (B, C, chord ("G", "V", 7, { 7, 11, 2 }), inC()), "G is no contrast to C: in C major, and not a mediant, bII or tritone away.",
            "G: not Bold, and why");

    std::cout << "== Next ==\n";
    expect (whyNext (F, C, chord ("F", "IV", 5, { 5, 9, 0 }), inC()),
            "I \xe2\x86\x92 IV is a usual move in C major: the root falls a 5th, the strongest pull there is.", "I to IV");
    expect (whyNext (F, C, chord ("Am", "vi", 9, { 9, 0, 4 }), inC()), "I \xe2\x86\x92 vi is a usual move in C major: the root falls a 3rd, keeping 2 notes.",
            "I to vi");
    expect (whyNext (F, chord ("E7", "V7/vi", 4, { 4, 8, 11, 2 }), chord ("Am", "vi", 9, { 9, 0, 4 }), inC (false)),
            "E7 resolves to Am: it is Am\xe2\x80\x99s V7, and its G# leads up to A.", "a secondary dominant resolves");
    expect (whyNext (F, chord ("Fm", "iv", 5, { 5, 8, 0 }), C, inC (false)), "Fm (iv) is borrowed: C (I) brings it back into C major.", "borrowed goes home");
    expect (whyNext (S, C, chord ("F", "IV", 5, { 5, 9, 0 }), inC()),
            "F is the nearest chord on F, 3 semitones from C: E moves up a semitone to F, G up a tone to A.", "Smooth: the moves");
    expect (whyNext (B, C, chord ("E", "III", 4, { 4, 8, 11 }), inC()), whyRelated (B, C, chord ("E", "III", 4, { 4, 8, 11 }), inC()), "Bold: as Relations");

    std::cout << "== every palette, every lens ==\n";
    {
        // Each home key and scale: every cell against every triad focus, and every Next suggestion.
        int lines = 0, bad = 0, longest = 0;
        std::string worst;
        for (int key : { 0, 2, 6, 10 })
            for (Scale scale : { Scale::Major, Scale::NaturalMinor, Scale::HarmonicMinor, Scale::Dorian })
            {
                PaletteContext ctx;
                ctx.paletteKey = ctx.homeKey = key;
                ctx.paletteScale = ctx.homeScale = scale;
                const auto grid = buildPalette (ctx);
                const auto* triads = grid.row ("triad");
                for (const auto& fc : triads->cells)
                {
                    if (! fc.exists)
                        continue;
                    const WhyChord focus { ChordId::of (fc), fc.name, fc.numeral };
                    const auto bare = relations_detail::bareNumeral (fc.numeral);
                    WhyContext wc;
                    wc.homeKey = key;
                    wc.homeScale = scale;
                    wc.focusTonic = bare == "I" || bare == "i";
                    const auto judge = [&] (const std::string& s)
                    {
                        ++lines;
                        longest = std::max (longest, (int) s.size());
                        const bool ok = s.size() > 20 && s.size() <= 200 && s.back() == '.' && s.find ("  ") == std::string::npos
                                        && s.find (" .") == std::string::npos && s.find ("()") == std::string::npos;
                        if (! ok && ++bad == 1)
                            worst = s;
                    };
                    for (int l = 0; l < numRelationLenses; ++l)
                    {
                        const auto lens = (RelationLens) l;
                        for (const auto& row : grid.rows)
                            for (const auto& c : row.cells)
                                if (c.exists)
                                    judge (whyRelated (lens, focus, { ChordId::of (c), c.name, c.numeral }, wc));
                        for (const auto& n : nextChords (focus.id, key, scale, 5, lens))
                            judge (whyNext (lens, focus, { ChordId::of (n), n.name, n.numeral }, wc));
                    }
                }
            }
        check (bad == 0 && lines > 3000, std::to_string (lines) + " lines, each a sentence of 21-200 characters (longest " + std::to_string (longest) + ")"
                                             + (bad ? "; first bad: " + worst : ""));
    }
    return testutil::finish ("test_why");
}
