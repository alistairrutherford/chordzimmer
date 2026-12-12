#include "TimelinePanel.h"

namespace chordzimmer::ui
{
    namespace
    {
        const char* const sectionColourNames[numSectionColours] = { "Blue", "Teal", "Violet", "Rose", "Amber", "Green", "Cyan", "Indigo" };

        juce::String lengthText (int ticks, int beatsPerBar)
        {
            const int bar = ticksPerBeat * juce::jmax (1, beatsPerBar);
            if (ticks % bar == 0)
                return juce::String (ticks / bar) + (ticks == bar ? " bar" : " bars");
            const juce::String beats = juce::String (ticks / (double) ticksPerBeat, 3).trimCharactersAtEnd ("0").trimCharactersAtEnd (".");
            return beats + (ticks == ticksPerBeat ? " beat" : " beats");
        }
    }

    //==========================================================================
    SelectionDragHandle::SelectionDragHandle (ChordZimmerProcessor& p) : processor (p)
    {
        setComponentID ("ui.dragSelection");
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    }

    void SelectionDragHandle::update (const ChordProgression& prog, const Selection& sel, int key, Scale scale, int beatsPerBar)
    {
        const auto clip = exportProgression (prog, sel);
        selection = prog.normalised (sel);
        juce::String text, tip;
        if (clip.empty())
        {
            text = "Drag MIDI";
            tip = "Drag MIDI: put chords on the timeline first";
        }
        else
        {
            const auto what = juce::String::fromUTF8 (exportName (clip, key, scale).c_str()).upToLastOccurrenceOf ("_", false, false);
            text = "Drag MIDI: " + (selection.empty() ? juce::String ("all") : what) + ", " + lengthText (clip.totalTicks(), beatsPerBar);
            tip = "Drag into a track: " + (selection.empty() ? juce::String ("the whole progression") : "the selection (" + what + ")") + ", "
                + lengthText (clip.totalTicks(), beatsPerBar) + ", as a MIDI clip with the section names as markers. Alt: no strum.";
        }
        enabled = ! clip.empty();
        if (text != label)
        {
            label = text;
            repaint();
        }
        setTooltip (tip);
    }

    juce::File SelectionDragHandle::writeFile (bool chordsOnly, juce::String& error)
    {
        return processor.writeSelectionExport (selection, chordsOnly, error);
    }

    static void paintDragPill (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& label, bool enabled, bool dragging)
    {
        const float radius = r.getHeight() * 0.5f;
        if (enabled)
        {
            juce::Path p;
            p.addRoundedRectangle (r, radius);
            drawGlow (g, p, night::accent, dragging ? night::glowHover : 0.15f, 6);
        }
        g.setColour (enabled ? night::accent.withAlpha (0.14f) : colours::panel);
        g.fillRoundedRectangle (r, radius);
        g.setColour (enabled ? colours::chord : colours::outline);
        g.drawRoundedRectangle (r, radius, dragging ? 2.0f : 1.0f);
        auto grip = r.removeFromLeft (16.0f).reduced (5.0f, 5.0f).withTrimmedLeft (2.0f);
        g.setColour (enabled ? colours::chord : colours::faint);
        for (int row = 0; row < 3; ++row)
            for (int col = 0; col < 2; ++col)
                g.fillEllipse (grip.getX() + (float) col * 3.5f, grip.getY() + (float) row * grip.getHeight() / 2.6f, 2.0f, 2.0f);
        g.setFont (font (11.0f, true));
        g.setColour (enabled ? colours::text : colours::faint);
        g.drawFittedText (label, r.toNearestInt().withTrimmedRight (8), juce::Justification::centredLeft, 1, 0.7f);
    }

    void SelectionDragHandle::paint (juce::Graphics& g)
    {
        paintDragPill (g, getLocalBounds().toFloat().reduced (0.5f), label, enabled, dragging);
    }

    void SelectionDragHandle::mouseDown (const juce::MouseEvent&) { dragging = false; }

    void SelectionDragHandle::mouseDrag (const juce::MouseEvent& e)
    {
        if (dragging || ! enabled || e.getDistanceFromDragStart() < 4)
            return;
        juce::String error;
        const auto file = writeFile (e.mods.isAltDown(), error);
        if (! file.existsAsFile())
        {
            setTooltip (error);
            return;
        }
        dragging = true;
        repaint();
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this,
                                                                    [safe = juce::Component::SafePointer<SelectionDragHandle> (this)]
        {
            if (safe != nullptr)
            {
                safe->dragging = false;
                safe->repaint();
            }
        });
    }

    void SelectionDragHandle::mouseUp (const juce::MouseEvent&)
    {
        dragging = false;
        repaint();
    }

    //==========================================================================
    MelodyDragHandle::MelodyDragHandle (ChordZimmerProcessor& p) : processor (p)
    {
        setComponentID ("ui.dragMelody");
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    }

    void MelodyDragHandle::update (const ChordProgression& prog, int beatsPerBar)
    {
        const int n = (int) prog.melody.size();
        juce::String text = "Drag melody", tip;
        if (n == 0)
            tip = "Drag melody: put notes in the melody lane first";
        else
        {
            int last = 0;
            for (const auto& m : prog.melody)
                last = juce::jmax (last, (int) m.end());
            text << ": " << n << (n == 1 ? " note" : " notes");
            tip << "Drag into a track: the melody (" << n << (n == 1 ? " note, " : " notes, ") << lengthText (last, beatsPerBar)
                << ") as a MIDI clip of its own, from the timeline's start.";
        }
        enabled = n > 0;
        if (text != label)
        {
            label = text;
            repaint();
        }
        setTooltip (tip);
    }

    void MelodyDragHandle::paint (juce::Graphics& g)
    {
        paintDragPill (g, getLocalBounds().toFloat().reduced (0.5f), label, enabled, dragging);
    }

    void MelodyDragHandle::mouseDown (const juce::MouseEvent&) { dragging = false; }

    void MelodyDragHandle::mouseDrag (const juce::MouseEvent& e)
    {
        if (dragging || ! enabled || e.getDistanceFromDragStart() < 4)
            return;
        juce::String error;
        const auto file = processor.writeMelodyExport (error);
        if (! file.existsAsFile())
        {
            setTooltip (error);
            return;
        }
        dragging = true;
        repaint();
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this,
                                                                    [safe = juce::Component::SafePointer<MelodyDragHandle> (this)]
        {
            if (safe != nullptr)
            {
                safe->dragging = false;
                safe->repaint();
            }
        });
    }

    void MelodyDragHandle::mouseUp (const juce::MouseEvent&)
    {
        dragging = false;
        repaint();
    }

    //==========================================================================
    TimelinePanel::TimelinePanel (ChordZimmerProcessor& p, Bindings& b) : dragHandle (p), melodyHandle (p), processor (p), bindings (b)
    {
        addAndMakeVisible (dragHandle);
        addChildComponent (melodyHandle);
        melodyButton.setComponentID ("ui.melody");
        melodyButton.setClickingTogglesState (true);
        melodyButton.onClick = [this]
        {
            setMelodyShown (melodyButton.getToggleState());
            if (onMelodyShown)
                onMelodyShown (melodyOn);
        };
        addAndMakeVisible (melodyButton);
        importButton.setComponentID ("ui.importMidi");
        importButton.onClick = [this] { chooseAndImport(); };
        addAndMakeVisible (importButton);
        chooseFile = [this] (std::function<void (const juce::File&)> then)
        {
            chooser = std::make_unique<juce::FileChooser> ("Import a MIDI file", juce::File(), "*.mid;*.midi;*.smf");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [then] (const juce::FileChooser& fc)
                                  {
                                      if (fc.getResult().existsAsFile())
                                          then (fc.getResult());
                                  });
        };
        setComponentID ("display.timeline");
        setWantsKeyboardFocus (true);
        scrollBar.setAutoHide (true);
        scrollBar.addListener (this);
        addAndMakeVisible (scrollBar);
        nameEditor.setFont (headingFont (12.5f, true));
        nameEditor.setJustification (juce::Justification::centredLeft);
        nameEditor.setColour (juce::TextEditor::backgroundColourId, night::bgTop);
        nameEditor.setColour (juce::TextEditor::outlineColourId, night::accent);
        nameEditor.setColour (juce::TextEditor::focusedOutlineColourId, night::accent);
        nameEditor.setColour (juce::TextEditor::textColourId, colours::text);
        nameEditor.setInputRestrictions (maxSectionNameBytes);
        nameEditor.onReturnKey = [this] { finishRenaming (true); };
        nameEditor.onEscapeKey = [this] { finishRenaming (false); };
        nameEditor.onFocusLost = [this] { finishRenaming (true); };
        addChildComponent (nameEditor);
        pullProgression();
    }

    TimelinePanel::~TimelinePanel()
    {
        endPreview();
        scrollBar.removeListener (this);
    }

    //==========================================================================
    // Drags from the palette carry their chord as text.

    juce::String TimelinePanel::chordDragDescription (const ProgressionChord& c)
    {
        ChordProgression one;
        one.sections.push_back ({ "Chord", 0, { c } });
        return "czchord:" + juce::String (progressionToText (one));
    }

    bool TimelinePanel::chordFromDragDescription (const juce::var& description, ProgressionChord& out)
    {
        const auto text = description.toString();
        if (! text.startsWith ("czchord:"))
            return false;
        ChordProgression one;
        if (! progressionFromText (text.substring (8).toStdString(), one) || one.numChords() != 1)
            return false;
        out = one.sections[0].chords[0];
        return true;
    }

    //==========================================================================
    void TimelinePanel::refresh (const UiModel& m)
    {
        bool dirty = false;
        if (processor.progressionVersion() != modelVersion && drag == Drag::None)
            pullProgression();
        if (m.settings.key != homeKey || m.settings.scale != homeScale || m.beatsPerBar != beatsPerBar)
        {
            homeKey = m.settings.key;
            homeScale = m.settings.scale;
            beatsPerBar = juce::jlimit (1, 16, m.beatsPerBar);
            updateGhost();
            dirty = true;
        }
        const bool loop = bindings.value (params::loop) > 0.5f;
        if (loop != loopOn)
        {
            loopOn = loop;
            dirty = true;
        }
        if (m.playhead != playhead || m.playingChord != playingChord)
        {
            playhead = m.playhead;
            playingChord = m.playingChord;
            followPlayhead();
            dirty = true;
        }
        dragHandle.update (model, selected, homeKey, homeScale, beatsPerBar);
        melodyHandle.update (model, beatsPerBar);
        if (dirty)
            repaint();
    }

    void TimelinePanel::pullProgression()
    {
        modelVersion = processor.progressionVersion();
        model = processor.getProgression();
        selected = model.normalised (selected);
        insertAt = clampInsertPoint (model, insertAt);
        if (renaming >= model.numSections())
            finishRenaming (false);
        if (noteSelected >= (int) model.melody.size())
            noteSelected = -1;
        fitLane();
        updateGhost();
        updateScrollBar();
        repaint();
    }

    void TimelinePanel::pushLoopSelection() { processor.setLoopSelection (selected); }

    void TimelinePanel::setSelection (const Selection& sel)
    {
        selected = model.normalised (sel);
        insertAt = markerAfter (model, selected);
        updateGhost();
        pushLoopSelection();
        repaint();
    }

    void TimelinePanel::setMarker (InsertPoint at)
    {
        insertAt = clampInsertPoint (model, at);
        updateGhost();
        repaint();
    }

    // A chord put in selects itself, also when it made a new section, so the marker goes after
    // it and the next one joins it there.
    static bool insertSelectingChord (ChordProgression& q, InsertPoint at, const ProgressionChord& c, Selection& sel)
    {
        if (! q.insertChord (at, c, &sel))
            return false;
        if (! sel.sections.empty())
            sel = Selection::chord (sel.sections.front(), 0);
        return true;
    }

    //==========================================================================
    // The next slot.

    // The next slot continues the progression: after the last section's last chord, where it
    // pushes nothing aside (a slot that followed the marker would move every chord after it at
    // each click).
    InsertPoint TimelinePanel::nextPoint() const
    {
        const int n = model.numSections();
        return n == 0 ? InsertPoint::newSection (0) : InsertPoint::inSection (n - 1, (int) model.sections[(size_t) n - 1].chords.size());
    }

    void TimelinePanel::updateGhost()
    {
        const auto slot = nextSlotAt (model, nextPoint());
        const bool wasOn = ! ghostChords.empty();
        if (slot != ghostContext || homeKey != ghostKey || homeScale != ghostScale)
        {
            ghostContext = slot;
            ghostKey = homeKey;
            ghostScale = homeScale;
            ghostChords = model.empty() ? std::vector<PaletteCell> {} : slotSuggestions (slot, homeKey, homeScale, beatsPerBar);
            ghostIndex = 0;
            wheelAccum = 0.0f;
        }
        else if (model.empty() && wasOn)
        {
            ghostChords.clear();
        }
        if (wasOn != ! ghostChords.empty())
            updateScrollBar();
    }

    TimelineGhost TimelinePanel::ghostSlot() const
    {
        if (ghostChords.empty() || model.empty())
            return {};
        const int n = shown().numSections();
        return { true, n == 0 ? InsertPoint::newSection (0) : InsertPoint::inSection (n - 1, (int) shown().sections[(size_t) n - 1].chords.size()),
                 juce::jlimit (56.0, 120.0, defaultChordTicks * ppb / ticksPerBeat) };
    }

    juce::Rectangle<float> TimelinePanel::nextBounds() const
    {
        const auto l = layout();
        if (! l.hasGhost)
            return {};
        const auto area = chordArea().toFloat();
        return { (float) l.ghost.x0, area.getY(), (float) l.ghost.width(), area.getHeight() };
    }

    void TimelinePanel::cycleNext (int direction)
    {
        const int n = (int) ghostChords.size();
        if (n == 0)
            return;
        ghostIndex = ((ghostIndex + (direction < 0 ? -1 : 1)) % n + n) % n;
        updateTooltip (hovered);
        repaint();
    }

    bool TimelinePanel::addNext (int index)
    {
        const int i = index < 0 ? ghostIndex : index;
        if (i < 0 || i >= (int) ghostChords.size())
            return false;
        const InsertPoint at = nextPoint();
        const ProgressionChord c = progressionChordFromCell (ghostChords[(size_t) i]);
        return edit ("Add chord", [&] (ChordProgression& q, Selection& sel) { return insertSelectingChord (q, at, c, sel); });
    }

    void TimelinePanel::showNextMenu()
    {
        juce::PopupMenu menu;
        menu.addSectionHeader ("Add next");
        for (int i = 0; i < (int) ghostChords.size(); ++i)
        {
            const auto label = labelFor (progressionChordFromCell (ghostChords[(size_t) i]));
            menu.addItem (juce::String::fromUTF8 (label.name.c_str()) + "  (" + juce::String::fromUTF8 (label.numeral.c_str()) + ")", true, i == ghostIndex,
                          [self = juce::Component::SafePointer<TimelinePanel> (this), i] { if (self != nullptr) self->addNext (i); });
        }
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
    }

    bool TimelinePanel::edit (const juce::String& label, const std::function<bool (ChordProgression&, Selection&)>& change)
    {
        Selection next = selected;
        const bool did = processor.editProgression (label.toStdString(), [&] (ChordProgression& q) { return change (q, next); });
        if (! did)
            return false;
        pullProgression();
        setSelection (next);
        return true;
    }

    //==========================================================================
    // Actions.

    bool TimelinePanel::addChord (const ProgressionChord& c)
    {
        const InsertPoint at = insertAt;
        return edit ("Add chord", [&] (ChordProgression& q, Selection& sel) { return insertSelectingChord (q, at, c, sel); });
    }

    bool TimelinePanel::addChordAsSection (const ProgressionChord& c)
    {
        return edit ("Add section", [&] (ChordProgression& q, Selection& sel) { return insertSelectingChord (q, InsertPoint::newSection (q.numSections()), c, sel); });
    }

    bool TimelinePanel::dropChordAt (const ProgressionChord& c, float x)
    {
        const InsertPoint at = dropPoint (layout(), x);
        return edit ("Add chord", [&] (ChordProgression& q, Selection& sel) { return insertSelectingChord (q, at, c, sel); });
    }

    bool TimelinePanel::deleteSelection()
    {
        if (melodyOn && noteSelected >= 0)
            return deleteNote (noteSelected);
        const Selection sel = selected;
        const InsertPoint before = markerAfter (model, sel);
        const bool did = edit ("Delete", [&] (ChordProgression& q, Selection& out)
        {
            out = {};
            return q.remove (sel);
        });
        if (did)
            setMarker (before);
        return did;
    }

    ChordRef TimelinePanel::selectedChord() const noexcept
    {
        return selected.chords.empty() ? ChordRef {} : selected.chords.front();
    }

    bool TimelinePanel::replaceSelectedChord (const ProgressionChord& c)
    {
        const ChordRef r = selectedChord();
        if (! model.valid (r) || c.chord.empty())
            return false;
        return edit ("Set chord", [&] (ChordProgression& q, Selection&)
        {
            const bool notes = q.replaceChord (r, c.chord);
            const bool b = q.setBass (r, c.bass);
            return notes || b;
        });
    }

    bool TimelinePanel::copySelection()
    {
        if (selected.empty())
            return false;
        clipboard = model.copy (selected);
        return ! clipboard.empty();
    }

    bool TimelinePanel::cutSelection() { return copySelection() && deleteSelection(); }

    bool TimelinePanel::paste()
    {
        if (clipboard.empty())
            return false;
        const InsertPoint at = insertAt;
        const ProgressionClip clip = clipboard;
        return edit ("Paste", [&] (ChordProgression& q, Selection& sel) { return q.insert (at, clip, &sel); });
    }

    bool TimelinePanel::duplicateSelection()
    {
        const Selection sel = selected;
        return edit ("Duplicate", [&] (ChordProgression& q, Selection& out) { return q.duplicateInPlace (sel, &out); });
    }

    void TimelinePanel::step (int direction)
    {
        setSelection (stepSelection (model, selected, direction));
        // Keep it in view.
        const auto l = layout();
        const auto r = model.range (selected);
        if (! selected.empty())
        {
            const double x0 = l.xOfTick (r.start), x1 = l.xOfTick (r.end, true);
            const auto view = chordArea();
            if (x0 < view.getX())
                scrollTo (scroll - (view.getX() - x0) - 20.0);
            else if (x1 > view.getRight())
                scrollTo (scroll + (x1 - view.getRight()) + 20.0);
        }
    }

    void TimelinePanel::setPixelsPerBeat (double p)
    {
        ppb = juce::jlimit (TimelineGeometry::minPixelsPerBeat, TimelineGeometry::maxPixelsPerBeat, p);
        updateScrollBar();
        repaint();
    }

    void TimelinePanel::zoom (double factor)
    {
        const double anchor = chordArea().getCentreX();
        const auto z = zoomAround (geometry(), factor, anchor);
        ppb = z.pixelsPerBeat;
        scroll = 0.0;
        scrollTo (geometry().origin - z.origin);
        if (onZoom)
            onZoom (ppb);
    }

    bool TimelinePanel::renameSection (int s, const juce::String& name)
    {
        return edit ("Rename section", [&] (ChordProgression& q, Selection&) { return q.renameSection (s, name.toStdString()); });
    }

    bool TimelinePanel::setSectionColour (int s, int colour)
    {
        return edit ("Section colour", [&] (ChordProgression& q, Selection&) { return q.setSectionColour (s, colour); });
    }

    bool TimelinePanel::setInversion (ChordRef r, int v)
    {
        return edit ("Inversion", [&] (ChordProgression& q, Selection&) { return q.setInversion (r, v); });
    }

    bool TimelinePanel::setOctave (ChordRef r, int v)
    {
        return edit ("Octave", [&] (ChordProgression& q, Selection&) { return q.setOctave (r, v); });
    }

    bool TimelinePanel::replaceChordWith (ChordRef r, const WorkspaceChord& c)
    {
        return edit ("Replace chord", [&] (ChordProgression& q, Selection&) { return q.replaceChord (r, c); });
    }

    bool TimelinePanel::setBass (ChordRef r, int pc)
    {
        return edit ("Bass note", [&] (ChordProgression& q, Selection&) { return q.setBass (r, pc); });
    }

    void TimelinePanel::startRenaming (int s)
    {
        if (! model.validSection (s))
            return;
        renaming = s;
        nameEditor.setBounds (tabBounds (s).toNearestInt().withWidth (juce::jmax (120, (int) tabBounds (s).getWidth())).expanded (0, 1));
        nameEditor.setText (juce::String::fromUTF8 (model.sections[(size_t) s].name.c_str()), juce::dontSendNotification);
        nameEditor.setVisible (true);
        nameEditor.grabKeyboardFocus();
        nameEditor.selectAll();
    }

    void TimelinePanel::finishRenaming (bool keep)
    {
        if (renaming < 0)
            return;
        const int s = renaming;
        renaming = -1;
        const auto text = nameEditor.getText();
        nameEditor.setVisible (false);
        if (keep)
            renameSection (s, text);
        grabKeyboardFocus();
    }

    void TimelinePanel::endPreview()
    {
        if (previewing)
            processor.endPreview();
        previewing = false;
    }

    //==========================================================================
    // Geometry.

    juce::Rectangle<int> TimelinePanel::rulerArea() const
    {
        return getLocalBounds().reduced (padding).withTrimmedTop (titleHeight).removeFromTop (rulerHeight);
    }

    juce::Rectangle<int> TimelinePanel::tabArea() const
    {
        return getLocalBounds().reduced (padding).withTrimmedTop (titleHeight + rulerHeight).removeFromTop (tabHeight);
    }

    juce::Rectangle<int> TimelinePanel::chordArea() const
    {
        return getLocalBounds().reduced (padding).withTrimmedTop (titleHeight + rulerHeight + tabHeight)
                   .withTrimmedBottom (scrollHeight + 2 + (melodyOn ? laneHeight + laneGap : 0));
    }

    TimelineGeometry TimelinePanel::geometry() const
    {
        TimelineGeometry g;
        g.pixelsPerBeat = ppb;
        g.origin = chordArea().getX() + 8.0 - scroll;
        return g;
    }

    TimelineLayout TimelinePanel::layout() const { return TimelineLayout::make (shown(), geometry(), ghostSlot()); }

    juce::Rectangle<float> TimelinePanel::chordBounds (ChordRef r) const
    {
        const auto l = layout();
        const auto* span = l.chordSpan (r);
        if (span == nullptr)
            return {};
        const auto area = chordArea().toFloat();
        return { (float) span->x0, area.getY(), (float) span->width(), area.getHeight() };
    }

    juce::Rectangle<float> TimelinePanel::tabBounds (int s) const
    {
        const auto l = layout();
        if (s < 0 || s >= l.numSections())
            return {};
        const auto area = tabArea().toFloat();
        return { (float) l.sections[(size_t) s].x0, area.getY(), (float) l.sections[(size_t) s].width(), area.getHeight() };
    }

    TimelineHit TimelinePanel::hitAt (juce::Point<float> p) const
    {
        const auto view = getLocalBounds().reduced (padding).toFloat();
        if (! view.contains (p))
            return {};
        if (tabArea().toFloat().contains (p))
            return chordzimmer::hitTest (layout(), p.x, TimelineRow::Sections);
        if (chordArea().toFloat().contains (p))
            return chordzimmer::hitTest (layout(), p.x, TimelineRow::Chords);
        return {};
    }

    TimelineChordLabel TimelinePanel::labelFor (const ProgressionChord& c) const { return timelineChordLabel (c, homeKey, homeScale); }

    //==========================================================================
    // Scrolling.

    void TimelinePanel::updateScrollBar()
    {
        const double content = layout().width() + 16.0 + 60.0;    // room after the end to drop a new section
        const double visible = chordArea().getWidth();
        scroll = juce::jlimit (0.0, juce::jmax (0.0, content - visible), scroll);
        scrollBar.setRangeLimits (0.0, juce::jmax (content, visible), juce::dontSendNotification);
        scrollBar.setCurrentRange (scroll, visible, juce::dontSendNotification);
    }

    void TimelinePanel::scrollTo (double x)
    {
        scroll = x;
        updateScrollBar();
        repaint();
    }

    void TimelinePanel::scrollBarMoved (juce::ScrollBar*, double start)
    {
        scroll = start;
        repaint();
    }

    void TimelinePanel::followPlayhead()
    {
        if (playhead < 0.0 || model.empty() || drag != Drag::None)
            return;
        const double x = layout().xOfBeat (std::fmod (playhead, juce::jmax (1.0e-9, model.totalBeats())));
        const auto view = chordArea();
        if (x < view.getX() || x > view.getRight() - 4)
            scrollTo (scroll + (x - view.getX()) - view.getWidth() * 0.15);
    }

    void TimelinePanel::resized()
    {
        const auto r = getLocalBounds().reduced (padding);
        scrollBar.setBounds (r.withTop (r.getBottom() - scrollHeight));
        auto titleRow = r.withHeight (titleHeight);
        dragHandle.setBounds (titleRow.removeFromRight (dragHandleWidth).reduced (0, 1).translated (0, -2));
        titleRow.removeFromRight (6);
        importButton.setBounds (titleRow.removeFromRight (importButtonWidth).reduced (0, 1).translated (0, -2));
        titleRow.removeFromRight (6);
        melodyButton.setBounds (titleRow.removeFromRight (melodyButtonWidth).reduced (0, 1).translated (0, -2));
        titleRow.removeFromRight (6);
        melodyHandle.setBounds (titleRow.removeFromRight (melodyHandleWidth).reduced (0, 1).translated (0, -2));
        updateScrollBar();
        if (renaming >= 0)
            startRenaming (renaming);
    }

    //==========================================================================
    // Painting.

    void TimelinePanel::paint (juce::Graphics& g)
    {
        drawGlassPanel (g, getLocalBounds().toFloat());
        auto inner = getLocalBounds().reduced (padding);
        const auto& prog = shown();
        const auto l = layout();

        // Title, and what's there.
        g.setColour (colours::dim);
        g.setFont (headingFont (11.5f, true));
        g.drawText ("TIMELINE", inner.withHeight (titleHeight).withTrimmedLeft (4), juce::Justification::centredLeft);
        if (! prog.empty())
        {
            g.setFont (font (11.0f));
            g.drawText (juce::String (prog.numSections()) + (prog.numSections() == 1 ? " section, " : " sections, ") + juce::String (prog.numChords())
                            + (prog.numChords() == 1 ? " chord, " : " chords, ") + lengthText (prog.totalTicks(), beatsPerBar),
                        getLocalBounds().reduced (padding).removeFromTop (titleHeight)
                            .withTrimmedRight (dragHandleWidth + importButtonWidth + melodyButtonWidth + 28 + (melodyOn ? melodyHandleWidth + 6 : 0)),
                        juce::Justification::centredRight);
        }

        const auto ruler = rulerArea(), tabs = tabArea(), chords = chordArea();
        juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (inner.withTrimmedBottom (scrollHeight + 2));

        if (prog.empty())
        {
            g.setColour (colours::faint);
            g.setFont (font (12.5f));
            g.drawFittedText (juce::String::fromUTF8 ("Drag chords here from the palette, or double-click one. Click empty space to set the insertion marker."),
                              chords.withTrimmedTop (-tabHeight).reduced (8, 0), juce::Justification::centred, 2);
        }

        // The ruler: bar numbers and beat ticks, per section.
        const double ppt = l.geometry.pixelsPerTick();
        const int labelEvery = juce::jmax (1, (int) std::ceil (30.0 / (ppb * beatsPerBar)));
        g.setFont (font (9.5f));
        for (int s = 0; s < l.numSections(); ++s)
        {
            const int start = l.sectionTicks[(size_t) s], end = start + prog.sections[(size_t) s].ticks();
            for (int t = ((start + ticksPerBeat - 1) / ticksPerBeat) * ticksPerBeat; t < end; t += ticksPerBeat)
            {
                const float x = (float) (l.sections[(size_t) s].x0 + (t - start) * ppt);
                const int beat = t / ticksPerBeat;
                const bool barLine = beat % beatsPerBar == 0;
                if (! barLine && ppb < 8.0)
                    continue;
                g.setColour (colours::outline.withAlpha (barLine ? 1.0f : 0.6f));
                g.fillRect (x, (float) ruler.getBottom() - (barLine ? 6.0f : 3.0f), 1.0f, barLine ? 6.0f : 3.0f);
                if (barLine && (beat / beatsPerBar) % labelEvery == 0)
                {
                    g.setColour (colours::dim);
                    g.drawText (juce::String (beat / beatsPerBar + 1), juce::Rectangle<float> (x + 2.0f, (float) ruler.getY(), 30.0f, (float) ruler.getHeight() - 3.0f),
                                juce::Justification::centredLeft);
                }
            }
        }

        // The loop region (PLAN.md §5.1: an amber-tinted band): on the ruler, and behind the
        // selection.
        if (loopOn && ! prog.empty())
        {
            const auto range = prog.range (selected);
            const float x0 = (float) l.xOfTick (range.start), x1 = (float) l.xOfTick (range.end, true);
            g.setColour (night::accent.withAlpha (0.75f));
            g.fillRoundedRectangle (x0, (float) ruler.getBottom() - 2.0f, x1 - x0, 2.0f, 1.0f);
            if (! selected.empty())
            {
                g.setColour (night::accent.withAlpha (0.06f));
                g.fillRect (juce::Rectangle<float> (x0, (float) tabs.getY(), x1 - x0, (float) (chords.getBottom() - tabs.getY())));
            }
        }

        // Sections: a tab in the section's colour, then the chords as pills.
        const unsigned homeMask = scalePitchClasses (homeKey, homeScale);
        const double beatPhase = playhead >= 0.0 ? playhead - std::floor (playhead) : 0.0;
        const float pulse = (float) (1.0 - beatPhase) * (float) (1.0 - beatPhase);   // eased: bright on the beat
        const ChordRef sounding = chordAtOrder (prog, playingChord);
        const bool moving = drag == Drag::Move && ! dragCopy;
        for (int s = 0; s < l.numSections(); ++s)
        {
            const auto& sec = prog.sections[(size_t) s];
            const auto span = l.sections[(size_t) s];
            const auto tab = juce::Rectangle<float> ((float) span.x0, (float) tabs.getY(), (float) span.width(), (float) tabs.getHeight() - 2.0f);
            const auto hue = sectionColour (sec.colour);
            const bool secSelected = isSectionSelected (selected, s);
            const float fade = moving && secSelected ? 0.45f : 1.0f;

            juce::Path tabShape;
            tabShape.addRoundedRectangle (tab.getX(), tab.getY(), tab.getWidth(), tab.getHeight(), 6.0f, 6.0f, true, true, false, false);
            g.setColour (hue.withAlpha (0.34f * fade));
            g.fillPath (tabShape);
            // The lane: a faint wash of the section's colour behind its chords.
            g.setColour (hue.withAlpha (0.07f * fade));
            g.fillRect (juce::Rectangle<float> ((float) span.x0, (float) chords.getY(), (float) span.width(), (float) chords.getHeight()));
            g.setColour (hue.withAlpha (0.9f * fade));
            g.fillRect (tab.getX(), tab.getBottom() - 1.0f, tab.getWidth(), 1.0f);
            if (secSelected)
            {
                g.setColour (night::accent);
                g.strokePath (tabShape, juce::PathStrokeType (1.5f));
            }
            if (renaming != s && tab.getWidth() > 14.0f)
            {
                g.setColour (colours::text.withAlpha (fade));
                g.setFont (headingFont (12.0f, true));
                g.drawText (juce::String::fromUTF8 (sec.name.c_str()), tab.reduced (7.0f, 0.0f), juce::Justification::centredLeft, true);
            }

            for (int i = 0; i < (int) sec.chords.size(); ++i)
            {
                const auto& c = sec.chords[(size_t) i];
                const ChordRef ref { s, i };
                const auto span2 = l.chords[(size_t) s][(size_t) i];
                const auto pill = juce::Rectangle<float> ((float) span2.x0, (float) chords.getY(), (float) span2.width(), (float) chords.getHeight())
                                      .reduced (juce::jmin (1.5f, (float) span2.width() * 0.2f), 4.0f);
                const auto family = chordFamily (c.pitchClasses(), c.root());
                const bool inKey = (c.pitchClasses() & ~homeMask) == 0;
                const bool chosen = isChordSelected (selected, ref);
                const bool lit = ref == sounding;
                const float alpha = (moving && chosen ? 0.4f : 1.0f);

                juce::Path shape;
                const float radius = juce::jmin (night::controlRadius, pill.getWidth() * 0.5f);
                shape.addRoundedRectangle (pill, radius);
                if (lit)
                    drawGlow (g, shape, familyMid (family), (night::glowIdle + (night::glowPlay - night::glowIdle) * pulse) * alpha, 14);
                if (inKey)
                {
                    g.setGradientFill (juce::ColourGradient::horizontal (familyFrom (family).withAlpha (0.7f * alpha), pill.getX(),
                                                                        familyTo (family).withAlpha (0.7f * alpha), pill.getRight()));
                    g.fillPath (shape);
                }
                else
                {
                    g.setColour (night::bgTop.withAlpha (0.85f * alpha));
                    g.fillPath (shape);
                    g.setGradientFill (juce::ColourGradient::horizontal (familyFrom (family).withAlpha (alpha), pill.getX(),
                                                                        familyTo (family).withAlpha (alpha), pill.getRight()));
                    g.strokePath (shape, juce::PathStrokeType (1.6f));
                }
                if (lit)
                {
                    g.setColour (juce::Colours::white.withAlpha (0.08f + 0.14f * pulse));
                    g.fillPath (shape);
                }
                if (chosen || (hovered.kind == TimelineHit::Kind::Chord && hovered.chord == ref))
                {
                    g.setColour (chosen ? night::accent : juce::Colours::white.withAlpha (0.35f));
                    g.drawRoundedRectangle (pill.reduced (0.5f), radius, chosen ? 2.0f : 1.0f);
                }

                if (pill.getWidth() >= 22.0f)
                {
                    const auto label = labelFor (c);
                    auto text = pill.reduced (5.0f, 4.0f);
                    const bool darkInk = inKey && family == ChordFamily::Major;
                    g.setColour ((darkInk ? night::bgTop : night::text).withAlpha (alpha));
                    g.setFont (headingFont (juce::jlimit (11.0f, 15.0f, text.getHeight() * 0.42f), true));
                    g.drawFittedText (juce::String::fromUTF8 (label.name.c_str()), text.removeFromTop (text.getHeight() * 0.56f).toNearestInt(),
                                      juce::Justification::centredBottom, 1, 0.6f);
                    g.setColour ((darkInk ? night::bgTop.withAlpha (0.7f) : night::text.withAlpha (0.7f)).withMultipliedAlpha (alpha));
                    g.setFont (font (10.5f));
                    g.drawFittedText (juce::String::fromUTF8 (label.numeral.c_str()), text.toNearestInt(), juce::Justification::centredTop, 1, 0.6f);
                }
            }
        }

        // The next slot: the suggestion faded, a dashed edge in its family's colour, its place
        // among the others as dots.
        if (l.hasGhost && ghostIndex < (int) ghostChords.size())
        {
            const auto& cell = ghostChords[(size_t) ghostIndex];
            const auto slot = juce::Rectangle<float> ((float) l.ghost.x0, (float) chords.getY(), (float) l.ghost.width(), (float) chords.getHeight())
                                  .reduced (2.0f, 4.0f);
            const bool hot = hovered.kind == TimelineHit::Kind::Ghost;
            const float radius = juce::jmin (night::controlRadius, slot.getWidth() * 0.5f);
            juce::Path shape;
            shape.addRoundedRectangle (slot, radius);
            g.setGradientFill (juce::ColourGradient::horizontal (familyFrom (cell.family).withAlpha (hot ? 0.26f : 0.14f), slot.getX(),
                                                                familyTo (cell.family).withAlpha (hot ? 0.26f : 0.14f), slot.getRight()));
            g.fillPath (shape);
            juce::Path dashed;
            const float dash[] = { 4.0f, 3.0f };
            juce::PathStrokeType (hot ? 1.6f : 1.2f).createDashedStroke (dashed, shape, dash, 2);
            g.setColour (familyMid (cell.family).withAlpha (hot ? 0.95f : 0.7f));
            g.fillPath (dashed);

            const auto label = labelFor (progressionChordFromCell (cell));
            auto text = slot.reduced (5.0f, 4.0f);
            g.setColour (night::text.withAlpha (hot ? 0.95f : 0.7f));
            g.setFont (headingFont (juce::jlimit (11.0f, 15.0f, text.getHeight() * 0.42f), true));
            g.drawFittedText (juce::String::fromUTF8 (label.name.c_str()), text.removeFromTop (text.getHeight() * 0.56f).toNearestInt(),
                              juce::Justification::centredBottom, 1, 0.6f);
            g.setColour (night::text.withAlpha (hot ? 0.7f : 0.5f));
            g.setFont (font (10.5f));
            g.drawFittedText (juce::String::fromUTF8 (label.numeral.c_str()), text.toNearestInt(), juce::Justification::centredTop, 1, 0.6f);

            const int n = (int) ghostChords.size();
            for (int i = 0; i < n; ++i)
            {
                g.setColour (i == ghostIndex ? night::accent : colours::faint);
                g.fillEllipse (slot.getRight() - 6.0f - (float) (n - i) * 4.5f, slot.getY() + 3.5f, 2.5f, 2.5f);
            }
            if (l.ghostSection < 0)
            {
                g.setColour (colours::faint);
                g.setFont (font (10.0f));
                g.drawText ("next", juce::Rectangle<float> (slot.getX() + 4.0f, (float) tabs.getY(), slot.getWidth() - 4.0f, (float) tabs.getHeight() - 2.0f),
                            juce::Justification::centredLeft);
            }
        }

        // The insertion marker (dashed), or where a drag would drop (solid, with a "+" for a copy
        // or a palette chord).
        const auto markerLine = [&] (InsertPoint at, bool solid)
        {
            const float x = (float) insertX (l, at);
            const float top = (float) tabs.getY(), bottom = (float) chords.getBottom();
            g.setColour (night::accent.withAlpha (solid ? 1.0f : 0.75f));
            if (solid)
            {
                g.fillRoundedRectangle (x - 1.0f, top, 2.0f, bottom - top, 1.0f);
                juce::Path tri;
                tri.addTriangle (x - 5.0f, top, x + 5.0f, top, x, top + 6.0f);
                g.fillPath (tri);
                if (at.kind == InsertPoint::Kind::NewSection)
                {
                    g.setColour (night::accent.withAlpha (0.18f));
                    g.fillRoundedRectangle (x - 6.0f, top, 12.0f, bottom - top, 4.0f);
                }
            }
            else
            {
                const float dash[] = { 3.0f, 3.0f };
                g.drawDashedLine ({ x, top, x, bottom }, dash, 2, 1.2f);
            }
        };
        if (dropping)
            markerLine (dropAt, true);
        else if (drag == Drag::None && ! (l.hasGhost && insertX (l, insertAt) == l.ghost.x0) && (hasKeyboardFocus (true) || ! prog.empty()))
            markerLine (insertAt, false);

        if (melodyOn)
            paintLane (g, l);

        // The playhead: an amber line with a short fading trail.
        if (playhead >= 0.0 && ! prog.empty())
        {
            const float x = (float) l.xOfBeat (std::fmod (playhead, juce::jmax (1.0e-9, prog.totalBeats())));
            const float top = (float) ruler.getY(), bottom = (float) (melodyOn ? laneArea().getBottom() : chords.getBottom());
            g.setGradientFill (juce::ColourGradient::horizontal (night::accent.withAlpha (0.0f), x - 26.0f, night::accent.withAlpha (0.22f), x));
            g.fillRect (juce::Rectangle<float> (x - 26.0f, top, 26.0f, bottom - top));
            g.setColour (night::accent);
            g.fillRect (juce::Rectangle<float> (x - 1.0f, top, 2.0f, bottom - top));
        }
    }

    //==========================================================================
    // The mouse.

    void TimelinePanel::mouseDown (const juce::MouseEvent& e)
    {
        if (renaming >= 0)
            finishRenaming (true);
        grabKeyboardFocus();
        if (laneMouseDown (e))
            return;
        if (noteSelected >= 0)
        {
            noteSelected = -1;
            repaint();
        }
        const auto hit = hitAt (e.position);
        const bool isChord = hit.kind == TimelineHit::Kind::Chord || hit.kind == TimelineHit::Kind::ChordEdge;
        const bool isSection = hit.kind == TimelineHit::Kind::Section || hit.kind == TimelineHit::Kind::SectionEdge;

        if (hit.kind == TimelineHit::Kind::Ghost)
        {
            pressed = hit;
            drag = Drag::None;
            if (e.mods.isPopupMenu())
                showNextMenu();
            else if (ghostIndex < (int) ghostChords.size())
            {
                processor.previewChord (progressionChordFromCell (ghostChords[(size_t) ghostIndex]));
                previewing = true;
            }
            return;
        }

        if (e.mods.isPopupMenu())
        {
            if (isChord)
            {
                if (! isChordSelected (selected, hit.chord))
                    setSelection (Selection::chord (hit.chord.section, hit.chord.index));
                showChordMenu (hit.chord);
            }
            else if (isSection)
            {
                if (! isSectionSelected (selected, hit.section))
                    setSelection (Selection::section (hit.section));
                showSectionMenu (hit.section);
            }
            else
            {
                setMarker (dropPoint (layout(), e.position.x));
                showSpaceMenu();
            }
            return;
        }

        pressed = hit;
        dragX = e.position.x;
        selectOnRelease = false;
        dragLayout = layout();
        const bool toggle = e.mods.isShiftDown() || e.mods.isCommandDown();
        if (hit.isEdge())
        {
            if (! isSelected (selected, hit))
                setSelection (selectItem (model, {}, hit, false));
            drag = hit.kind == TimelineHit::Kind::ChordEdge ? Drag::ResizeChord : Drag::ResizeSection;
            dragPreview = model;
            return;
        }
        if (hit.kind != TimelineHit::Kind::None)
        {
            if (toggle || ! isSelected (selected, hit))
                setSelection (selectItem (model, selected, hit, toggle));
            else
                selectOnRelease = true;
            drag = toggle ? Drag::None : Drag::Pending;
            if (isChord && ! toggle)
                if (const auto* c = model.chord (hit.chord))
                {
                    processor.previewChord (*c);
                    previewing = true;
                }
            return;
        }
        if (! toggle)
            setSelection ({});
        setMarker (dropPoint (layout(), e.position.x));
        drag = Drag::None;
    }

    void TimelinePanel::mouseDrag (const juce::MouseEvent& e)
    {
        if (noteDrag())
        {
            laneMouseDrag (e);
            return;
        }
        const float x = e.position.x;
        switch (drag)
        {
            case Drag::ResizeChord:
                dragPreview = model;
                resizeChordToX (dragPreview, dragLayout, pressed.chord, x, snap, beatsPerBar);
                repaint();
                break;
            case Drag::ResizeSection:
                dragPreview = model;
                resizeSectionToX (dragPreview, dragLayout, pressed.section, x, snap, beatsPerBar);
                repaint();
                break;
            case Drag::Pending:
                if (std::abs (x - dragX) < 4.0f)
                    break;
                endPreview();
                drag = Drag::Move;
                selectOnRelease = false;
                dropping = true;
                [[fallthrough]];
            case Drag::Move:
                dropAt = dropPoint (layout(), x);
                dragCopy = e.mods.isAltDown();
                setMouseCursor (dragCopy ? juce::MouseCursor::CopyingCursor : juce::MouseCursor::DraggingHandCursor);
                repaint();
                break;
            case Drag::None:
                break;
        }
    }

    void TimelinePanel::mouseUp (const juce::MouseEvent& e)
    {
        if (noteDrag())
        {
            laneMouseUp (e);
            return;
        }
        endPreview();
        const float x = e.position.x;
        const Drag was = drag;
        drag = Drag::None;
        dropping = false;
        setMouseCursor (juce::MouseCursor::NormalCursor);
        switch (was)
        {
            case Drag::ResizeChord:
            {
                const ChordRef r = pressed.chord;
                const auto l = dragLayout;
                const Snap sn = snap;
                const int bpb = beatsPerBar;
                edit ("Resize chord", [&] (ChordProgression& q, Selection&) { return resizeChordToX (q, l, r, x, sn, bpb); });
                break;
            }
            case Drag::ResizeSection:
            {
                const int s = pressed.section;
                const auto l = dragLayout;
                const Snap sn = snap;
                const int bpb = beatsPerBar;
                edit ("Resize section", [&] (ChordProgression& q, Selection&) { return resizeSectionToX (q, l, s, x, sn, bpb); });
                break;
            }
            case Drag::Move:
            {
                const Selection sel = selected;
                const bool copy = e.mods.isAltDown();
                const auto l = layout();
                edit (copy ? "Duplicate" : "Move", [&] (ChordProgression& q, Selection& out) { return dropSelection (q, l, sel, x, copy, &out); });
                break;
            }
            case Drag::Pending:
                if (selectOnRelease)
                    setSelection (selectItem (model, selected, pressed, false));
                break;
            case Drag::None:
                break;
        }
        repaint();
    }

    void TimelinePanel::mouseMove (const juce::MouseEvent& e)
    {
        if (laneArea().toFloat().contains (e.position))
        {
            const int n = noteAt (e.position);
            const bool edge = n >= 0 && e.position.x >= noteBounds (model.melody[(size_t) n]).getRight() - 4.0f;
            setMouseCursor (edge ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
            setTooltip (laneTooltip (e.position));
            hovered = {};
            return;
        }
        const auto hit = hitAt (e.position);
        if (hit == hovered)
            return;
        hovered = hit;
        setMouseCursor (hit.isEdge() ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
        updateTooltip (hit);
        repaint();
    }

    void TimelinePanel::mouseExit (const juce::MouseEvent&)
    {
        hovered = {};
        updateTooltip ({});
        repaint();
    }

    void TimelinePanel::updateTooltip (const TimelineHit& hit)
    {
        juce::String tip;
        if (hit.kind == TimelineHit::Kind::Ghost && ghostIndex < (int) ghostChords.size())
        {
            const auto label = labelFor (progressionChordFromCell (ghostChords[(size_t) ghostIndex]));
            tip << "Next: " << juce::String::fromUTF8 (label.name.c_str()) << " (" << juce::String::fromUTF8 (label.numeral.c_str()) << "), "
                << (ghostIndex + 1) << " of " << (int) ghostChords.size()
                << ". Click to hear it, double-click to add it; scroll for the others, right-click for the list.";
        }
        else if (const auto* c = model.chord (hit.chord); c != nullptr && (hit.kind == TimelineHit::Kind::Chord || hit.kind == TimelineHit::Kind::ChordEdge))
        {
            const auto label = labelFor (*c);
            tip << juce::String::fromUTF8 (label.name.c_str()) << " (" << juce::String::fromUTF8 (label.numeral.c_str()) << "), "
                << lengthText (c->ticks, beatsPerBar) << ". "
                << (hit.kind == TimelineHit::Kind::ChordEdge ? "Drag to change its length (snapped)." : "Drag to move it (Alt: a copy); right-click for more.");
        }
        else if (model.validSection (hit.section))
        {
            const auto& sec = model.sections[(size_t) hit.section];
            tip << juce::String::fromUTF8 (sec.name.c_str()) << ": " << (int) sec.chords.size() << (sec.chords.size() == 1 ? " chord, " : " chords, ")
                << lengthText (sec.ticks(), beatsPerBar) << ". "
                << (hit.kind == TimelineHit::Kind::SectionEdge ? "Drag to scale its chords." : "Drag to move it (Alt: a copy); double-click to rename.");
        }
        setTooltip (tip);
    }

    void TimelinePanel::mouseDoubleClick (const juce::MouseEvent& e)
    {
        if (laneArea().toFloat().contains (e.position))
        {
            // The first click of the two added a note on empty space; on a note, it goes.
            const int n = noteAt (e.position);
            if (n >= 0 && n == noteSelected && n != justAdded)
            {
                drag = Drag::None;
                notePressed = -1;
                deleteNote (n);
            }
            return;
        }
        const auto hit = hitAt (e.position);
        if (hit.kind == TimelineHit::Kind::Section)
            startRenaming (hit.section);
        else if (hit.kind == TimelineHit::Kind::Ghost)
        {
            endPreview();
            addNext();
        }
    }

    void TimelinePanel::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
    {
        if (e.mods.isAltDown() && e.mods.isShiftDown())
        {
            const float delta = w.deltaY != 0.0f ? w.deltaY : w.deltaX;
            const auto before = geometry();
            const auto z = zoomAround (before, 1.0 + juce::jlimit (-0.5, 0.5, (double) delta), e.position.x);
            ppb = z.pixelsPerBeat;
            scrollTo (scroll + (before.origin - z.origin));   // origin = chord area + 8 - scroll
            if (onZoom)
                onZoom (ppb);
            return;
        }
        // Up and down on the next slot step through its suggestions (a notch at a time; a
        // trackpad's smooth scroll once per quarter).
        if (w.deltaY != 0.0f && std::abs (w.deltaY) >= std::abs (w.deltaX) && hitAt (e.position).kind == TimelineHit::Kind::Ghost)
        {
            wheelAccum += w.deltaY;
            const float step = w.isSmooth ? 0.25f : 0.0f;
            if (std::abs (wheelAccum) > step)
            {
                cycleNext (wheelAccum > 0.0f ? -1 : 1);
                wheelAccum = 0.0f;
            }
            return;
        }
        const float delta = w.deltaX != 0.0f ? w.deltaX : w.deltaY;
        scrollTo (scroll - delta * 240.0);
    }

    //==========================================================================
    // Menus.

    void TimelinePanel::showChordMenu (ChordRef r)
    {
        const auto* c = model.chord (r);
        if (c == nullptr)
            return;
        juce::Component::SafePointer<TimelinePanel> self (this);
        juce::PopupMenu inversion, octave, bass, menu;
        static const char* const inversions[] = { "Root position", "1st inversion", "2nd inversion", "3rd inversion" };
        // Only the inversions the chord has (slotNotes stops at its last tone): a triad has two.
        const int invCount = std::min (maxChordInversion, std::max (0, c->chord.size - 1));
        for (int i = 0; i <= invCount; ++i)
            inversion.addItem (inversions[i], true, c->inversion == i, [self, r, i] { if (self) self->setInversion (r, i); });
        for (int o = maxChordOctave; o >= minChordOctave; --o)
            octave.addItem (o == 0 ? juce::String ("As built") : (o > 0 ? "+" : "") + juce::String (o), true, c->octave == o,
                            [self, r, o] { if (self) self->setOctave (r, o); });
        bass.addItem ("None", true, c->bass < 0, [self, r] { if (self) self->setBass (r, -1); });
        const Spelling sp = makeSpelling (homeKey, homeScale);
        for (int k = 0; k < 12; ++k)
        {
            const int pc = (homeKey + k) % 12;
            bass.addItem (juce::String (sp.name (pc)), true, c->bass == pc, [self, r, pc] { if (self) self->setBass (r, pc); });
        }
        // Replace with ▸ (PLAN.md §3.5): in the palette's lens (1.4); for Function its
        // substitutes, then the palette chords nearest it.
        juce::PopupMenu replace;
        replace.addSectionHeader (juce::String (lensName (relationLens)) + " lens");
        for (const auto& rep : replacementsFor (*c, homeKey, homeScale, 12, relationLens))
        {
            auto with = *c;
            with.chord = rep.chord;
            const auto label = labelFor (with);
            replace.addItem (juce::String::fromUTF8 (label.name.c_str()) + "  (" + juce::String::fromUTF8 (label.numeral.c_str()) + ")  "
                                 + juce::String::fromUTF8 ("\xe2\x80\x94 ") + juce::String::fromUTF8 (rep.reason.c_str()),
                             [self, r, chord = rep.chord] { if (self) self->replaceChordWith (r, chord); });
        }
        menu.addSectionHeader (juce::String::fromUTF8 (labelFor (*c).name.c_str()));
        menu.addSubMenu (juce::String::fromUTF8 ("Replace with"), replace, replace.getNumItems() > 1);
        menu.addSubMenu ("Inversion", inversion);
        menu.addSubMenu ("Octave", octave);
        menu.addSubMenu ("Bass note", bass);
        menu.addSeparator();
        menu.addItem ("Duplicate", [self] { if (self) self->duplicateSelection(); });
        menu.addItem ("Copy", [self] { if (self) self->copySelection(); });
        menu.addItem ("Cut", [self] { if (self) self->cutSelection(); });
        menu.addItem ("Paste after", ! clipboard.empty(), false, [self] { if (self) self->paste(); });
        menu.addItem ("Delete", [self] { if (self) self->deleteSelection(); });
        menu.addSeparator();
        menu.addItem ("Rename section" + juce::String::fromUTF8 ("\xe2\x80\xa6"), [self, s = r.section] { if (self) self->startRenaming (s); });
        menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition());
    }

    void TimelinePanel::showSectionMenu (int s)
    {
        if (! model.validSection (s))
            return;
        juce::Component::SafePointer<TimelinePanel> self (this);
        juce::PopupMenu colour, menu;
        for (int i = 0; i < numSectionColours; ++i)
            colour.addColouredItem (i + 100, sectionColourNames[i], sectionColour (i), true, model.sections[(size_t) s].colour == i);
        menu.addSectionHeader (juce::String::fromUTF8 (model.sections[(size_t) s].name.c_str()));
        menu.addItem ("Rename" + juce::String::fromUTF8 ("\xe2\x80\xa6"), [self, s] { if (self) self->startRenaming (s); });
        menu.addSubMenu ("Colour", colour);
        menu.addSeparator();
        menu.addItem ("Duplicate", [self] { if (self) self->duplicateSelection(); });
        menu.addItem ("Copy", [self] { if (self) self->copySelection(); });
        menu.addItem ("Cut", [self] { if (self) self->cutSelection(); });
        menu.addItem ("Paste after", ! clipboard.empty(), false, [self] { if (self) self->paste(); });
        menu.addItem ("Delete", [self] { if (self) self->deleteSelection(); });
        menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [self, s] (int result)
        {
            if (self != nullptr && result >= 100 && result < 100 + numSectionColours)
                self->setSectionColour (s, result - 100);
        });
    }

    void TimelinePanel::showSpaceMenu()
    {
        juce::Component::SafePointer<TimelinePanel> self (this);
        juce::PopupMenu menu;
        menu.addItem ("Paste here", ! clipboard.empty(), false, [self] { if (self) self->paste(); });
        menu.addItem (juce::String::fromUTF8 ("Import MIDI here\xe2\x80\xa6"), [self] { if (self) self->chooseAndImport(); });
        menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition());
    }

    //==========================================================================
    // A .mid dropped in (Phase 9).

    static bool isMidiFile (const juce::String& path)
    {
        return path.endsWithIgnoreCase (".mid") || path.endsWithIgnoreCase (".midi") || path.endsWithIgnoreCase (".smf");
    }

    bool TimelinePanel::isInterestedInFileDrag (const juce::StringArray& files)
    {
        for (const auto& f : files)
            if (isMidiFile (f))
                return true;
        return false;
    }

    void TimelinePanel::fileDragEnter (const juce::StringArray& files, int x, int y) { fileDragMove (files, x, y); }

    void TimelinePanel::fileDragMove (const juce::StringArray&, int x, int y)
    {
        laneDropping = laneArea().contains (x, y);
        if (laneDropping)
        {
            dropping = false;
            repaint();
            return;
        }
        dropping = true;
        dropAt = dropPoint (layout(), (double) x);
        repaint();
    }

    void TimelinePanel::fileDragExit (const juce::StringArray&)
    {
        dropping = false;
        laneDropping = false;
        repaint();
    }

    void TimelinePanel::filesDropped (const juce::StringArray& files, int x, int y)
    {
        dropping = false;
        const bool onLane = laneArea().contains (x, y);
        laneDropping = false;
        for (const auto& f : files)
            if (isMidiFile (f))
            {
                if (onLane)
                {
                    // From the bar it lands on.
                    const int bar = ticksPerBeat * beatsPerBar;
                    importGhosts (juce::File (f), (int) std::floor (laneTickAt ((float) x) / bar) * bar);
                }
                else
                    importFile (juce::File (f), (float) x);
                break;
            }
        repaint();
    }

    void TimelinePanel::chooseAndImport()
    {
        if (! chooseFile)
            return;
        juce::Component::SafePointer<TimelinePanel> self (this);
        const InsertPoint at = insertAt;
        chooseFile ([self, at] (const juce::File& f) { if (self != nullptr) self->importFileAt (f, at); });
    }

    bool TimelinePanel::importFile (const juce::File& file, float x)
    {
        return importFileAt (file, dropPoint (layout(), x));
    }

    bool TimelinePanel::importFileAt (const juce::File& file, InsertPoint at)
    {
        juce::MemoryBlock data;
        const auto say = [this] (const juce::String& s) { if (onImport) onImport (s); };
        if (! file.loadFileAsData (data))
        {
            say ("Couldn't read " + file.getFileName() + ".");
            return false;
        }
        const auto imported = importMidiFile ((const uint8_t*) data.getData(), data.getSize(), homeKey, homeScale,
                                              file.getFileNameWithoutExtension().toStdString());
        if (! imported.ok())
        {
            say (file.getFileName() + ": " + juce::String (imported.error) + ".");
            return false;
        }
        if (imported.chords.empty())
        {
            if (imported.numNotes == 0 && imported.drumNotes > 0)
                say (file.getFileName() + " is all drums (" + juce::String (imported.drumNotes) + " notes): no chords to import.");
            else
                say (file.getFileName() + " has no chords (" + juce::String (imported.numNotes) + " notes"
                     + (imported.drumNotes > 0 ? ", besides its drums" : "") + "). To match chords to a melody, drop it on Match.");
            return false;
        }
        at = clampInsertPoint (model, at);
        ProgressionClip clip;
        clip.parts = imported.chords.sections;
        const bool did = edit ("Import MIDI", [&] (ChordProgression& q, Selection& sel)
        {
            // Into a section, the chords join it; elsewhere each of the file's sections is one.
            return q.insert (at, clip, &sel);
        });
        if (! did)
        {
            say ("No room for " + file.getFileName() + "'s " + juce::String (imported.chords.numChords()) + " chords (256 at most).");
            return false;
        }
        say (file.getFileName() + ": " + juce::String (imported.chords.numChords()) + " chords in "
             + juce::String (imported.chords.numSections()) + (imported.chords.numSections() == 1 ? " section" : " sections")
             + (imported.droppedChords > 0 ? ", " + juce::String (imported.droppedChords) + " left out (too many)" : juce::String())
             + (imported.drumNotes > 0 ? "; the drums left out" : "")
             + (imported.byBeat ? "; read a beat at a time (a busy arrangement or arpeggios)" : "") + ".");
        return true;
    }

    //==========================================================================
    // Drops from the palette.

    bool TimelinePanel::isInterestedInDragSource (const SourceDetails& d)
    {
        ProgressionChord c;
        return chordFromDragDescription (d.description, c);
    }

    void TimelinePanel::itemDragEnter (const SourceDetails& d) { itemDragMove (d); }

    void TimelinePanel::itemDragMove (const SourceDetails& d)
    {
        dropping = true;
        dropAt = dropPoint (layout(), (double) d.localPosition.x);
        repaint();
    }

    void TimelinePanel::itemDragExit (const SourceDetails&)
    {
        dropping = false;
        repaint();
    }

    void TimelinePanel::itemDropped (const SourceDetails& d)
    {
        dropping = false;
        ProgressionChord c;
        if (chordFromDragDescription (d.description, c))
            dropChordAt (c, (float) d.localPosition.x);
        repaint();
    }

    //==========================================================================
    // The melody lane (1.7).

    namespace
    {
        // MIDI 60 is C3 (as in Live).
        juce::String pitchName (int pitch)
        {
            static const char* const names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
            return juce::String (names[pitch % 12]) + juce::String (pitch / 12 - 2);
        }

        juce::Colour roleColour (GuideRole r)
        {
            switch (r)
            {
                case GuideRole::Root:      return night::accent;
                case GuideRole::ChordTone: return night::majorFrom;
                case GuideRole::Extension: return night::minorFrom;
                case GuideRole::InKey:     return juce::Colour (0xffaab3cf);
                case GuideRole::None:      return night::danger;
            }
            return colours::dim;
        }

        const char* roleText (GuideRole r)
        {
            switch (r)
            {
                case GuideRole::Root:      return "the root of";
                case GuideRole::ChordTone: return "a chord tone of";
                case GuideRole::Extension: return "an extension of";
                case GuideRole::InKey:     return "in the key, outside";
                case GuideRole::None:      return "out of the key, over";
            }
            return "";
        }
    }

    void TimelinePanel::setMelodyShown (bool on)
    {
        melodyButton.setToggleState (on, juce::dontSendNotification);
        if (on == melodyOn)
            return;
        melodyOn = on;
        melodyHandle.setVisible (on);
        if (! on)
            noteSelected = -1;
        resized();
        repaint();
    }

    juce::Rectangle<int> TimelinePanel::laneArea() const
    {
        if (! melodyOn)
            return {};
        return getLocalBounds().reduced (padding).withTrimmedBottom (scrollHeight + 2).removeFromBottom (laneHeight);
    }

    void TimelinePanel::fitLane()
    {
        int lo = 128, hi = -1;
        for (const auto* notes : { &model.melody, &model.ghosts })
            for (const auto& n : *notes)
            {
                lo = juce::jmin (lo, (int) n.pitch);
                hi = juce::jmax (hi, (int) n.pitch);
            }
        if (hi < 0)
        {
            lo = 67;                      // G3 … A4 around C4 (MIDI 72)
            hi = 81;
        }
        else
        {
            lo -= 1;
            hi += 1;
            while (hi - lo + 1 < minLaneSpan)
            {
                --lo;
                if (hi - lo + 1 < minLaneSpan)
                    ++hi;
            }
        }
        if (lo < 0) { hi -= lo; lo = 0; }
        if (hi > 127) { lo -= hi - 127; hi = 127; }
        laneLow = juce::jmax (0, lo);
        laneHigh = juce::jmin (127, hi);
    }

    float TimelinePanel::yOfPitch (int pitch) const
    {
        const auto lane = laneArea().toFloat();
        const float row = lane.getHeight() / (float) (laneHigh - laneLow + 1);
        return lane.getBottom() - ((float) (pitch - laneLow) + 0.5f) * row;
    }

    int TimelinePanel::pitchAtY (float y) const
    {
        const auto lane = laneArea().toFloat();
        const float row = lane.getHeight() / (float) (laneHigh - laneLow + 1);
        return juce::jlimit (minMelodyPitch, maxMelodyPitch, laneLow + (int) std::floor ((lane.getBottom() - y) / row));
    }

    double TimelinePanel::laneTickAt (float x) const { return juce::jmax (0.0, layout().tickOfX (x)); }

    float TimelinePanel::laneX (long long tick) const
    {
        const auto l = layout();
        return (float) (l.sections.empty() ? l.geometry.origin + (double) tick * l.geometry.pixelsPerTick() : l.xOfTick (tick));
    }

    juce::Rectangle<float> TimelinePanel::noteBounds (const MelodyNote& n) const
    {
        const auto l = layout();
        const auto x = [&] (long long t, bool atEnd)
        {
            return (float) (l.sections.empty() ? l.geometry.origin + (double) t * l.geometry.pixelsPerTick() : l.xOfTick (t, atEnd));
        };
        const auto lane = laneArea().toFloat();
        const float row = lane.getHeight() / (float) (laneHigh - laneLow + 1);
        const float h = juce::jmax (4.0f, row - 0.5f);
        const float x0 = x (n.start, false), x1 = juce::jmax (x0 + 2.0f, x (n.end(), true));
        return { x0, yOfPitch (n.pitch) - h * 0.5f, x1 - x0, h };
    }

    int TimelinePanel::noteAt (juce::Point<float> p) const
    {
        if (! laneArea().toFloat().contains (p))
            return -1;
        const auto& notes = shown().melody;
        for (int i = (int) notes.size() - 1; i >= 0; --i)
            if (noteBounds (notes[(size_t) i]).expanded (0.0f, 1.5f).contains (p))
                return i;
        return -1;
    }

    void TimelinePanel::selectNote (int index)
    {
        noteSelected = index >= 0 && index < (int) model.melody.size() ? index : -1;
        repaint();
    }

    int TimelinePanel::noteSnapUnit() const noexcept { return snapUnitTicks (snap, beatsPerBar); }

    int TimelinePanel::addNoteAt (juce::Point<float> p)
    {
        if (! laneArea().toFloat().contains (p) || noteAt (p) >= 0)
            return -1;
        const int unit = noteSnapUnit();
        MelodyNote n;
        n.start = (int) std::floor (laneTickAt (p.x) / unit) * unit;
        n.ticks = snap == Snap::Off ? ticksPerBeat / 4 : unit;
        n.pitch = (uint8_t) pitchAtY (p.y);
        int index = -1;
        edit ("Add note", [&] (ChordProgression& q, Selection&) { index = addMelodyNote (q, n); return index >= 0; });
        selectNote (index);
        return index;
    }

    bool TimelinePanel::deleteNote (int index)
    {
        const bool did = edit ("Delete note", [&] (ChordProgression& q, Selection&) { return removeMelodyNote (q, index); });
        if (did)
            selectNote (-1);
        return did;
    }

    bool TimelinePanel::keepGhostNotes()
    {
        return edit ("Keep ghost notes", [] (ChordProgression& q, Selection&) { return keepGhosts (q); });
    }

    bool TimelinePanel::clearGhostNotes()
    {
        return edit ("Clear ghost notes", [] (ChordProgression& q, Selection&) { return clearGhosts (q); });
    }

    bool TimelinePanel::clearMelody()
    {
        const bool did = edit ("Clear melody", [] (ChordProgression& q, Selection&) { return chordzimmer::clearMelody (q); });
        if (did)
            selectNote (-1);
        return did;
    }

    bool TimelinePanel::importGhosts (const juce::File& file, int atTick)
    {
        const auto say = [this] (const juce::String& text) { if (onImport) onImport (text); };
        juce::MemoryBlock data;
        MidiSong song;
        std::string error;
        if (! file.loadFileAsData (data))
        {
            say ("Couldn't read " + file.getFileName() + ".");
            return false;
        }
        if (! readMidiFile ((const uint8_t*) data.getData(), data.getSize(), song, error))
        {
            say (file.getFileName() + ": " + juce::String (error) + ".");
            return false;
        }
        const auto ghosts = ghostsFromSong (song, juce::jmax (0, atTick));
        if (ghosts.notes.empty())
        {
            say (file.getFileName() + (ghosts.drumNotes > 0 ? " is all drums: no ghost notes." : " has no notes: no ghost notes."));
            return false;
        }
        const auto notes = ghosts.notes;
        edit ("Ghost notes", [&] (ChordProgression& q, Selection&) { return setGhosts (q, notes); });
        say (file.getFileName() + ": " + juce::String ((int) notes.size()) + " ghost notes in the melody lane"
             + (ghosts.dropped > 0 ? ", " + juce::String (ghosts.dropped) + " left out" : juce::String())
             + (ghosts.drumNotes > 0 ? "; the drums left out" : "")
             + ". Draw over them, or right-click: Keep ghost notes as melody.");
        return true;
    }

    void TimelinePanel::chooseGhosts()
    {
        if (! chooseFile)
            return;
        juce::Component::SafePointer<TimelinePanel> self (this);
        chooseFile ([self] (const juce::File& f) { if (self != nullptr) self->importGhosts (f, 0); });
    }

    juce::String TimelinePanel::laneTooltip (juce::Point<float> p) const
    {
        const int i = noteAt (p);
        if (i >= 0)
        {
            const auto& n = model.melody[(size_t) i];
            const auto* c = model.chord (model.chordAt (n.start));
            juce::String tip = pitchName (n.pitch) + ", " + lengthText (n.ticks, beatsPerBar) + ": ";
            if (c != nullptr)
                tip << roleText (melodyRole (model, n, homeKey, homeScale)) << " " << juce::String::fromUTF8 (labelFor (*c).name.c_str());
            else
                tip << (melodyRole (model, n, homeKey, homeScale) == GuideRole::None ? "out of the key" : "in the key") << ", past the chords";
            return tip + ". Drag to move it, its right edge to resize; double-click to delete.";
        }
        for (const auto& g : model.ghosts)
            if (noteBounds (g).contains (p))
                return "Ghost note " + pitchName (g.pitch) + ": draw over it, or right-click: Keep ghost notes as melody.";
        return juce::String::fromUTF8 ("Melody lane: click to add a note (the snap\xe2\x80\x99s length), drag to draw it longer. Right-click for ghost notes from a MIDI file.");
    }

    bool TimelinePanel::laneMouseDown (const juce::MouseEvent& e)
    {
        if (! laneArea().toFloat().contains (e.position))
            return false;
        const int i = noteAt (e.position);
        if (e.mods.isPopupMenu())
        {
            selectNote (i);
            showLaneMenu (i);
            return true;
        }
        pressAt = e.position;
        dragPreview = model;
        if (i >= 0)
        {
            selectNote (i);
            notePressed = i;
            noteAtPress = noteNow = model.melody[(size_t) i];
            drag = e.position.x >= noteBounds (noteAtPress).getRight() - 4.0f ? Drag::NoteResize : Drag::NoteMove;
            return true;
        }
        // Empty space: a new note, drawn longer by dragging.
        const int unit = noteSnapUnit();
        MelodyNote n;
        n.start = (int) std::floor (laneTickAt (e.position.x) / unit) * unit;
        n.ticks = snap == Snap::Off ? ticksPerBeat / 4 : unit;
        n.pitch = (uint8_t) pitchAtY (e.position.y);
        notePressed = addMelodyNote (dragPreview, n);
        if (notePressed < 0)
        {
            if (onImport)
                onImport ("The melody lane is full (" + juce::String (maxMelodyNotes) + " notes).");
            return true;
        }
        noteAtPress = noteNow = n;
        noteSelected = -1;
        drag = Drag::NoteDraw;
        repaint();
        return true;
    }

    void TimelinePanel::laneMouseDrag (const juce::MouseEvent& e)
    {
        const int unit = noteSnapUnit();
        const double tick = laneTickAt (e.position.x);
        auto n = noteAtPress;
        if (drag == Drag::NoteDraw || drag == Drag::NoteResize)
        {
            const double length = tick - n.start;
            n.ticks = juce::jlimit (1, maxChordTicks, (int) juce::jmax ((double) (drag == Drag::NoteDraw ? noteAtPress.ticks : unit), std::round (length / unit) * unit));
        }
        else
        {
            if (e.getDistanceFromDragStart() < 3)
                return;
            const double dt = tick - laneTickAt (pressAt.x);
            n.start = juce::jmax (0, noteAtPress.start + (int) std::round (dt / unit) * unit);
            n.pitch = (uint8_t) juce::jlimit (minMelodyPitch, maxMelodyPitch, (int) noteAtPress.pitch + pitchAtY (e.position.y) - pitchAtY (pressAt.y));
        }
        if (n == noteNow)
            return;
        noteNow = n;
        dragPreview = model;
        if (drag == Drag::NoteDraw)
            addMelodyNote (dragPreview, n);
        else
        {
            dragPreview.melody.erase (dragPreview.melody.begin() + notePressed);
            addMelodyNote (dragPreview, n);
        }
        repaint();
    }

    void TimelinePanel::laneMouseUp (const juce::MouseEvent&)
    {
        const Drag was = drag;
        drag = Drag::None;
        const auto n = noteNow;
        const int held = notePressed;
        notePressed = -1;
        int index = -1;
        justAdded = -1;
        if (was == Drag::NoteDraw)
        {
            edit ("Add note", [&] (ChordProgression& q, Selection&) { index = addMelodyNote (q, n); return index >= 0; });
            justAdded = index;
        }
        else if (! (n == noteAtPress))
            edit (was == Drag::NoteMove ? "Move note" : "Resize note", [&] (ChordProgression& q, Selection&)
            {
                if (held < 0 || held >= (int) q.melody.size())
                    return false;
                q.melody.erase (q.melody.begin() + held);
                index = addMelodyNote (q, n);
                return index >= 0;
            });
        else
            index = held;
        selectNote (index);
        repaint();
    }

    void TimelinePanel::showLaneMenu (int note)
    {
        juce::Component::SafePointer<TimelinePanel> self (this);
        juce::PopupMenu menu;
        if (note >= 0)
        {
            menu.addItem ("Delete note", [self, note] { if (self) self->deleteNote (note); });
            menu.addSeparator();
        }
        menu.addItem (juce::String::fromUTF8 ("Ghost notes from MIDI\xe2\x80\xa6"), [self] { if (self) self->chooseGhosts(); });
        menu.addItem ("Keep ghost notes as melody", ! model.ghosts.empty(), false, [self] { if (self) self->keepGhostNotes(); });
        menu.addItem ("Clear ghost notes", ! model.ghosts.empty(), false, [self] { if (self) self->clearGhostNotes(); });
        menu.addSeparator();
        menu.addItem ("Clear melody", ! model.melody.empty(), false, [self] { if (self) self->clearMelody(); });
        menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition());
    }

    void TimelinePanel::paintLane (juce::Graphics& g, const TimelineLayout& l)
    {
        const auto lane = laneArea().toFloat();
        const auto& prog = shown();
        g.setColour (night::bgTop.withAlpha (0.55f));
        g.fillRoundedRectangle (lane, 5.0f);
        g.setColour (laneDropping ? night::accent : colours::outline.withAlpha (0.7f));
        g.drawRoundedRectangle (lane.reduced (0.5f), 5.0f, laneDropping ? 1.5f : 1.0f);

        juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (lane.toNearestInt());

        // The chord lines (each chord's start), faint, so the notes line up with the harmony.
        g.setColour (colours::outline.withAlpha (0.55f));
        for (const auto& row : l.chords)
            for (const auto& span : row)
                g.fillRect ((float) span.x0, lane.getY(), 1.0f, lane.getHeight());

        // The C rows, labelled at the left.
        g.setFont (font (8.5f));
        for (int p = laneLow; p <= laneHigh; ++p)
            if (p % 12 == 0)
            {
                const float y = yOfPitch (p);
                g.setColour (colours::outline.withAlpha (0.35f));
                g.fillRect (lane.getX(), y, lane.getWidth(), 1.0f);
                g.setColour (colours::faint);
                g.drawText (pitchName (p), juce::Rectangle<float> (lane.getX() + 3.0f, y - 10.0f, 30.0f, 10.0f), juce::Justification::bottomLeft);
            }

        const int end = prog.totalTicks();
        for (const auto& n : prog.ghosts)
        {
            const auto r = noteBounds (n);
            g.setColour (colours::text.withAlpha (0.08f));
            g.fillRoundedRectangle (r, 1.5f);
            g.setColour (colours::text.withAlpha (0.32f));
            g.drawRoundedRectangle (r.reduced (0.5f), 1.5f, 1.0f);
        }
        for (int i = 0; i < (int) prog.melody.size(); ++i)
        {
            const auto& n = prog.melody[(size_t) i];
            const auto r = noteBounds (n);
            const bool past = n.start >= end;
            const auto c = roleColour (melodyRole (prog, n, homeKey, homeScale)).withMultipliedAlpha (past ? 0.4f : 1.0f);
            g.setColour (c.withAlpha (past ? 0.3f : 0.85f));
            g.fillRoundedRectangle (r, 1.5f);
            const bool held = noteDrag() ? n == noteNow : i == noteSelected;
            if (held)
            {
                g.setColour (colours::text);
                g.drawRoundedRectangle (r.expanded (1.0f), 2.0f, 1.5f);
            }
        }

        if (prog.melody.empty() && prog.ghosts.empty())
        {
            g.setColour (colours::faint);
            g.setFont (font (11.5f));
            g.drawFittedText (juce::String::fromUTF8 ("Melody: click to add a note, drag to draw it longer. Right-click for ghost notes from a MIDI file."),
                              lane.toNearestInt().reduced (40, 0), juce::Justification::centred, 1);
        }
    }
}
