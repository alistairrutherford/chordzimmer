// The melody lane (1.7) and, since 1.9, the piano roll: TimelinePanel's members for the notes
// under the chords (TimelinePanel.h describes what they do; Melody.h holds the edits).
#include "TimelinePanel.h"

namespace chordzimmer::ui
{
    namespace
    {
        // MIDI 60 is C3 (as in Live).
        juce::String pitchName (int pitch)
        {
            static const char* const names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
            return juce::String (names[pitch % 12]) + juce::String (pitch / 12 - 2);
        }

        bool isBlackKey (int pitch) noexcept
        {
            const int pc = pitch % 12;
            return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
        }

        juce::String lengthOf (int ticks, int beatsPerBar)
        {
            const int bar = ticksPerBeat * juce::jmax (1, beatsPerBar);
            if (ticks % bar == 0)
                return juce::String (ticks / bar) + (ticks == bar ? " bar" : " bars");
            const juce::String beats = juce::String (ticks / (double) ticksPerBeat, 3).trimCharactersAtEnd ("0").trimCharactersAtEnd (".");
            return beats + (ticks == ticksPerBeat ? " beat" : " beats");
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

        bool sameNote (const MelodyNote& a, const MelodyNote& b) noexcept { return a.same (b); }

        bool inNotes (const std::vector<MelodyNote>& notes, const MelodyNote& n) noexcept
        {
            for (const auto& m : notes)
                if (sameNote (m, n))
                    return true;
            return false;
        }
    }

    //==========================================================================
    // Showing it, its size and the pitches in view.

    void TimelinePanel::setMelodyShown (bool on)
    {
        melodyButton.setToggleState (on, juce::dontSendNotification);
        if (on == melodyOn)
            return;
        melodyOn = on;
        melodyHandle.setVisible (on);
        laneTabs.setVisible (on);
        velocityButton.setVisible (on);
        if (! on)
        {
            noteSel.clear();
            rollFocus = false;
        }
        resized();
        if (on)
            fitLane();
        updateScrollBar();
        repaint();
    }

    void TimelinePanel::setRollHeight (int h)
    {
        h = juce::jlimit (minRollHeight, maxRollHeight, h);
        if (h == rollHeight)
            return;
        rollHeight = h;
        clampPitchScroll();
        repaint();
    }

    juce::Rectangle<int> TimelinePanel::laneArea() const
    {
        if (! melodyOn)
            return {};
        return getLocalBounds().reduced (padding).withTrimmedBottom (scrollHeight + 2 + gripHeight).removeFromBottom (rollHeight - gripHeight);
    }

    juce::Rectangle<int> TimelinePanel::keyboardArea() const { return laneArea().removeFromLeft (keyboardWidth); }

    juce::Rectangle<int> TimelinePanel::gripArea() const
    {
        if (! melodyOn)
            return {};
        const auto lane = laneArea();
        return { lane.getX(), lane.getBottom(), lane.getWidth(), gripHeight };
    }

    int TimelinePanel::lowPitch() const noexcept { return juce::jlimit (0, 127, (int) std::ceil (pitchScroll - 0.25)); }

    int TimelinePanel::highPitch() const noexcept
    {
        const double rows = juce::jmax (1.0, laneArea().getHeight() / (double) rowHeight);
        return juce::jlimit (0, 127, (int) std::floor (pitchScroll + rows - 0.75));
    }

    void TimelinePanel::clampPitchScroll()
    {
        const double rows = juce::jmax (1.0, laneArea().getHeight() / (double) rowHeight);
        pitchScroll = juce::jlimit (0.0, juce::jmax (0.0, 128.0 - rows), pitchScroll);
    }

    // The notes (and ghosts) in view, centred, rows narrowed (to the smallest) if they don't fit;
    // none: around C4.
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
            lo = hi = 72;
        const double h = juce::jmax (1, laneArea().getHeight());
        const int span = hi - lo + 3;
        if (span * rowHeight > h)
            rowHeight = (float) juce::jmax ((double) minRowHeight, h / span);
        const double rows = h / rowHeight;
        pitchScroll = (lo + hi + 1) * 0.5 - rows * 0.5;
        clampPitchScroll();
        repaint();
    }

    void TimelinePanel::zoomRows (double factor, float aroundY)
    {
        const auto lane = laneArea().toFloat();
        const float y = aroundY >= 0.0f ? aroundY : lane.getCentreY();
        const double pitchThere = pitchScroll + (lane.getBottom() - y) / rowHeight;
        rowHeight = (float) juce::jlimit ((double) minRowHeight, (double) maxRowHeight, rowHeight * factor);
        pitchScroll = pitchThere - (lane.getBottom() - y) / rowHeight;
        clampPitchScroll();
        repaint();
    }

    void TimelinePanel::scrollPitches (double rows)
    {
        pitchScroll += rows;
        clampPitchScroll();
        repaint();
    }

    float TimelinePanel::yOfPitch (int pitch) const
    {
        return laneArea().toFloat().getBottom() - (float) ((pitch + 0.5 - pitchScroll) * rowHeight);
    }

    int TimelinePanel::pitchAtY (float y) const
    {
        return juce::jlimit (minMelodyPitch, maxMelodyPitch, (int) std::floor (pitchScroll + (laneArea().toFloat().getBottom() - y) / rowHeight));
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
        const float h = juce::jmax (3.0f, rowHeight - 1.0f);
        const float x0 = x (n.start, false), x1 = juce::jmax (x0 + 2.0f, x (n.end(), true));
        return { x0, yOfPitch (n.pitch) - h * 0.5f, x1 - x0, h };
    }

    int TimelinePanel::noteAt (juce::Point<float> p) const
    {
        if (! laneArea().toFloat().contains (p) || keyboardArea().toFloat().contains (p))
            return -1;
        const auto& notes = shown().melody;
        for (int i = (int) notes.size() - 1; i >= 0; --i)
            if (notes[(size_t) i].lane == melodyLane && noteBounds (notes[(size_t) i]).expanded (0.0f, 1.0f).contains (p))
                return i;
        return -1;
    }

    // A note of another lane under `p` (drawn faintly, 1.12), or -1.
    int TimelinePanel::otherLaneNoteAt (juce::Point<float> p) const
    {
        if (! laneArea().toFloat().contains (p) || keyboardArea().toFloat().contains (p))
            return -1;
        const auto& notes = shown().melody;
        for (int i = (int) notes.size() - 1; i >= 0; --i)
            if (notes[(size_t) i].lane != melodyLane && noteBounds (notes[(size_t) i]).contains (p))
                return i;
        return -1;
    }

    //==========================================================================
    // The lanes (1.12): the one edited; the others show faintly.

    void TimelinePanel::setMelodyLane (int lane)
    {
        lane = juce::jlimit (0, maxMelodyLanes - 1, lane);
        if (lane == melodyLane)
            return;
        melodyLane = lane;
        noteSel.clear();
        hoverNoteOn = false;
        laneTabs.set (melodyLane, model);
        melodyHandle.update (model, beatsPerBar, melodyLane);
        if (onMelodyLane != nullptr)
            onMelodyLane (melodyLane);
        repaint();
    }

    //==========================================================================
    // The selection.

    int TimelinePanel::selectedNote() const noexcept { return noteSel.empty() ? -1 : findMelodyNote (model, noteSel.front()); }

    void TimelinePanel::selectNote (int index)
    {
        if (index >= 0 && index < (int) model.melody.size())
            setSelectedNotes ({ model.melody[(size_t) index] });
        else
            setSelectedNotes ({});
    }

    void TimelinePanel::setSelectedNotes (std::vector<MelodyNote> notes)
    {
        noteSel = presentMelodyNotes (model, notes);
        repaint();
    }

    bool TimelinePanel::isNoteSelected (const MelodyNote& n) const noexcept { return inNotes (noteSel, n); }

    void TimelinePanel::selectAllNotes()
    {
        rollFocus = true;
        std::vector<MelodyNote> all;
        for (const auto& n : model.melody)
            if (n.lane == melodyLane)
                all.push_back (n);
        setSelectedNotes (all);
    }

    void TimelinePanel::selectNotesIn (juce::Rectangle<float> r, bool add)
    {
        const int from = (int) std::floor (laneTickAt (r.getX())), to = (int) std::ceil (laneTickAt (r.getRight()));
        auto found = melodyNotesIn (model, from, to, pitchAtY (r.getBottom()), pitchAtY (r.getY()), melodyLane);
        if (add)
            for (const auto& n : boxBase)
                if (! inNotes (found, n))
                    found.push_back (n);
        setSelectedNotes (found);
    }

    bool TimelinePanel::notesActive() const noexcept { return melodyOn && rollFocus && ! noteSel.empty(); }

    int TimelinePanel::noteSnapUnit() const noexcept { return snapUnitTicks (snap, beatsPerBar); }

    // The edges to resize by: up to 4 px each side (a quarter of a short note); a note under 8 px
    // only its end.
    int TimelinePanel::noteEdgeAt (const MelodyNote& n, float x) const
    {
        const auto r = noteBounds (n);
        if (r.getWidth() < 8.0f)
            return x >= r.getRight() - 4.0f ? 1 : 0;
        const float edge = juce::jmin (4.0f, r.getWidth() * 0.25f);
        return x >= r.getRight() - edge ? 1 : x <= r.getX() + edge ? -1 : 0;
    }

    int TimelinePanel::snapTick (double tick) const
    {
        const int unit = noteSnapUnit();
        return juce::jmax (0, (int) std::floor (tick / unit + 1.0e-9) * unit);
    }

    // The note a click at `p` adds: on the snap, the snap's length (a 1/16 with Snap off).
    MelodyNote TimelinePanel::newNoteAt (juce::Point<float> p) const
    {
        MelodyNote n;
        n.start = snapTick (laneTickAt (p.x));
        n.ticks = snap == Snap::Off ? ticksPerBeat / 4 : noteSnapUnit();
        n.pitch = (uint8_t) pitchAtY (p.y);
        n.lane = (uint8_t) melodyLane;
        return n;
    }

    // The outline under the mouse (1.11): the note a click on empty space would add.
    void TimelinePanel::setHoverNote (juce::Point<float> p)
    {
        const bool on = melodyOn && ! velocityOn && drag == Drag::None && laneArea().toFloat().contains (p)
                     && ! keyboardArea().toFloat().contains (p) && ! gripArea().toFloat().contains (p) && noteAt (p) < 0;
        const auto n = on ? newNoteAt (p) : MelodyNote {};
        if (on == hoverNoteOn && (! on || n == hoverNote))
            return;
        hoverNoteOn = on;
        hoverNote = n;
        repaint();
    }

    //==========================================================================
    // Edits (each one undo step).

    int TimelinePanel::addNoteAt (juce::Point<float> p)
    {
        if (! laneArea().toFloat().contains (p) || keyboardArea().toFloat().contains (p) || noteAt (p) >= 0)
            return -1;
        const auto n = newNoteAt (p);
        int index = -1;
        edit ("Add note", [&] (ChordProgression& q, Selection&)
        {
            index = addMelodyNote (q, n);
            if (index >= 0)
                holdForMelody (q, { q.melody[(size_t) index] }, beatsPerBar);
            return index >= 0;
        });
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

    bool TimelinePanel::deleteSelectedNotes()
    {
        const auto which = noteSel;
        const bool did = edit (which.size() == 1 ? "Delete note" : "Delete notes",
                               [&] (ChordProgression& q, Selection&) { return removeMelodyNotes (q, which); });
        if (did)
            setSelectedNotes ({});
        return did;
    }

    bool TimelinePanel::moveSelectedNotes (int dt, int dp)
    {
        const auto which = noteSel;
        std::vector<MelodyNote> landed;
        edit (which.size() == 1 ? "Move note" : "Move notes", [&] (ChordProgression& q, Selection&)
        {
            landed = moveMelodyNotes (q, which, dt, dp);
            holdForMelody (q, landed, beatsPerBar);
            return ! landed.empty();
        });
        if (! landed.empty())
            setSelectedNotes (landed);
        return ! landed.empty();
    }

    bool TimelinePanel::duplicateSelectedNotes (int dt, int dp)
    {
        const auto which = noteSel;
        std::vector<MelodyNote> copies;
        edit (which.size() == 1 ? "Duplicate note" : "Duplicate notes", [&] (ChordProgression& q, Selection&)
        {
            copies = duplicateMelodyNotes (q, which, dt, dp);
            holdForMelody (q, copies, beatsPerBar);
            return ! copies.empty();
        });
        if (! copies.empty())
            setSelectedNotes (copies);
        return ! copies.empty();
    }

    bool TimelinePanel::copyNotes()
    {
        if (noteSel.empty())
            return false;
        noteClip = copyMelodyNotes (model, noteSel);
        clipOrigin = noteSel.front().start;
        repaint();
        return ! noteClip.empty();
    }

    bool TimelinePanel::cutNotes() { return copyNotes() && deleteSelectedNotes(); }

    bool TimelinePanel::pasteNotesAt (int tick)
    {
        if (noteClip.empty())
            return false;
        const int at = tick >= 0 ? tick : clipOrigin + noteClip.length;
        const auto clip = noteClip;
        std::vector<MelodyNote> pasted;
        edit ("Paste notes", [&] (ChordProgression& q, Selection&)
        {
            pasted = pasteMelodyNotes (q, clip, at, melodyLane);
            holdForMelody (q, pasted, beatsPerBar);
            return ! pasted.empty();
        });
        if (! pasted.empty())
        {
            rollFocus = true;
            setSelectedNotes (pasted);
            if (tick < 0)
                clipOrigin = at;            // the next paste follows on
        }
        return ! pasted.empty();
    }

    bool TimelinePanel::nudgeNotes (int steps, int semitones)
    {
        if (! notesActive())
            return false;
        return moveSelectedNotes (steps * juce::jmax (snap == Snap::Off ? ticksPerBeat / 4 : 1, noteSnapUnit()), semitones);
    }

    bool TimelinePanel::setVelocityNotes (int delta)
    {
        const auto which = noteSel;
        std::vector<MelodyNote> landed;
        edit ("Velocity", [&] (ChordProgression& q, Selection&)
        {
            landed = changeMelodyVelocity (q, which, delta);
            return ! landed.empty();
        });
        if (! landed.empty())
            setSelectedNotes (landed);
        return ! landed.empty();
    }

    void TimelinePanel::setVelocityMode (bool on)
    {
        velocityOn = on;
        velocityButton.setToggleState (on, juce::dontSendNotification);
        repaint();
    }

    juce::String TimelinePanel::chordFromNotesName (int rootPitch) const
    {
        const auto c = chordFromMelodyNotes (noteSel, rootPitch);
        return c.chord.empty() ? juce::String() : juce::String::fromUTF8 (labelFor (c).name.c_str());
    }

    bool TimelinePanel::chordFromSelectedNotes (int rootPitch, bool add)
    {
        if (noteSel.empty())
            return false;
        if (add)
            return addChord (chordFromMelodyNotes (noteSel, rootPitch));
        const ChordRef r = model.chordAt (noteSel.front().start);
        const auto c = chordFromMelodyNotes (noteSel, rootPitch);
        if (! model.valid (r) || c.chord.empty())
            return false;
        return edit ("Chord from notes", [&] (ChordProgression& q, Selection&)
        {
            const bool notes = q.replaceChord (r, c.chord);
            const bool b = q.setBass (r, c.bass);
            return notes || b;
        });
    }

    bool TimelinePanel::keepGhostNotes()
    {
        return edit ("Keep ghost notes", [lane = melodyLane] (ChordProgression& q, Selection&) { return keepGhosts (q, lane); });
    }

    bool TimelinePanel::clearGhostNotes()
    {
        return edit ("Clear ghost notes", [] (ChordProgression& q, Selection&) { return clearGhosts (q); });
    }

    bool TimelinePanel::clearMelody()
    {
        const bool did = edit ("Clear lane " + juce::String (melodyLane + 1),
                               [lane = melodyLane] (ChordProgression& q, Selection&) { return chordzimmer::clearMelody (q, lane); });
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
        fitLane();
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
        if (gripArea().toFloat().contains (p))
            return "Drag to make the piano roll taller or shorter.";
        if (keyboardArea().toFloat().contains (p))
            return pitchName (pitchAtY (p.y)) + ": click to hear it. Scroll for higher or lower notes; Alt+scroll to zoom.";
        const int i = noteAt (p);
        if (i >= 0)
        {
            const auto& n = model.melody[(size_t) i];
            const auto* c = model.chord (model.chordAt (n.start));
            juce::String tip = pitchName (n.pitch) + ", " + lengthOf (n.ticks, beatsPerBar) + (velocityOn ? ", velocity " + juce::String ((int) n.velocity) : "") + ": ";
            if (c != nullptr)
                tip << roleText (melodyRole (model, n, homeKey, homeScale)) << " " << juce::String::fromUTF8 (labelFor (*c).name.c_str());
            else
                tip << (melodyRole (model, n, homeKey, homeScale) == GuideRole::None ? "out of the key" : "in the key") << ", past the chords";
            return tip + (velocityOn ? ". Drag up or down for its velocity (Shift: finer)."
                                     : ". Drag to move it (Alt: a copy), an edge to resize; double-click to delete.");
        }
        for (const auto& g : model.ghosts)
            if (noteBounds (g).contains (p))
                return "Ghost note " + pitchName (g.pitch) + ": draw over it, or right-click: Keep ghost notes as melody.";
        if (const int o = otherLaneNoteAt (p); o >= 0)
        {
            const auto& n = model.melody[(size_t) o];
            return pitchName (n.pitch) + " in lane " + juce::String (n.lane + 1) + ": pick tab " + juce::String (n.lane + 1)
                 + " above the roll to edit it. Clicking here adds a note to lane " + juce::String (melodyLane + 1) + ".";
        }
        if (! velocityOn)
        {
            // What a click here adds (the outline), and its role as it will play.
            const auto n = newNoteAt (p);
            const auto role = melodyRoleHeld (model, n, homeKey, homeScale);
            const auto* under = model.chord (model.chordAt (n.start));
            const auto* held = under != nullptr ? under : lastChord (model);
            juce::String what = pitchName (n.pitch) + ": ";
            if (held == nullptr)
                what << (role == GuideRole::None ? "out of the key" : "in the key");
            else if (under != nullptr)
                what << roleText (role) << " " << juce::String::fromUTF8 (labelFor (*held).name.c_str());
            else
                what << "past the chords, so " << juce::String::fromUTF8 (labelFor (*held).name.c_str()) << " will hold on to it";
            return what + juce::String::fromUTF8 (". Click to add it (the snap\xe2\x80\x99s length), drag to draw it longer; Shift-drag selects in a box. "
                                                  "Right-click for ghost notes from a MIDI file.");
        }
        return "Velocity: drag a note up or down. Drag on empty space to select notes in a box.";
    }

    //==========================================================================
    // The wheel.

    bool TimelinePanel::rollWheel (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
    {
        if (! melodyOn || ! laneArea().toFloat().contains (e.position) || (e.mods.isAltDown() && e.mods.isShiftDown()))
            return false;   // Alt+Shift zooms in time, as over the chords
        const float dy = w.deltaY, dx = w.deltaX;
        if (e.mods.isAltDown())
        {
            zoomRows (1.0 + juce::jlimit (-0.5, 0.5, (double) (dy != 0.0f ? dy : dx)), e.position.y);
            return true;
        }
        if (e.mods.isShiftDown() || std::abs (dx) > std::abs (dy))
            return false;   // sideways: the timeline scrolls
        scrollPitches (dy * (w.isSmooth ? 24.0 : 6.0));
        return true;
    }

    void TimelinePanel::mouseMagnify (const juce::MouseEvent& e, float scale)
    {
        if (melodyOn && e.mods.isAltDown() && laneArea().toFloat().contains (e.position))
        {
            zoomRows (scale, e.position.y);
            return;
        }
        const auto before = geometry();
        const auto z = zoomAround (before, (double) scale, e.position.x);
        ppb = z.pixelsPerBeat;
        scrollTo (scroll + (before.origin - z.origin));
        if (onZoom)
            onZoom (ppb);
    }

    //==========================================================================
    // The mouse.

    bool TimelinePanel::laneMouseDown (const juce::MouseEvent& e)
    {
        if (! melodyOn)
            return false;
        if (gripArea().toFloat().contains (e.position) && ! e.mods.isPopupMenu())
        {
            rollFocus = true;
            drag = Drag::RollResize;
            rollHeightAtPress = rollHeight;
            pressAt = e.position;
            return true;
        }
        if (! laneArea().toFloat().contains (e.position))
            return false;
        rollFocus = true;
        if (keyboardArea().toFloat().contains (e.position))
        {
            processor.previewNote (pitchAtY (e.position.y), 100, 1.0, melodyLane);
            return true;
        }
        const int i = noteAt (e.position);
        if (e.mods.isPopupMenu())
        {
            if (i >= 0 && ! isNoteSelected (model.melody[(size_t) i]))
                selectNote (i);
            showLaneMenu (i);
            return true;
        }
        pressAt = e.position;
        dragPreview = model;
        dragDt = dragDp = dragDelta = 0;
        noteCopy = false;
        const bool add = e.mods.isShiftDown() || e.mods.isCommandDown();
        if (i >= 0)
        {
            const auto n = model.melody[(size_t) i];
            if (add)
            {
                auto sel = noteSel;
                if (isNoteSelected (n))
                    sel.erase (std::remove_if (sel.begin(), sel.end(), [&n] (const MelodyNote& m) { return sameNote (m, n); }), sel.end());
                else
                    sel.push_back (n);
                setSelectedNotes (sel);
                drag = Drag::None;
                return true;
            }
            if (! isNoteSelected (n))
                setSelectedNotes ({ n });
            notePressed = i;
            noteAtPress = noteNow = n;
            dragNotes = dragResult = noteSel;
            const int edge = noteEdgeAt (n, e.position.x);
            if (velocityOn)
                drag = Drag::NoteVelocity;
            else if (edge > 0)
                drag = Drag::NoteResize;
            else if (edge < 0)
                drag = Drag::NoteResizeStart;
            else
                drag = Drag::NoteMove;
            return true;
        }
        if (add || velocityOn)
        {
            // A selection box (added to the selection with Shift or Cmd).
            boxBase = add ? noteSel : std::vector<MelodyNote> {};
            if (! add)
                setSelectedNotes ({});
            box = { e.position, e.position };
            drag = Drag::NoteBox;
            return true;
        }
        // Empty space: a new note, drawn longer by dragging.
        const auto n = newNoteAt (e.position);
        notePressed = addMelodyNote (dragPreview, n);
        if (notePressed < 0)
        {
            if (onImport)
                onImport ("Lane " + juce::String (melodyLane + 1) + " is full (" + juce::String (maxMelodyNotes) + " notes).");
            return true;
        }
        noteAtPress = noteNow = n;
        dragResult = { n };
        noteSel.clear();
        drag = Drag::NoteDraw;
        repaint();
        return true;
    }

    void TimelinePanel::laneMouseDrag (const juce::MouseEvent& e)
    {
        const int unit = noteSnapUnit();
        const double tick = laneTickAt (e.position.x);
        switch (drag)
        {
            case Drag::RollResize:
            {
                const int h = juce::jlimit (minRollHeight, maxRollHeight, rollHeightAtPress + (int) std::lround (e.position.y - pressAt.y));
                if (h != rollHeight)
                {
                    if (onRollHeight)
                        onRollHeight (h);
                    else
                        setRollHeight (h);
                }
                return;
            }
            case Drag::NoteBox:
                box = juce::Rectangle<float> (pressAt, e.position).getIntersection (laneArea().toFloat());
                selectNotesIn (box, true);
                return;
            case Drag::NoteDraw:
            {
                auto n = noteAtPress;
                n.ticks = juce::jlimit (1, maxChordTicks, (int) juce::jmax ((double) noteAtPress.ticks, std::round ((tick - n.start) / unit) * unit));
                if (n == noteNow)
                    return;
                noteNow = n;
                dragPreview = model;
                addMelodyNote (dragPreview, n);
                dragResult = { n };
                break;
            }
            case Drag::NoteVelocity:
            {
                const double scale = e.mods.isShiftDown() ? 0.25 : 1.0;
                const int dv = (int) std::lround ((pressAt.y - e.position.y) * scale);
                if (dv == dragDelta)
                    return;
                dragDelta = dv;
                dragPreview = model;
                const auto landed = changeMelodyVelocity (dragPreview, dragNotes, dv);
                dragResult = landed.empty() ? dragNotes : landed;
                break;
            }
            case Drag::NoteResize:
            case Drag::NoteResizeStart:
            {
                const bool fromStart = drag == Drag::NoteResizeStart;
                const int minTicks = snap == Snap::Off ? ticksPerBeat / 16 : unit;
                const int delta = fromStart ? juce::jmax (0, (int) std::round (tick / unit) * unit) - noteAtPress.start
                                            : juce::jmax (minTicks, (int) std::round ((tick - noteAtPress.start) / unit) * unit) - noteAtPress.ticks;
                if (delta == dragDelta)
                    return;
                dragDelta = delta;
                dragPreview = model;
                const auto landed = resizeMelodyNotes (dragPreview, dragNotes, fromStart, delta, minTicks);
                dragResult = landed.empty() ? dragNotes : landed;
                break;
            }
            case Drag::NoteMove:
            {
                if (e.getDistanceFromDragStart() < 3 && dragDt == 0 && dragDp == 0)
                    return;
                const int dt = (int) std::round ((tick - laneTickAt (pressAt.x)) / unit) * unit;
                const int dp = pitchAtY (e.position.y) - pitchAtY (pressAt.y);
                const bool copy = e.mods.isAltDown();
                if (dt == dragDt && dp == dragDp && copy == noteCopy)
                    return;
                dragDt = dt;
                dragDp = dp;
                noteCopy = copy;
                setMouseCursor (copy ? juce::MouseCursor::CopyingCursor : juce::MouseCursor::NormalCursor);
                dragPreview = model;
                const auto landed = copy ? duplicateMelodyNotes (dragPreview, dragNotes, dt, dp) : moveMelodyNotes (dragPreview, dragNotes, dt, dp);
                dragResult = landed.empty() ? dragNotes : landed;
                break;
            }
            case Drag::None: case Drag::Pending: case Drag::Move: case Drag::ResizeChord: case Drag::ResizeSection:
                return;
        }
        repaint();
    }

    void TimelinePanel::laneMouseUp (const juce::MouseEvent& e)
    {
        const Drag was = drag;
        drag = Drag::None;
        setMouseCursor (juce::MouseCursor::NormalCursor);
        const int held = notePressed;
        notePressed = -1;
        justAdded = -1;
        const auto which = dragNotes;
        std::vector<MelodyNote> landed;
        switch (was)
        {
            case Drag::RollResize:
                return;
            case Drag::NoteBox:
                box = {};
                repaint();
                return;
            case Drag::NoteDraw:
            {
                const auto n = noteNow;
                int index = -1;
                edit ("Add note", [&] (ChordProgression& q, Selection&)
                {
                    index = addMelodyNote (q, n);
                    if (index >= 0)
                        holdForMelody (q, { q.melody[(size_t) index] }, beatsPerBar);
                    return index >= 0;
                });
                justAdded = index;
                selectNote (index);
                break;
            }
            case Drag::NoteMove:
            {
                const int dt = dragDt, dp = dragDp;
                const bool copy = noteCopy;
                if (dt == 0 && dp == 0)
                {
                    // A click on a note of several selected: just that one.
                    if (e.getDistanceFromDragStart() < 3 && held >= 0)
                        setSelectedNotes ({ noteAtPress });
                    break;
                }
                const bool many = which.size() > 1;
                edit (copy ? (many ? "Duplicate notes" : "Duplicate note") : (many ? "Move notes" : "Move note"), [&] (ChordProgression& q, Selection&)
                {
                    landed = copy ? duplicateMelodyNotes (q, which, dt, dp) : moveMelodyNotes (q, which, dt, dp);
                    holdForMelody (q, landed, beatsPerBar);
                    return ! landed.empty();
                });
                break;
            }
            case Drag::NoteResize:
            case Drag::NoteResizeStart:
            {
                const bool fromStart = was == Drag::NoteResizeStart;
                const int delta = dragDelta, minTicks = snap == Snap::Off ? ticksPerBeat / 16 : noteSnapUnit();
                if (delta != 0)
                    edit (which.size() > 1 ? "Resize notes" : "Resize note", [&] (ChordProgression& q, Selection&)
                    {
                        landed = resizeMelodyNotes (q, which, fromStart, delta, minTicks);
                        holdForMelody (q, landed, beatsPerBar);
                        return ! landed.empty();
                    });
                break;
            }
            case Drag::NoteVelocity:
            {
                const int delta = dragDelta;
                if (delta != 0)
                    edit ("Velocity", [&] (ChordProgression& q, Selection&)
                    {
                        landed = changeMelodyVelocity (q, which, delta);
                        return ! landed.empty();
                    });
                // Heard at its velocity now.
                for (const auto& n : landed.empty() ? which : landed)
                    if (sameNote (n, noteAtPress))
                        processor.previewNote (n.pitch, n.velocity, juce::jlimit (0.25, 1.0, n.ticks / (double) ticksPerBeat), melodyLane);
                break;
            }
            case Drag::None: case Drag::Pending: case Drag::Move: case Drag::ResizeChord: case Drag::ResizeSection:
                break;
        }
        if (! landed.empty())
            setSelectedNotes (landed);
        repaint();
    }

    void TimelinePanel::showLaneMenu (int note)
    {
        juce::Component::SafePointer<TimelinePanel> self (this);
        juce::PopupMenu menu;
        if (note >= 0)
        {
            const int root = model.melody[(size_t) note].pitch;
            const int count = (int) noteSel.size();
            if (count >= 2)
            {
                // A chord from the selected notes, the one clicked as its root.
                const auto name = chordFromNotesName (root);
                const bool under = model.valid (model.chordAt (noteSel.front().start));
                static const char* const classes[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
                menu.addSectionHeader ("Chord from " + juce::String (count) + " notes, root " + classes[root % 12]);
                menu.addItem ("Set " + name + " over the chord under them", under, false,
                              [self, root] { if (self) self->chordFromSelectedNotes (root, false); });
                menu.addItem ("Add " + name + " at the marker", [self, root] { if (self) self->chordFromSelectedNotes (root, true); });
                menu.addSeparator();
            }
            menu.addItem (count > 1 ? "Delete notes" : "Delete note", [self] { if (self) self->deleteSelectedNotes(); });
            menu.addItem ("Copy", [self] { if (self) self->copyNotes(); });
            menu.addSeparator();
        }
        menu.addItem ("Paste here", ! noteClip.empty(), false, [self, at = pasteTick] { if (self) self->pasteNotesAt (at); });
        const bool laneHasNotes = melodyLaneCount (model, melodyLane) > 0;
        menu.addItem ("Select all notes", laneHasNotes, false, [self] { if (self) self->selectAllNotes(); });
        menu.addSeparator();
        menu.addItem (juce::String::fromUTF8 ("Ghost notes from MIDI\xe2\x80\xa6"), [self] { if (self) self->chooseGhosts(); });
        menu.addItem ("Keep ghost notes as melody" + (melodyLanesUsed (model) > 1u || melodyLane > 0 ? " (lane " + juce::String (melodyLane + 1) + ")" : juce::String()),
                      ! model.ghosts.empty(), false, [self] { if (self) self->keepGhostNotes(); });
        menu.addItem ("Clear ghost notes", ! model.ghosts.empty(), false, [self] { if (self) self->clearGhostNotes(); });
        menu.addSeparator();
        menu.addItem ("Clear lane " + juce::String (melodyLane + 1), laneHasNotes, false, [self] { if (self) self->clearMelody(); });
        menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition());
    }

    //==========================================================================
    // Painting.

    void TimelinePanel::paintRollKeyboard (juce::Graphics& g)
    {
        const auto keys = keyboardArea().toFloat();
        g.setColour (night::bgTop);
        g.fillRect (keys);
        for (int p = lowPitch() - 1; p <= highPitch() + 1; ++p)
        {
            if (p < 0 || p > 127)
                continue;
            const float y = yOfPitch (p) - rowHeight * 0.5f;
            const auto row = juce::Rectangle<float> (keys.getX(), y, keys.getWidth(), rowHeight).getIntersection (keys);
            if (row.isEmpty())
                continue;
            const bool black = isBlackKey (p);
            g.setColour (black ? colours::blackKey : colours::whiteKey.withAlpha (0.85f));
            g.fillRect (black ? row.withWidth (keys.getWidth() * 0.62f) : row);
            g.setColour (colours::outline.withAlpha (0.5f));
            g.fillRect (row.getX(), row.getBottom() - 0.5f, row.getWidth(), 0.5f);
            if (p % 12 == 0 && rowHeight >= 6.0f)
            {
                g.setColour (colours::whiteKeyText);
                g.setFont (font (juce::jmin (9.0f, rowHeight + 1.0f)));
                g.drawText (pitchName (p), row.withTrimmedRight (2.0f), juce::Justification::centredRight);
            }
        }
        g.setColour (colours::outline);
        g.fillRect (keys.getRight() - 1.0f, keys.getY(), 1.0f, keys.getHeight());
    }

    void TimelinePanel::paintLane (juce::Graphics& g, const TimelineLayout& l)
    {
        const auto lane = laneArea().toFloat();
        const auto& prog = shown();
        g.setColour (night::bgTop.withAlpha (0.55f));
        g.fillRoundedRectangle (lane, 5.0f);

        {
            juce::Graphics::ScopedSaveState clip (g);
            g.reduceClipRegion (lane.toNearestInt().withTrimmedLeft (keyboardWidth));

            // The black keys' rows a shade darker, a line under each C.
            for (int p = lowPitch() - 1; p <= highPitch() + 1; ++p)
            {
                const float y = yOfPitch (p) - rowHeight * 0.5f;
                if (p >= 0 && p <= 127 && isBlackKey (p))
                {
                    g.setColour (juce::Colours::black.withAlpha (0.16f));
                    g.fillRect (lane.getX(), y, lane.getWidth(), rowHeight);
                }
                if (p % 12 == 0)
                {
                    g.setColour (colours::outline.withAlpha (0.45f));
                    g.fillRect (lane.getX(), y + rowHeight - 1.0f, lane.getWidth(), 1.0f);
                }
            }

            // The chord lines (each chord's start), so the notes line up with the harmony.
            g.setColour (colours::outline.withAlpha (0.55f));
            for (const auto& row : l.chords)
                for (const auto& span : row)
                    g.fillRect ((float) span.x0, lane.getY(), 1.0f, lane.getHeight());

            const int end = prog.totalTicks();
            for (const auto& n : prog.ghosts)
            {
                const auto r = noteBounds (n);
                g.setColour (colours::text.withAlpha (0.08f));
                g.fillRoundedRectangle (r, 1.5f);
                g.setColour (colours::text.withAlpha (0.32f));
                g.drawRoundedRectangle (r.reduced (0.5f), 1.5f, 1.0f);
            }
            // The other lanes (1.12): faint, in their tab's colour.
            for (const auto& n : prog.melody)
            {
                if (n.lane == melodyLane)
                    continue;
                const auto r = noteBounds (n);
                if (r.getBottom() < lane.getY() || r.getY() > lane.getBottom())
                    continue;
                const auto c = laneColour (n.lane);
                g.setColour (c.withAlpha (0.12f));
                g.fillRoundedRectangle (r, 1.5f);
                g.setColour (c.withAlpha (0.45f));
                g.drawRoundedRectangle (r.reduced (0.5f), 1.5f, 1.0f);
            }
            const auto& highlighted = noteDrag() ? dragResult : noteSel;
            for (const auto& n : prog.melody)
            {
                if (n.lane != melodyLane)
                    continue;
                const auto r = noteBounds (n);
                if (r.getBottom() < lane.getY() || r.getY() > lane.getBottom())
                    continue;
                const bool past = n.start >= end;
                const float strength = 0.55f + 0.4f * (float) n.velocity / 127.0f;
                const auto c = roleColour (melodyRole (prog, n, homeKey, homeScale));
                g.setColour (c.withAlpha (past ? 0.3f : (velocityOn ? 0.35f : strength)));
                g.fillRoundedRectangle (r, 1.5f);
                if (velocityOn)
                {
                    // The velocity: a bar from the left, its value where there's room.
                    const auto bar = r.withWidth (juce::jmax (2.0f, r.getWidth() * (float) n.velocity / 127.0f));
                    g.setColour (c.withAlpha (past ? 0.4f : 0.95f));
                    g.fillRoundedRectangle (bar, 1.5f);
                    if (r.getWidth() >= 22.0f && rowHeight >= 9.0f)
                    {
                        g.setColour (night::bgTop);
                        g.setFont (font (juce::jmin (10.0f, rowHeight)));
                        g.drawText (juce::String ((int) n.velocity), r.reduced (2.0f, 0.0f), juce::Justification::centredLeft);
                    }
                }
                if (inNotes (highlighted, n))
                {
                    g.setColour (colours::text);
                    g.drawRoundedRectangle (r.expanded (1.0f), 2.0f, 1.5f);
                }
            }

            // The note a click would add (1.11): an outline in its role's colour, as it will play.
            if (hoverNoteOn && drag == Drag::None && ! velocityOn)
            {
                const auto r = noteBounds (hoverNote);
                const auto c = roleColour (melodyRoleHeld (prog, hoverNote, homeKey, homeScale));
                g.setColour (c.withAlpha (0.18f));
                g.fillRoundedRectangle (r, 1.5f);
                g.setColour (c.withAlpha (0.9f));
                g.drawRoundedRectangle (r.reduced (0.5f), 1.5f, 1.0f);
            }

            // The selection box.
            if (drag == Drag::NoteBox && ! box.isEmpty())
            {
                g.setColour (night::accent.withAlpha (0.12f));
                g.fillRect (box);
                g.setColour (night::accent.withAlpha (0.8f));
                g.drawRect (box, 1.0f);
            }

            // Where a paste goes: a small amber mark on the roll's top edge at the mouse.
            if (rollFocus && ! noteClip.empty() && pasteTick >= 0)
            {
                const float x = laneX (pasteTick);
                juce::Path mark;
                mark.addTriangle (x - 4.0f, lane.getY(), x + 4.0f, lane.getY(), x, lane.getY() + 6.0f);
                g.setColour (night::accent);
                g.fillPath (mark);
                g.setColour (night::accent.withAlpha (0.35f));
                g.fillRect (x, lane.getY() + 6.0f, 1.0f, lane.getHeight() - 6.0f);
            }

            if (prog.melody.empty() && prog.ghosts.empty())
            {
                g.setColour (colours::faint);
                g.setFont (font (11.5f));
                g.drawFittedText (juce::String::fromUTF8 ("Piano roll: click to add a note, drag to draw it longer. Right-click for ghost notes from a MIDI file."),
                                  lane.toNearestInt().withTrimmedLeft (keyboardWidth).reduced (40, 0), juce::Justification::centred, 2);
            }
        }

        paintRollKeyboard (g);
        g.setColour (laneDropping ? night::accent : colours::outline.withAlpha (0.7f));
        g.drawRoundedRectangle (lane.reduced (0.5f), 5.0f, laneDropping ? 1.5f : 1.0f);

        // The grip under it: three short lines in the middle.
        const auto grip = gripArea().toFloat();
        g.setColour (drag == Drag::RollResize ? night::accent : colours::faint);
        for (int i = -1; i <= 1; ++i)
            g.fillRect (grip.getCentreX() - 14.0f, grip.getCentreY() + (float) i * 1.5f - 0.25f, 28.0f, 0.75f);
    }
}
