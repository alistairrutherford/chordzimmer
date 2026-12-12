#include "PalettePanel.h"
#include "TimelinePanel.h"

namespace chordzimmer::ui
{
    namespace
    {
        constexpr float minRowHeight = 36.0f;   // about four rows at the default size (PLAN.md §3.1)
        constexpr float minBandRowHeight = 28.0f;   // two keys (1.6): two rows a band at the default size
        constexpr float compactOrb = 28.0f;     // an orb shorter than this shows its name only

        int triadRow() noexcept
        {
            for (int v = 0; v < numTierVariants; ++v)
                if (tierVariants[v].tier == Tier::Triads)
                    return v;
            return 0;
        }
    }

    //==========================================================================
    NextStrip::NextStrip() { setComponentID ("display.next"); }

    void NextStrip::setChords (const std::vector<PaletteCell>& c)
    {
        const bool same = c.size() == chords.size()
                       && std::equal (c.begin(), c.end(), chords.begin(), [] (const PaletteCell& a, const PaletteCell& b) { return a.name == b.name && a.root == b.root; });
        if (same)
            return;
        chords = c;
        refreshTip();
        repaint();
    }

    juce::String NextStrip::describe (int i) const
    {
        if (i < 0 || i >= (int) chords.size())
            return {};
        const auto& c = chords[(size_t) i];
        const auto why = explain ? explain (c) : juce::String();
        return (why.isNotEmpty() ? why + " " : juce::String()) + "Click to hear " + juce::String::fromUTF8 (c.name.c_str()) + ", double-click to add it at the marker.";
    }

    void NextStrip::refreshTip() { setTooltip (describe (hoveredChip)); }

    void NextStrip::mouseMove (const juce::MouseEvent& e)
    {
        const int i = chipAt (e.position);
        if (i == hoveredChip)
            return;
        hoveredChip = i;
        refreshTip();
    }

    void NextStrip::mouseExit (const juce::MouseEvent&)
    {
        hoveredChip = -1;
        refreshTip();
    }

    juce::Rectangle<float> NextStrip::chipBounds (int i) const
    {
        const auto r = getLocalBounds().toFloat().withTrimmedLeft (44.0f);
        const float w = juce::jmin (64.0f, r.getWidth() / 5.0f);
        return { r.getX() + w * (float) i, r.getY(), w - 4.0f, r.getHeight() };
    }

    int NextStrip::chipAt (juce::Point<float> p) const
    {
        for (int i = 0; i < (int) chords.size(); ++i)
            if (chipBounds (i).contains (p))
                return i;
        return -1;
    }

    void NextStrip::paint (juce::Graphics& g)
    {
        g.setColour (colours::dim);
        g.setFont (font (11.0f, true));
        g.drawText (juce::String::fromUTF8 ("Next \xe2\x96\xb8"), getLocalBounds().removeFromLeft (44), juce::Justification::centredLeft);
        if (chords.empty())
        {
            g.setColour (colours::faint);
            g.setFont (font (11.0f));
            g.drawText ("click a chord", getLocalBounds().withTrimmedLeft (44), juce::Justification::centredLeft);
            return;
        }
        for (int i = 0; i < (int) chords.size(); ++i)
        {
            const auto& c = chords[(size_t) i];
            const auto r = chipBounds (i);
            drawChordOrb (g, r, c.family, c.inKey, 0.0f, r.getHeight() * 0.5f);
            g.setColour (c.inKey && c.family == ChordFamily::Major ? night::bgTop : night::text);
            g.setFont (headingFont (11.0f, true));
            g.drawFittedText (juce::String::fromUTF8 (c.name.c_str()), r.toNearestInt().reduced (4, 0), juce::Justification::centred, 1, 0.6f);
        }
    }

    void NextStrip::mouseDown (const juce::MouseEvent& e)
    {
        if (const int i = chipAt (e.position); i >= 0 && onPreview)
            onPreview (progressionChordFromCell (chords[(size_t) i]));
    }

    void NextStrip::mouseUp (const juce::MouseEvent&)
    {
        if (onEndPreview)
            onEndPreview();
    }

    void NextStrip::mouseDoubleClick (const juce::MouseEvent& e)
    {
        if (const int i = chipAt (e.position); i >= 0 && onAdd)
            onAdd (progressionChordFromCell (chords[(size_t) i]));
    }

    //==========================================================================
    BandLabel::BandLabel()
    {
        setComponentID ("ui.secondKey");
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    void BandLabel::setText (const juce::String& t)
    {
        if (t != text)
        {
            text = t;
            repaint();
        }
    }

    void BandLabel::paint (juce::Graphics& g)
    {
        const auto r = getLocalBounds().toFloat();
        g.setFont (headingFont (11.0f, true));
        const float w = (float) juce::GlyphArrangement::getStringWidthInt (headingFont (11.0f, true), text) + 12.0f;
        g.setColour (colours::outline.withAlpha (0.7f));
        g.fillRect (r.getX() + w, r.getCentreY() - 0.5f, r.getWidth() - w, 1.0f);
        g.setColour (night::accent);
        g.drawText (text, r.withTrimmedLeft (4.0f), juce::Justification::centredLeft);
    }

    void BandLabel::mouseUp (const juce::MouseEvent& e)
    {
        if (onClick && getLocalBounds().contains (e.getPosition()))
            onClick();
    }

    //==========================================================================
    PalettePanel::PalettePanel (ChordZimmerProcessor& p) : processor (p)
    {
        setComponentID ("display.palette");
        relationsButton.setComponentID ("ui.relations");
        relationsButton.setClickingTogglesState (true);
        relationsButton.onClick = [this] { showRelations (relationsButton.getToggleState()); };
        addAndMakeVisible (relationsButton);
        lensButton.setComponentID ("ui.relationsLens");
        lensButton.onClick = [this] { showLensMenu(); };
        addAndMakeVisible (lensButton);
        setLens (RelationLens::Function);
        followBox.setComponentID ("ui.follow");
        followBox.onClick = [this] { if (onFollow) onFollow (followBox.getToggleState()); };
        addAndMakeVisible (followBox);
        next.onPreview = [this] (const ProgressionChord& c) { processor.previewChord (c); };
        next.onEndPreview = [this] { processor.endPreview(); };
        next.onAdd = [this] (const ProgressionChord& c) { if (onAdd) onAdd (c); };
        next.explain = [this] (const PaletteCell& c)
        {
            return juce::String::fromUTF8 (whyNext (lens, { focus, focusName, focusNumeral }, { ChordId::of (c), c.name, c.numeral }, whyContext()).c_str());
        };
        addChildComponent (next);
        twoKeysButton.setComponentID ("ui.twoKeys");
        twoKeysButton.setClickingTogglesState (true);
        twoKeysButton.onClick = [this]
        {
            setTwoKeys (twoKeysButton.getToggleState(), choice);
            if (onTwoKeys)
                onTwoKeys (twoKeys, choice);
        };
        addAndMakeVisible (twoKeysButton);
        secondLabel.onClick = [this] { showSecondMenu(); };
        addChildComponent (secondLabel);
        context.paletteKey = -1;                  // so the first setContext builds
        setContext ({});
        bottomRow = juce::jmax (0, triadRow() - 1);   // PLAN.md §3.1: the triads in view at first
    }

    PalettePanel::~PalettePanel() { endPreview(); }

    void PalettePanel::setContext (const PaletteContext& c)
    {
        if (c.paletteKey == context.paletteKey && c.paletteScale == context.paletteScale && c.homeKey == context.homeKey && c.homeScale == context.homeScale
            && c.fifths == context.fifths)
            return;
        context = c;
        grid = buildPalette (context);
        spelling = makeSpelling (context.paletteKey, context.paletteScale, context.fifths);
        updateSecond();
        updateRelations();
        repaint();
    }

    void PalettePanel::setSounding (unsigned pcs, int root, double playhead)
    {
        const float p = playhead >= 0.0 ? (float) juce::square (1.0 - (playhead - std::floor (playhead))) : 0.0f;
        if (pcs == soundingPcs && root == soundingRoot && (pcs == 0 || std::abs (p - pulse) < 0.02f))
            return;
        soundingPcs = pcs;
        soundingRoot = root;
        pulse = p;
        repaint();
    }

    void PalettePanel::setMatchRanks (const std::vector<std::pair<int, int>>& list, bool active)
    {
        std::array<std::array<int8_t, numPaletteColumns>, numTierVariants> next {};
        for (const auto& [cellIndex, rank] : list)
        {
            const int v = cellIndex / numPaletteColumns, d = cellIndex % numPaletteColumns;
            if (v >= 0 && v < numTierVariants && rank > 0 && rank < 100)
                next[(size_t) v][(size_t) d] = (int8_t) rank;
        }
        if (next == ranks && active == matchActive)
            return;
        ranks = next;
        matchActive = active;
        repaint();
    }

    void PalettePanel::setFocus (const ChordId& f, const std::string& numeral, bool tonic, const std::string& name)
    {
        if (f == focus && numeral == focusNumeral && tonic == focusTonic && name == focusName)
            return;
        focus = f;
        focusNumeral = numeral;
        focusTonic = tonic;
        focusName = name;
        updateRelations();
        repaint();
    }

    void PalettePanel::showRelations (bool shown)
    {
        relationsButton.setToggleState (shown, juce::dontSendNotification);
        next.setVisible (shown);
        setTooltip (describe (hovered));
        repaint();
    }

    void PalettePanel::updateRelations()
    {
        relations = paletteRelations (grid, focus, focusNumeral, focusTonic, lens);
        relations2 = twoKeys ? paletteRelations (grid2, focus, focusNumeral, focusTonic, lens) : decltype (relations2) {};
        next.setChords (nextChords (focus, context.homeKey, context.homeScale, 5, lens));
        next.refreshTip();
        setTooltip (describe (hovered));
    }

    void PalettePanel::setTwoKeys (bool on, int c)
    {
        c = secondScaleChoice (c);
        twoKeysButton.setToggleState (on, juce::dontSendNotification);
        if (on == twoKeys && c == choice)
            return;
        twoKeys = on;
        choice = c;
        secondLabel.setVisible (on);
        hovered = pressed = {};
        updateSecond();
        updateRelations();
        if (on && bottomRow == juce::jmax (0, triadRow() - 1))
            bottomRow = triadRow();            // two rows a band: the triads and the row above, not sus4
        resized();
        repaint();
    }

    // The second band (1.6): the palette's key in the mode chosen, against the same home.
    void PalettePanel::updateSecond()
    {
        context2 = secondContext (context, choice);
        grid2 = buildPalette (context2);
        spelling2 = makeSpelling (context2.paletteKey, context2.paletteScale, context2.fifths);
        secondLabel.setText (juce::String (spelling2.name (context2.paletteKey)) + " " + scaleInfo (context2.paletteScale).name
                             + (choice == secondScaleAuto ? juce::String (" (parallel)") : juce::String()) + juce::String::fromUTF8 (" \xe2\x96\xbe"));
    }

    void PalettePanel::showSecondMenu()
    {
        juce::Component::SafePointer<PalettePanel> self (this);
        const auto pick = [self] (int c)
        {
            if (self == nullptr)
                return;
            self->setTwoKeys (true, c);
            if (self->onTwoKeys)
                self->onTwoKeys (true, c);
        };
        juce::PopupMenu menu;
        menu.addSectionHeader ("Second key: " + juce::String (spelling.name (context.paletteKey)) + " in");
        menu.addItem ("Parallel (" + juce::String (scaleInfo (secondScaleFor (context.paletteScale, secondScaleAuto)).name) + ")", true,
                      choice == secondScaleAuto, [pick] { pick (secondScaleAuto); });
        menu.addSeparator();
        for (int s = 0; s < numScales; ++s)
        {
            if (s == (int) Scale::HarmonicMajor || s == (int) Scale::LocrianNatural6)
                menu.addSeparator();           // the church modes, the rest, the minor scales' modes
            menu.addItem (scaleInfo ((Scale) s).name, true, choice == s, [pick, s] { pick (s); });
        }
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&secondLabel));
    }

    void PalettePanel::setLens (RelationLens l)
    {
        lens = l;
        lensButton.setButtonText (juce::String (lensName (l)) + juce::String::fromUTF8 (" \xe2\x96\xbe"));
        updateRelations();
        repaint();
    }

    void PalettePanel::showLensMenu()
    {
        static constexpr const char* hints[numRelationLenses] = {
            "Function: V, IV, relative, tritone sub",
            "Smooth: fewest notes moving (P, L, R)",
            "Bold: borrowed, mediants, bII, tritone",
        };
        juce::Component::SafePointer<PalettePanel> self (this);
        juce::PopupMenu menu;
        menu.addSectionHeader ("Relations lens");
        for (int i = 0; i < numRelationLenses; ++i)
            menu.addItem (hints[i], true, (int) lens == i, [self, i]
            {
                if (self == nullptr)
                    return;
                self->setLens (lensFromIndex (i));
                if (self->onLens)
                    self->onLens (lensFromIndex (i));
            });
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&lensButton));
    }

    int PalettePanel::matchRank (int v, int d) const noexcept
    {
        return v >= 0 && v < numTierVariants && d >= 0 && d < numPaletteColumns ? ranks[(size_t) v][(size_t) d] : 0;
    }

    //==========================================================================
    // Geometry.

    juce::Rectangle<int> PalettePanel::headerArea() const
    {
        return getLocalBounds().reduced (padding).withTrimmedTop (titleHeight).removeFromTop (headerHeight).withTrimmedLeft (labelWidth).withTrimmedRight (scrollWidth + 4);
    }

    juce::Rectangle<int> PalettePanel::rowsArea() const
    {
        return getLocalBounds().reduced (padding).withTrimmedTop (titleHeight + headerHeight).withTrimmedLeft (labelWidth).withTrimmedRight (scrollWidth + 4);
    }

    juce::Rectangle<int> PalettePanel::labelArea() const
    {
        const auto r = rowsArea();
        return { r.getX() - labelWidth, r.getY(), labelWidth, r.getHeight() };
    }

    juce::Rectangle<int> PalettePanel::bandArea (int band) const
    {
        auto r = rowsArea();
        if (! twoKeys)
            return r;
        const int h = (r.getHeight() - dividerHeight) / 2;
        auto first = r.removeFromTop (h);
        r.removeFromTop (dividerHeight);
        return band == 0 ? first : r.withHeight (h);
    }

    // Rows a band (both bands show the same ones).
    int PalettePanel::visibleRows() const noexcept
    {
        return juce::jlimit (1, numTierVariants, (int) ((float) bandArea (0).getHeight() / (twoKeys ? minBandRowHeight : minRowHeight)));
    }

    float PalettePanel::rowHeight() const { return (float) bandArea (0).getHeight() / (float) visibleRows(); }

    void PalettePanel::scrollRows (int delta)
    {
        const int next = juce::jlimit (0, numTierVariants - visibleRows(), bottomRow + delta);
        if (next != bottomRow)
        {
            bottomRow = next;
            hovered = {};
            repaint();
        }
    }

    void PalettePanel::showRow (int variant)
    {
        if (variant < bottomRow)
            scrollRows (variant - bottomRow);
        else if (variant >= bottomRow + visibleRows())
            scrollRows (variant - (bottomRow + visibleRows() - 1));
    }

    const PaletteCell* PalettePanel::cell (CellRef r) const noexcept
    {
        if (r.variant < 0 || r.variant >= numTierVariants || r.degree < 0 || r.degree >= numPaletteColumns || r.band < 0 || r.band >= numBands())
            return nullptr;
        return &(r.band == 1 ? grid2 : grid).rows[(size_t) r.variant].cells[(size_t) r.degree];
    }

    juce::Rectangle<float> PalettePanel::cellBounds (CellRef r) const
    {
        if (cell (r) == nullptr || r.variant < bottomRow || r.variant >= bottomRow + visibleRows())
            return {};
        const auto area = bandArea (r.band).toFloat();
        const float h = rowHeight(), w = area.getWidth() / (float) numPaletteColumns;
        const int fromTop = bottomRow + visibleRows() - 1 - r.variant;
        const auto slot = juce::Rectangle<float> (area.getX() + w * (float) r.degree, area.getY() + h * (float) fromTop, w, h);
        const float orbH = juce::jmin (h - 8.0f, 52.0f);
        const float orbW = juce::jmin (w - 10.0f, orbH * 2.1f);
        return slot.withSizeKeepingCentre (orbW, orbH);
    }

    PalettePanel::CellRef PalettePanel::cellAt (juce::Point<float> p) const
    {
        const int band = twoKeys && bandArea (1).toFloat().contains (p) ? 1 : 0;
        const auto area = bandArea (band).toFloat();
        if (! area.contains (p))
            return {};
        const float h = rowHeight(), w = area.getWidth() / (float) numPaletteColumns;
        const int fromTop = (int) ((p.y - area.getY()) / h);
        const CellRef r { bottomRow + visibleRows() - 1 - fromTop, juce::jlimit (0, numPaletteColumns - 1, (int) ((p.x - area.getX()) / w)), band };
        const auto* c = cell (r);
        return c != nullptr && c->exists && cellBounds (r).expanded (4.0f).contains (p) ? r : CellRef {};
    }

    juce::String PalettePanel::describe (CellRef r) const
    {
        const auto* c = cell (r);
        if (c == nullptr || ! c->exists)
            return {};
        const auto& sp = r.band == 1 ? spelling2 : spelling;
        juce::String notes, out;
        for (int i = 0; i < c->numNotes; ++i)
            notes << (i ? " " : "") << sp.name (c->notes[(size_t) i] % 12);
        for (int pc = 0; pc < 12; ++pc)
            if ((c->outOfKey >> pc) & 1u)
                out << (out.isEmpty() ? "" : " ") << sp.name (pc);
        const auto about = juce::String::fromUTF8 (c->name.c_str()) + " (" + juce::String::fromUTF8 (c->numeral.c_str()) + "): " + notes + ". "
                         + (c->inKey ? juce::String ("In the home key.") : "Out of the home key: " + out + ".");
        // Relations on (1.10): why it is lit, or isn't, against the focus, first.
        if (relationsShown() && focus.valid())
        {
            const auto why = whyRelated (lens, { focus, focusName, focusNumeral }, { ChordId::of (*c), c->name, c->numeral }, whyContext());
            if (! why.empty())
                return juce::String::fromUTF8 (why.c_str()) + " " + about;
        }
        return about + " Click to hear, drag to the timeline, double-click to add.";
    }

    WhyContext PalettePanel::whyContext() const
    {
        WhyContext w;
        w.homeKey = context.homeKey;
        w.homeScale = context.homeScale;
        w.focusTonic = focusTonic;
        return w;
    }

    void PalettePanel::resized()
    {
        const auto title = getLocalBounds().reduced (padding).removeFromTop (titleHeight);
        relationsButton.setBounds (title.withX (title.getX() + 70).withWidth (78).reduced (0, 1));
        lensButton.setBounds (title.withX (title.getX() + 151).withWidth (82).reduced (0, 1));
        followBox.setBounds (title.withX (title.getX() + 242).withWidth (70));
        next.setBounds (title.withX (title.getX() + 318).withWidth (juce::jmax (0, juce::jmin (380, title.getWidth() - 318 - 210))).reduced (0, 1));
        // 2 Keys: over the row labels, beside the column headers.
        twoKeysButton.setBounds (juce::Rectangle<int> (padding, padding + titleHeight, labelWidth, headerHeight).withSizeKeepingCentre (labelWidth - 4, 22));
        const auto rows = rowsArea();
        secondLabel.setBounds (rows.getX() - labelWidth, bandArea (0).getBottom(), rows.getWidth() + labelWidth, dividerHeight);
        scrollRows (0);   // keep the rows within range at the new height
    }

    //==========================================================================
    void PalettePanel::paint (juce::Graphics& g)
    {
        drawGlassPanel (g, getLocalBounds().toFloat());
        auto inner = getLocalBounds().reduced (padding);
        const auto title = inner.removeFromTop (titleHeight);
        g.setColour (colours::dim);
        g.setFont (headingFont (11.5f, true));
        g.drawText ("PALETTE", title.withTrimmedLeft (4), juce::Justification::centredLeft);
        g.setFont (font (11.0f));
        const bool home = context.paletteKey == context.homeKey && context.paletteScale == context.homeScale;
        // The navigator's own steps (fifthsBetween would call six down "6 up": the tritone is +6).
        const int steps = context.fifths != 0 || context.paletteKey == context.homeKey ? context.fifths
                                                                                        : fifthsBetween (context.homeKey, context.paletteKey);
        g.setColour (home ? colours::dim : night::accent);
        const juce::String away = steps == 0 ? juce::String()
                                             : ", " + juce::String (std::abs (steps)) + (std::abs (steps) == 1 ? " fifth " : " fifths ") + (steps > 0 ? "up" : "down");
        g.drawText (juce::String (spelling.name (context.paletteKey)) + " " + scaleInfo (context.paletteScale).name
                        + (home ? juce::String (", the home key") : ", borrowed" + away),
                    title.withTrimmedRight (4), juce::Justification::centredRight);

        // Column headers: the numeral relative to home, the root under it.
        const auto header = headerArea().toFloat();
        const float colW = header.getWidth() / (float) numPaletteColumns;
        for (int d = 0; d < numPaletteColumns; ++d)
        {
            const auto& col = grid.columns[(size_t) d];
            auto r = juce::Rectangle<float> (header.getX() + colW * (float) d, header.getY(), colW, header.getHeight());
            g.setColour (colours::text);
            g.setFont (headingFont (15.0f, true));
            g.drawText (juce::String::fromUTF8 (col.numeral.c_str()), r.removeFromTop (17.0f), juce::Justification::centred);
            g.setColour (colours::dim);
            g.setFont (font (10.5f));
            g.drawText (juce::String::fromUTF8 (col.rootName.c_str()), r, juce::Justification::centredTop);
        }

        // Rows, top to bottom, with their labels and a line between tiers; with two keys, each
        // band (1.6) the same rows of its grid.
        const auto rows = rowsArea().toFloat();
        const auto labels = labelArea().toFloat();
        const float h = rowHeight();
        const int shown = visibleRows();
        juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (getLocalBounds().reduced (padding).withTrimmedTop (titleHeight + headerHeight));
        for (int band = 0; band < numBands(); ++band)
        for (int k = 0; k < shown; ++k)
        {
            const int v = bottomRow + shown - 1 - k;
            if (v < 0 || v >= numTierVariants)
                continue;
            const auto& row = (band == 1 ? grid2 : grid).rows[(size_t) v];
            const float y = (float) bandArea (band).getY() + h * (float) k;
            const auto labelBox = juce::Rectangle<float> (labels.getX(), y, labels.getWidth() - 6.0f, h);
            g.setColour (colours::dim);
            g.setFont (headingFont (12.0f, true));
            g.drawText (row.label, labelBox.withTrimmedBottom (h * 0.3f), juce::Justification::centredRight);
            const bool tierStart = v == 0 || tierVariants[v - 1].tier != row.tier;
            if (tierStart)
            {
                g.setColour (colours::faint);
                g.setFont (font (9.0f));
                static constexpr const char* shortNames[numTiers] = { "OTHER", "TRIADS", "6TH, 7TH", "COLOUR", "EXTENDED", "ALTERED" };
                g.drawText (shortNames[(int) row.tier], labelBox.withTrimmedTop (h * 0.55f), juce::Justification::centredRight, true);
                if (k < shown - 1)
                {
                    g.setColour (colours::outline.withAlpha (0.7f));
                    g.fillRect (labels.getX() + 4.0f, y + h - 0.5f, rows.getRight() - labels.getX() - 4.0f, 1.0f);
                }
            }

            for (int d = 0; d < numPaletteColumns; ++d)
            {
                const CellRef ref { v, d, band };
                const auto& c = row.cells[(size_t) d];
                auto orb = cellBounds (ref);
                if (! c.exists)
                {
                    g.setColour (colours::outline);
                    g.fillEllipse (orb.getCentreX() - 1.5f, orb.getCentreY() - 1.5f, 3.0f, 3.0f);
                    continue;
                }
                const bool hover = ref == hovered, down = ref == pressed && previewing;
                const bool lit = soundingPcs != 0 && c.pitchClasses == soundingPcs && c.root == soundingRoot;
                if (lit)
                    orb = orb.withSizeKeepingCentre (orb.getWidth() * 1.12f, orb.getHeight() * 1.12f);
                else if (hover && ! down)
                    orb = orb.withSizeKeepingCentre (orb.getWidth() * 1.06f, orb.getHeight() * 1.06f);
                const float glow = lit ? night::glowIdle + (night::glowPlay - night::glowIdle) * pulse
                                       : (hover || down ? night::glowHover : night::glowIdle * 0.6f);
                const int rank = matchActive && band == 0 ? matchRank (v, d) : 0;   // Match ranks the first band
                const auto& relation = relationOf (v, d, band);
                const bool showRel = ! matchActive && relationsShown() && focus.valid();
                const bool isFocus = showRel && ChordId::of (c) == focus;
                const bool faded = (matchActive && rank == 0) || (showRel && ! isFocus && ! relation.related());
                if (faded)
                    g.beginTransparencyLayer (0.3f);
                if (lit)
                {
                    // The chord playing (1.2.1): an amber halo behind it, steady between beats (a
                    // keyboard's chord has no beat), brighter on each beat.
                    juce::Path halo;
                    halo.addRoundedRectangle (orb.expanded (3.0f), orb.getHeight() * 0.5f + 3.0f);
                    juce::DropShadow (night::accent.withAlpha (0.55f + 0.35f * pulse), 18, {}).drawForPath (g, halo);
                }
                drawChordOrb (g, orb, c.family, c.inKey, glow, orb.getHeight() * 0.5f);
                if (lit || down)
                {
                    g.setColour (juce::Colours::white.withAlpha (down ? 0.18f : 0.08f + 0.14f * pulse));
                    g.fillRoundedRectangle (orb, orb.getHeight() * 0.5f);
                }

                const bool darkInk = c.inKey && c.family == ChordFamily::Major;
                const auto ink = darkInk ? night::bgTop : night::text;
                auto text = orb.reduced (6.0f, 3.0f);
                g.setColour (ink);
                if (orb.getHeight() < compactOrb)
                {
                    // Two keys at a small size: the name alone (the numeral is in the Info View).
                    g.setFont (headingFont (12.0f, true));
                    g.drawFittedText (juce::String::fromUTF8 (c.name.c_str()), orb.reduced (6.0f, 0.0f).toNearestInt(), juce::Justification::centred, 1, 0.6f);
                }
                else
                {
                g.setFont (headingFont (juce::jlimit (12.0f, 17.0f, orb.getHeight() * 0.36f), true));
                g.drawFittedText (juce::String::fromUTF8 (c.name.c_str()), text.removeFromTop (text.getHeight() * 0.58f).toNearestInt(),
                                  juce::Justification::centredBottom, 1, 0.6f);
                g.setColour (darkInk ? night::bgTop.withAlpha (0.65f) : (c.inKey ? night::text.withAlpha (0.75f) : night::textDim));
                g.setFont (font (juce::jlimit (9.5f, 11.5f, orb.getHeight() * 0.24f)));
                g.drawFittedText (juce::String::fromUTF8 (c.numeral.c_str()), text.toNearestInt(), juce::Justification::centredTop, 1, 0.6f);
                }
                if (faded)
                    g.endTransparencyLayer();
                if (lit)
                {
                    // …and a solid amber ring round it.
                    g.setColour (night::accent.withAlpha (0.9f + 0.1f * pulse));
                    g.drawRoundedRectangle (orb.expanded (2.0f), orb.getHeight() * 0.5f + 2.0f, 2.5f);
                }
                if (isFocus)
                {
                    const float out = lit ? 5.5f : 2.5f;     // outside the amber ring when it's playing too
                    g.setColour (juce::Colours::white.withAlpha (0.9f));
                    g.drawRoundedRectangle (orb.expanded (out), orb.getHeight() * 0.5f + out, 1.5f);
                }
                if (showRel && ! isFocus && ! faded)
                {
                    // The function (an amber tag at the top right), the notes in common (dots at
                    // the bottom left) and the voice-leading distance (a number at the bottom right).
                    if (! relation.label.empty())
                    {
                        const auto tagText = juce::String::fromUTF8 (relation.label.c_str());
                        const float w = (float) juce::GlyphArrangement::getStringWidthInt (font (9.5f, true), tagText) + 8.0f;
                        const auto tag = juce::Rectangle<float> (w, 13.0f).withPosition (orb.getRight() - w + 4.0f, orb.getY() - 5.0f);
                        g.setColour (night::accent);
                        g.fillRoundedRectangle (tag, 6.5f);
                        g.setColour (night::bgTop);
                        g.setFont (font (9.5f, true));
                        g.drawText (tagText, tag, juce::Justification::centred);
                    }
                    g.setColour (night::accent.withAlpha (0.95f));
                    for (int k = 0; k < juce::jmin (relation.common, 4); ++k)
                        g.fillEllipse (orb.getX() + 7.0f + 5.0f * (float) k, orb.getBottom() - 4.5f, 3.0f, 3.0f);
                    if (relation.distance > 0)
                    {
                        g.setColour (colours::dim);
                        g.setFont (font (9.0f, true));
                        g.drawText (juce::String (relation.distance), juce::Rectangle<float> (16.0f, 10.0f).withPosition (orb.getRight() - 15.0f, orb.getBottom() - 9.0f),
                                    juce::Justification::centredRight);
                    }
                }
                if (rank > 0)
                {
                    // The match's rank: an amber badge on the orb's top-left (PLAN.md §5.1).
                    const auto badge = juce::Rectangle<float> (16.0f, 16.0f).withCentre (orb.getTopLeft().translated (6.0f, 3.0f));
                    g.setColour (night::accent);
                    g.fillEllipse (badge);
                    g.setColour (night::bgTop);
                    g.setFont (font (10.0f, true));
                    g.drawText (juce::String (rank), badge, juce::Justification::centred);
                }
            }
        }

        // The scroll position: a thin track on the right.
        const auto track = juce::Rectangle<float> ((float) getLocalBounds().reduced (padding).getRight() - (float) scrollWidth, rows.getY() + 2.0f,
                                                   (float) scrollWidth * 0.5f, rows.getHeight() - 4.0f);
        g.setColour (colours::outline.withAlpha (0.6f));
        g.fillRoundedRectangle (track, 1.5f);
        const float frac = (float) shown / (float) numTierVariants;
        const float top = 1.0f - (float) (bottomRow + shown) / (float) numTierVariants;
        g.setColour (colours::dim);
        g.fillRoundedRectangle (track.withY (track.getY() + track.getHeight() * top).withHeight (track.getHeight() * frac), 1.5f);
    }

    //==========================================================================
    // The mouse.

    void PalettePanel::endPreview()
    {
        if (previewing)
            processor.endPreview();
        previewing = false;
    }

    void PalettePanel::mouseDown (const juce::MouseEvent& e)
    {
        const auto ref = cellAt (e.position);
        pressed = ref;
        pressedAt = e.position;
        dragging = false;
        if (! ref.valid())
            return;
        if (e.mods.isPopupMenu())
        {
            showMenu (ref);
            return;
        }
        processor.previewChord (progressionChordFromCell (*cell (ref)));
        previewing = true;
        if (onFocus)
            onFocus (*cell (ref));
        repaint();
    }

    void PalettePanel::mouseDrag (const juce::MouseEvent& e)
    {
        if (! pressed.valid() || dragging || e.position.getDistanceFrom (pressedAt) < 5.0f)
            return;
        if (auto* container = juce::DragAndDropContainer::findParentDragContainerFor (this))
        {
            dragging = true;
            endPreview();
            const auto orb = cellBounds (pressed);
            const auto image = createComponentSnapshot (orb.toNearestInt().expanded (2), true, 1.0f);
            container->startDragging (TimelinePanel::chordDragDescription (progressionChordFromCell (*cell (pressed))), this,
                                      juce::ScaledImage (image), true);
            repaint();
        }
    }

    void PalettePanel::mouseUp (const juce::MouseEvent&)
    {
        endPreview();
        pressed = {};
        dragging = false;
        repaint();
    }

    void PalettePanel::mouseDoubleClick (const juce::MouseEvent& e)
    {
        const auto ref = cellAt (e.position);
        if (ref.valid() && onAdd)
            onAdd (progressionChordFromCell (*cell (ref)));
    }

    void PalettePanel::mouseMove (const juce::MouseEvent& e)
    {
        const auto ref = cellAt (e.position);
        if (ref == hovered)
            return;
        hovered = ref;
        setTooltip (describe (ref));
        repaint();
    }

    void PalettePanel::mouseExit (const juce::MouseEvent&)
    {
        hovered = {};
        setTooltip ({});
        repaint();
    }

    void PalettePanel::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
    {
        wheelAccumulator += w.deltaY * (w.isReversed ? -1.0f : 1.0f);
        const int steps = (int) (wheelAccumulator / 0.12f);
        if (steps != 0)
        {
            wheelAccumulator -= (float) steps * 0.12f;
            scrollRows (steps);   // up the wheel: up the tiers
        }
    }

    void PalettePanel::showMenu (CellRef ref)
    {
        const auto chord = progressionChordFromCell (*cell (ref));
        juce::Component::SafePointer<PalettePanel> self (this);
        juce::PopupMenu menu;
        menu.addSectionHeader (juce::String::fromUTF8 (cell (ref)->name.c_str()));
        menu.addItem ("Add at the insertion marker", [self, chord] { if (self != nullptr && self->onAdd) self->onAdd (chord); });
        menu.addItem ("Add as a new section", [self, chord] { if (self != nullptr && self->onAddAsSection) self->onAddAsSection (chord); });
        menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition());
    }
}
