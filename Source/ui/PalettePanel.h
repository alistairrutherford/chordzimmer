// The chord palette (PLAN.md §3.1, §5 item 3, §5.1; Phase 4): the 7 degree columns of the
// palette's key and mode × the tier rows of PaletteTiers.h (PaletteBuilder.h builds the grid).
//
//   header      each column's numeral relative to the home key (a borrowed column reads bVII,
//               iv …) and its root
//   rows        bottom to top: Other (5, sus2, sus4), Triads, Sixths & sevenths, Colour,
//               Extended, Altered; the row's label on the left. About four rows show; the wheel
//               scrolls; the triads are in view at first
//   cells       Night Studio orbs (Theme.h): the chord's family colour, filled when every note is
//               in the home key, a hollow ring when not; the name, and the numeral under it. An
//               empty cell is a faint dot. Hover lifts the orb and the Info View says the notes,
//               and which are out of key; the chord the timeline plays glows with the beat
//
// Click to hear a cell (until the mouse is let go); drag it onto the timeline; double-click to
// add it at the timeline's insertion marker; right-click to add it there or as a new section.
// While the Match popover is open (MatchPanel.h), the matched cells carry their rank and the
// others fade.
//
// Chord Relations (PLAN.md §3.5, Phase 6; Relations.h), the toggle in the title row: for the
// focus chord (the cell last clicked, or the timeline chord selected) every cell shows its
// function as an amber tag (V/vi, IV/vi, rel, sub), its notes in common with the focus as dots
// and its voice-leading distance as a number; cells with no function and under two notes in
// common fade; the focus has a white ring. Next ▸, beside the toggle, suggests five follow-ups
// (click to hear, double-click to add at the marker).
//
// Lenses (1.4), the menu button beside the toggle: Function (the above), Smooth (cells within 3
// semitones of voice leading light, P/L/R tags) or Bold (borrowed "mix", chromatic mediants
// "med", "bII", "tt"); Next ▸ follows the lens, and so does the timeline's Replace with ▸.
//
// Why (1.10, Why.h): while Relations is on, a hovered cell's Info View text starts with one line
// saying why it is lit (or isn't) against the focus, in the lens; a hovered Next ▸ chip says why
// it is suggested.
//
// Two keys (1.6, TwoKeys.h), the 2 Keys button over the row labels: a second band under the
// first, the palette's key in another mode (the parallel one at first; its label's menu picks
// any), the same rows column under column, scrolled together. Its cells do all the first's do;
// Match ranks the first band's only.
#pragma once

#include "Keyboards.h"
#include "Theme.h"
#include "../core/theory/CircleOfFifths.h"
#include "../core/theory/PaletteBuilder.h"
#include "../core/theory/TwoKeys.h"
#include "../core/model/Why.h"

namespace chordzimmer::ui
{
    // Next ▸: the focus's suggested follow-ups as small chips.
    class NextStrip : public juce::Component,
                      public juce::SettableTooltipClient
    {
    public:
        NextStrip();
        void setChords (const std::vector<PaletteCell>&);
        const std::vector<PaletteCell>& getChords() const noexcept { return chords; }
        juce::Rectangle<float> chipBounds (int) const;
        int chipAt (juce::Point<float>) const;
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override;
        std::function<void (const ProgressionChord&)> onPreview, onAdd;
        std::function<void()> onEndPreview;
        std::function<juce::String (const PaletteCell&)> explain;   // why a chip is suggested (1.10)
        juce::String describe (int chip) const;
        void refreshTip();

    private:
        std::vector<PaletteCell> chords;
        int hoveredChip = -1;
    };

    // The second band's label: its key and mode, and a menu of modes on a click.
    class BandLabel : public juce::Component
    {
    public:
        BandLabel();
        void setText (const juce::String&);
        const juce::String& getText() const noexcept { return text; }
        void paint (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent&) override;
        std::function<void()> onClick;

    private:
        juce::String text;
    };

    class PalettePanel : public juce::Component,
                         public juce::SettableTooltipClient
    {
    public:
        explicit PalettePanel (ChordZimmerProcessor&);
        ~PalettePanel() override;

        // The palette's key and mode and the home key (the navigator). Rebuilds the grid when
        // they change.
        void setContext (const PaletteContext&);
        const PaletteGrid& getGrid() const noexcept { return grid; }

        // The chord the timeline sounds (its pitch classes and root; 0 / -1 for none) and the
        // playhead's beat (for the pulse).
        void setSounding (unsigned pitchClasses, int root, double playhead);

        // Match (PLAN.md §3.4, §5.1, Phase 5): ranked cells get an amber rank badge and the rest
        // fade to 30 %, while `active`.
        // Each pair is (variant × numPaletteColumns + degree, rank).
        void setMatchRanks (const std::vector<std::pair<int, int>>& cellRanks, bool active);
        int matchRank (int variant, int degree) const noexcept;   // 0: none
        bool matchShown() const noexcept { return matchActive; }

        // Chord Relations (Phase 6): the focus (its numeral in the home key, and whether it is the
        // home tonic); the relations shown while the toggle is on.
        void setFocus (const ChordId&, const std::string& numeral, bool tonic, const std::string& name = {});
        const ChordId& getFocus() const noexcept { return focus; }
        bool relationsShown() const noexcept { return relationsButton.getToggleState(); }
        void showRelations (bool);
        // Lenses (1.4, Relations.h): which relations light, and what Next ▸ offers.
        void setLens (RelationLens);
        RelationLens getLens() const noexcept { return lens; }
        juce::TextButton lensButton;
        std::function<void (RelationLens)> onLens;   // the menu chose a lens
        const Relation& relationOf (int variant, int degree, int band = 0) const noexcept
        {
            return (band == 1 ? relations2 : relations)[(size_t) variant][(size_t) degree];
        }
        std::function<void (const PaletteCell&)> onFocus;   // a cell was clicked
        juce::TextButton relationsButton { "Relations" };
        // Follow (1.2): the editor brings the chord that's playing on screen while it's ticked.
        juce::ToggleButton followBox { "Follow" };
        bool following() const noexcept { return followBox.getToggleState(); }
        std::function<void (bool)> onFollow;
        NextStrip next;

        // Two keys (1.6): on or off, and the second band's mode (secondScaleAuto or a Scale).
        void setTwoKeys (bool on, int choice);
        bool twoKeysShown() const noexcept { return twoKeys; }
        int secondChoice() const noexcept { return choice; }
        const PaletteGrid& getSecondGrid() const noexcept { return grid2; }
        std::function<void (bool, int)> onTwoKeys;   // the button or the menu changed them
        juce::TextButton twoKeysButton { "2 Keys" };
        BandLabel secondLabel;

        // Rows: `firstRow` is the bottom one shown (a variant index, 0 = "5").
        int firstRow() const noexcept { return bottomRow; }
        int visibleRows() const noexcept;
        void scrollRows (int delta);
        void showRow (int variant);               // scrolls it into view

        struct CellRef
        {
            int variant = -1, degree = -1;
            int band = 0;                  // 1: the second key's band (two keys)
            bool valid() const noexcept { return variant >= 0 && degree >= 0; }
            bool operator== (const CellRef& o) const noexcept { return variant == o.variant && degree == o.degree && band == o.band; }
        };
        CellRef cellAt (juce::Point<float>) const;          // an existing cell shown there, or invalid
        juce::Rectangle<float> cellBounds (CellRef) const;  // its orb; empty when not shown
        const PaletteCell* cell (CellRef) const noexcept;

        // Double-click and the menu (the editor sends them to the timeline).
        std::function<void (const ProgressionChord&)> onAdd, onAddAsSection;

        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

        // What the Info View shows for a cell: name, numeral, notes, in or out of key.
        juce::String describe (CellRef) const;

    private:
        juce::Rectangle<int> headerArea() const;
        juce::Rectangle<int> rowsArea() const;
        juce::Rectangle<int> labelArea() const;
        juce::Rectangle<int> bandArea (int band) const;   // the rows of a band (both: rowsArea)
        int numBands() const noexcept { return twoKeys ? 2 : 1; }
        void showSecondMenu();
        void updateSecond();
        float rowHeight() const;
        void endPreview();
        void showMenu (CellRef);
        void updateRelations();
        WhyContext whyContext() const;
        void showLensMenu();

        ChordZimmerProcessor& processor;
        PaletteContext context;
        PaletteGrid grid;
        Spelling spelling;
        int bottomRow = 0;
        float wheelAccumulator = 0.0f;
        CellRef hovered, pressed;
        bool previewing = false, dragging = false;
        juce::Point<float> pressedAt;
        unsigned soundingPcs = 0;
        int soundingRoot = -1;
        float pulse = 0.0f;
        std::array<std::array<int8_t, numPaletteColumns>, numTierVariants> ranks {};
        bool matchActive = false;
        ChordId focus;
        std::string focusNumeral, focusName;
        bool focusTonic = false;
        RelationLens lens = RelationLens::Function;
        std::array<std::array<Relation, numPaletteColumns>, numTierVariants> relations {}, relations2 {};
        bool twoKeys = false;
        int choice = secondScaleAuto;
        PaletteContext context2;
        PaletteGrid grid2;
        Spelling spelling2;

        static constexpr int padding = 10, titleHeight = 22, headerHeight = 30, labelWidth = 52, scrollWidth = 6, dividerHeight = 20;
    };
}
