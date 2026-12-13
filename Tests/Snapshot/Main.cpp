// Editor snapshot test (PLAN.md §6 Phase 4, §7; ChordMonkey's Tests/Snapshot brought back for the
// new editor). Runs the real processor and editor without a host and checks:
//
//   1. snapshots   the editor in a fixed state (C major; Verse, Chorus, Bridge; the Chorus
//                  selected as the loop region; the playhead in the Verse) at the default size
//                  (1000 x 640), the smallest (760 x 600, keyboard hidden) and a large one
//                  (1200 x 800), the palette borrowing (a fifth down, Mixolydian), the
//                  performance popover open, and the Info View pointing at a palette chord. Each
//                  is compared with Tests/fixtures/snapshot/*.png (at most 0.5 % of pixels may
//                  differ by more than 24 levels: font rendering moves a little between macOS
//                  versions)
//   2. reachable   every host parameter has a control (the performance popover's included) but
//                  the test rig (Test pattern, Test workspace) and Pattern (the retired
//                  workspace's, PLAN.md §2)
//   3. Info View   every parameter has a brief entry; everything described can be pointed at
//                  (default and smallest size, the popover open and closed)
//   4. timeline    scripted mouse gestures on the real panel (PLAN.md §6 Phase 4): palette
//                  double-clicks and a palette drop, a chord's and a section's edge dragged, a
//                  chord moved into another section, a section Alt-dragged to the end, clicks
//                  and Shift-clicks (the loop region follows), the keys (Delete, Cmd-C/V at the
//                  marker, Cmd-D, ← →, Cmd-Z, Shift-Cmd-Z, Space, L), the menus' actions, every
//                  edit one undo step
//   5. palette     a click sounds the cell's chord through processBlock until let go; the
//                  navigator (◀ ▶, Home, mode, the dial) rebuilds it; Key carries it along; its
//                  position is saved in the UI state
//   6. undo        the processor's history: reset by a restore and by a preset with a
//                  progression, kept by one without; not saved
//   7. state       parameters, the UI's preferences (palette position, snap, zoom) and the
//                  progression restore into a new instance without reporting a change; the editor
//                  reopens at its saved size
//   8. Detect      captured chords go on the end of the timeline as "Detected", one undo step
//   9. real time   no allocation in processBlock while Preview plays and the editor edits the
//                  timeline between blocks (a malloc hook counts the audio thread's allocations)
//  10. Match       (Phase 5) Listen through processBlock (the input passes through, no
//                  allocation), the matches and the palette's rank badges, the note picker,
//                  ±2 fifths, Chord from notes' Add and Set, Clear, one popover at a time,
//                  Listen restored with the state; the editor-match snapshot
//  13. templates   (Phase 8) the factory templates load their key, scale and progression
//  14. hardening   (Phase 8; ChordMonkey's) no allocation in processBlock with everything on, the
//                  timeline playing and being edited; damaged states (random bytes, NaN and
//                  junk values, a broken progression and UI); zero-length, huge and mono blocks,
//                  bypass, all-notes-off, a reset and a rate change, SysEx, an input flood; 64
//                  instances
//  15. import      (Phase 9) a .mid dropped on the timeline (its chords, its markers' sections,
//                  one undo step) and on Match (its melody); files without chords or not MIDI
//  12. Relations   (Phase 6) the focus (the home tonic, a palette click, a timeline selection),
//                  the palette's tags and fading, Next ▸, Replace with; editor-relations
//  11. Drag MIDI   (Phase 7) the timeline's drag-out: everything or the selection, named after it,
//                  the render (Bass included) with section markers, Alt for chords only
//  16. next slot   (1.3) the timeline's next slot: where it sits, its suggestions, the wheel
//  17. guide       (1.5) the guide keyboard: off at first, the roles of the chord playing, else
//                  the focus; saved with the plug-in; editor-guide
//  18. two keys    (1.6) the palette's second band: the parallel mode, its cells (hear, focus,
//                  relations), another mode chosen, ◀ ▶ moving both, saved; editor-two-keys
//                  stepping through them, a double-click adding one (one undo step, the slot moving
//                  on), a drop on it, none on an empty timeline; the editor-next snapshot
//
//   ChordZimmerSnapshot <fixtures dir> <output dir> [--update | --no-pixels]
//   ChordZimmerSnapshot --bench [seconds]     (Tests/run_bench.sh: 8 instances, CPU per instance)
#include <juce_audio_processors/juce_audio_processors.h>
#include <AudioToolbox/AudioToolbox.h>
#include <CoreMIDI/CoreMIDI.h>
#include "../../Source/plugin/ChordZimmerProcessor.h"
#include "../../Source/ui/ChordZimmerEditor.h"
#include "../../Source/track/TrackEditor.h"
#include "../../Source/core/model/ChordSets.h"
#include <chrono>
#include <iostream>
#include <map>
#include <set>
#include <pthread.h>
#include <random>

using namespace chordzimmer;

// Every allocation the watched thread makes (malloc, realloc, new: libmalloc's logger hook sees
// them all). Only a pthread_t compare inside: the hook runs within malloc.
extern "C" void (*malloc_logger) (uint32_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uint32_t);

namespace
{
    std::atomic<pthread_t> allocWatched { nullptr };
    void* volatile allocSink = nullptr;
    std::atomic<int> allocCount { 0 };

    void allocLogger (uint32_t type, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uint32_t)
    {
        if ((type & 2) != 0 && allocWatched.load (std::memory_order_relaxed) == pthread_self())   // 2: an allocation
            allocCount.fetch_add (1, std::memory_order_relaxed);
    }

    struct AllocWatch
    {
        AllocWatch() { malloc_logger = allocLogger; allocWatched = pthread_self(); }
        ~AllocWatch() { allocWatched = nullptr; }
    };

    int failures = 0;
    bool comparePixels = true;

    // Records whether the processor told the host its non-parameter state changed.
    struct StateWatch : juce::AudioProcessorListener
    {
        bool changed = false;
        void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override {}
        void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails& d) override { changed |= d.nonParameterStateChanged; }
    };

    void check (bool ok, const juce::String& what)
    {
        std::cout << (ok ? "  PASS  " : "  FAIL  ") << what << std::endl;
        failures += ok ? 0 : 1;
    }

    void set (ChordZimmerProcessor& p, const juce::String& id, float plain)
    {
        auto* param = p.state.getParameter (id);
        jassert (param != nullptr);
        param->setValueNotifyingHost (param->convertTo0to1 (plain));
    }

    float get (ChordZimmerProcessor& p, const juce::String& id) { return p.state.getRawParameterValue (id)->load(); }

    // A block of the processor with these MIDI events at sample 0; returns its output.
    juce::MidiBuffer block (ChordZimmerProcessor& p, std::initializer_list<juce::MidiMessage> events = {})
    {
        juce::AudioBuffer<float> audio (2, 512);
        juce::MidiBuffer midi;
        for (const auto& e : events)
            midi.addEvent (e, 0);
        p.processBlock (audio, midi);
        return midi;
    }

    std::vector<int> noteOns (const juce::MidiBuffer& midi)
    {
        std::vector<int> n;
        for (const auto m : midi)
            if (m.getMessage().isNoteOn())
                n.push_back (m.getMessage().getNoteNumber());
        std::sort (n.begin(), n.end());
        return n;
    }

    int noteOffs (const juce::MidiBuffer& midi)
    {
        int n = 0;
        for (const auto m : midi)
            n += m.getMessage().isNoteOff() ? 1 : 0;
        return n;
    }

    void runTimers (int ms = 60) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

    // A mouse event on `c` at `at` (component coordinates).
    juce::MouseEvent mouse (juce::Component& c, juce::Point<float> at, juce::ModifierKeys mods = juce::ModifierKeys::leftButtonModifier,
                            int clicks = 1, juce::Point<float> downAt = { -1.0f, -1.0f })
    {
        auto source = juce::Desktop::getInstance().getMainMouseSource();
        const auto now = juce::Time::getCurrentTime();
        return juce::MouseEvent (source, at, mods, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, downAt.x < 0.0f ? at : downAt, now, clicks,
                                 downAt.x >= 0.0f && downAt != at);
    }

    // Press at `from`, drag through to `to` in steps, release there.
    void dragMouse (juce::Component& c, juce::Point<float> from, juce::Point<float> to, juce::ModifierKeys mods = juce::ModifierKeys::leftButtonModifier)
    {
        c.mouseDown (mouse (c, from, mods));
        for (int i = 1; i <= 8; ++i)
            c.mouseDrag (mouse (c, from + (to - from) * ((float) i / 8.0f), mods, 1, from));
        c.mouseUp (mouse (c, to, mods.withoutMouseButtons(), 1, from));
    }

    void click (juce::Component& c, juce::Point<float> at, juce::ModifierKeys mods = juce::ModifierKeys::leftButtonModifier)
    {
        c.mouseDown (mouse (c, at, mods));
        c.mouseUp (mouse (c, at, mods.withoutMouseButtons()));
    }

    juce::KeyPress key (int code, juce::ModifierKeys mods = {}, juce::juce_wchar ch = 0) { return juce::KeyPress (code, mods, ch); }
    const juce::ModifierKeys cmd { juce::ModifierKeys::commandModifier };

    // "Verse[C:4 Am:4] Chorus[F:2]": names in the home key, lengths in beats.
    juce::String layout (const ChordProgression& p, int key = 0, Scale scale = Scale::Major)
    {
        juce::StringArray parts;
        for (const auto& s : p.sections)
        {
            juce::StringArray chords;
            for (const auto& c : s.chords)
                chords.add (juce::String (timelineChordLabel (c, key, scale).name) + ":" + juce::String (c.beats()).trimCharactersAtEnd ("0").trimCharactersAtEnd ("."));
            parts.add (juce::String::fromUTF8 (s.name.c_str()) + "[" + chords.joinIntoString (" ") + "]");
        }
        return parts.joinIntoString (" ");
    }

    juce::String selText (const Selection& sel)
    {
        juce::StringArray s;
        for (int x : sel.sections)
            s.add ("S" + juce::String (x));
        for (auto c : sel.chords)
            s.add (juce::String (c.section) + "." + juce::String (c.index));
        return s.isEmpty() ? "-" : s.joinIntoString (" ");
    }

    // A section from numerals in C ("I vi IV:2 V:2"), through ChordSets' parser.
    ProgressionSection sectionOf (const char* name, const char* numerals, int colour)
    {
        Pattern pattern;
        std::string error;
        parseProgression (numerals, 0, pattern, error);
        auto p = progressionFromPattern (pattern, name);
        p.sections[0].colour = (uint8_t) colour;
        return p.sections[0];
    }

    ChordProgression song()
    {
        ChordProgression p;
        p.sections.push_back (sectionOf ("Verse", "I vi IV V", 0));
        p.sections.push_back (sectionOf ("Chorus", "IV V iii:2 vi:2 ii7:2 V7:2", 2));
        p.sections.push_back (sectionOf ("Bridge", "bVI bVII I:8", 3));
        return p;
    }

    // Fraction of pixels that differ by more than `tolerance` in any channel (1 if sizes differ).
    double difference (const juce::Image& a, const juce::Image& b, int tolerance)
    {
        if (a.getWidth() != b.getWidth() || a.getHeight() != b.getHeight())
            return 1.0;
        const juce::Image::BitmapData da (a, juce::Image::BitmapData::readOnly), db (b, juce::Image::BitmapData::readOnly);
        long differing = 0;
        for (int y = 0; y < a.getHeight(); ++y)
            for (int x = 0; x < a.getWidth(); ++x)
            {
                const auto ca = da.getPixelColour (x, y), cb = db.getPixelColour (x, y);
                const int d = juce::jmax (std::abs (ca.getRed() - cb.getRed()), std::abs (ca.getGreen() - cb.getGreen()),
                                          std::abs (ca.getBlue() - cb.getBlue()));
                differing += d > tolerance ? 1 : 0;
            }
        return (double) differing / ((double) a.getWidth() * a.getHeight());
    }

    void snapshotOf (juce::Component& editor, const juce::String& name, const juce::File& fixtures, const juce::File& out, bool update)
    {
        const auto image = editor.createComponentSnapshot (editor.getLocalBounds(), true, 1.0f);
        const auto write = [&image] (const juce::File& f)
        {
            f.deleteFile();
            juce::FileOutputStream s (f);
            juce::PNGImageFormat().writeImageToStream (image, s);
        };
        write (out.getChildFile (name + ".png"));

        const auto reference = fixtures.getChildFile (name + ".png");
        if (! comparePixels)
        {
            check (image.isValid() && image.getWidth() == editor.getWidth(), name + ": rendered (pixels not compared)");
            return;
        }
        if (update || ! reference.existsAsFile())
        {
            write (reference);
            check (true, name + ": reference written (" + reference.getFullPathName() + ")");
            return;
        }
        const double d = difference (image, juce::ImageFileFormat::loadFrom (reference), 24);
        check (d <= 0.005, name + ": " + juce::String (d * 100.0, 3) + "% of pixels differ from the reference");
    }

    void snapshot (ChordZimmerEditor& editor, const juce::String& name, const juce::File& fixtures, const juce::File& out, bool update,
                   std::function<void()> beforeRender = {})
    {
        editor.refreshNow();
        if (beforeRender)
            beforeRender();
        snapshotOf (editor, name, fixtures, out, update);
    }

    std::unique_ptr<ChordZimmerEditor> openEditor (ChordZimmerProcessor& p)
    {
        return std::unique_ptr<ChordZimmerEditor> (dynamic_cast<ChordZimmerEditor*> (p.createEditor()));
    }

    // Closes an editor as a host does: JUCE wants editorBeingDeleted() before the delete.
    template <class E>
    void closeEditor (juce::AudioProcessor& p, std::unique_ptr<E>& e)
    {
        p.editorBeingDeleted (e.get());
        e.reset();
    }

    // Not on screen: the test rig (Live's), Pattern (retired) and the import message (shown
    // after a .mid is dropped, not something to point at).
    bool exempt (const juce::String& id)
    {
        return id == params::testPattern || id == params::testWorkspace || id == params::pattern || id == "display.import";
    }
}

//==============================================================================
// 1-3: snapshots, reachability, the Info View.

static void testSnapshots (const juce::File& fixtures, const juce::File& out, bool update)
{
    std::cout << "== snapshots ==\n";
    auto p = std::make_unique<ChordZimmerProcessor>();
    p->prepareToPlay (48000.0, 512);
    block (*p);
    p->setProgression (song());
    auto editor = openEditor (*p);
    check (editor != nullptr, "the editor opens");
    editor->setSize (ChordZimmerEditor::defaultWidth, ChordZimmerEditor::defaultHeight);
    editor->showKeyboard (true);
    editor->refreshNow();
    editor->getTimeline().setSelection (Selection::section (1));

    // The playhead in the Verse's IV, as the processor would publish it while playing.
    const auto playing = [&]
    {
        p->playhead = 9.25;
        p->playingChord = 2;
    };
    playing();
    snapshot (*editor, "editor", fixtures, out, update, playing);
    editor->setSize (ChordZimmerEditor::minWidth, ChordZimmerEditor::minHeight);
    editor->showKeyboard (false);
    snapshot (*editor, "editor-small", fixtures, out, update, playing);
    editor->showKeyboard (true);
    editor->setSize (1200, 800);
    snapshot (*editor, "editor-large", fixtures, out, update, playing);
    editor->setSize (ChordZimmerEditor::defaultWidth, ChordZimmerEditor::defaultHeight);

    // Borrowing: a fifth down (F), Mixolydian.
    auto& nav = editor->getNavigator();
    nav.stepFifth (-1);
    nav.setMode (Scale::Mixolydian);
    p->playhead = -1.0;
    p->playingChord = -1;
    snapshot (*editor, "editor-borrowed", fixtures, out, update);
    nav.goHome();

    editor->showPerformance (true);
    snapshot (*editor, "editor-performance", fixtures, out, update);

    std::cout << "== every parameter reachable ==\n";
    juce::StringArray missing;
    int total = 0;
    for (auto* param : p->getParameters())
        if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (param))
        {
            ++total;
            if (editor->boundParameters().count (withId->paramID) == 0 && ! exempt (withId->paramID))
                missing.add (withId->paramID);
        }
    check (total == params::numParameters && missing.isEmpty(),
           juce::String (total) + " parameters, " + juce::String (missing.size()) + " without a control (the test rig is Live's; Pattern is retired)"
               + (missing.isEmpty() ? juce::String() : ": " + missing.joinIntoString (", ")));

    std::cout << "== Info View ==\n";
    {
        juce::StringArray noEntry, tooLong;
        for (auto* param : p->getParameters())
            if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (param))
                if (ui::InfoView::titleFor (withId->paramID).isEmpty() || ui::InfoView::textFor (withId->paramID).isEmpty())
                    noEntry.add (withId->paramID);
        for (const auto& k : ui::InfoView::keys())
            if (ui::InfoView::textFor (k).length() > 200 || ui::InfoView::titleFor (k).length() > 24)
                tooLong.add (k);
        check (noEntry.isEmpty(), "every parameter has an Info View entry" + (noEntry.isEmpty() ? juce::String() : ": none for " + noEntry.joinIntoString (", ")));
        check (tooLong.isEmpty(), "entries stay brief (titles at most 24 characters, text at most 200)"
                                      + (tooLong.isEmpty() ? juce::String() : ": " + tooLong.joinIntoString (", ")));

        // Everything in the table can be pointed at, with the popover open and closed, at the
        // default size and the smallest (keyboard hidden there).
        for (const bool small : { false, true })
        {
            editor->setSize (small ? ChordZimmerEditor::minWidth : ChordZimmerEditor::defaultWidth,
                             small ? ChordZimmerEditor::minHeight : ChordZimmerEditor::defaultHeight);
            editor->showKeyboard (! small);
            juce::StringArray found, unreachable;
            editor->getPalette().showRelations (true);   // (Next ▸ shows only then)
            editor->getPalette().setTwoKeys (true, secondScaleAuto);   // (and the second key's label)
            editor->getTimeline().setMelodyShown (true);               // (the melody lane and Drag melody)
            editor->resized();
            for (const int popover : { 0, 1, 2 })   // none, Performance, Match
            {
                editor->showPerformance (popover == 1);
                editor->showMatch (popover == 2);
                editor->refreshNow();
                for (int y = 0; y < editor->getHeight(); y += 2)
                    for (int x = 0; x < editor->getWidth(); x += 2)
                        found.addIfNotAlreadyThere (editor->infoKeyAt ({ x, y }));
            }
            for (const auto& k : ui::InfoView::keys())
                if (! found.contains (k) && ! exempt (k) && ! (small && k == "display.keyboard"))
                    unreachable.add (k);
            const auto strip = editor->infoView().getBounds();
            check (unreachable.isEmpty(), juce::String (small ? "smallest size" : "default size") + ": everything described can be pointed at ("
                                              + juce::String (found.size() - 1) + " keys)" + (unreachable.isEmpty() ? juce::String() : "; not: " + unreachable.joinIntoString (", ")));
            check (strip.getBottom() == editor->getHeight() - 10 && strip.getWidth() == editor->getWidth() - 24 && editor->infoKeyAt (strip.getCentre()).isEmpty(),
                   "the strip runs along the bottom and isn't itself something to point at");
        }
        editor->showPerformance (false);
        editor->showMatch (false);
        editor->getPalette().showRelations (false);
        editor->getPalette().setTwoKeys (false, secondScaleAuto);
        editor->getTimeline().setMelodyShown (false);
        editor->setSize (ChordZimmerEditor::defaultWidth, ChordZimmerEditor::defaultHeight);
        editor->showKeyboard (true);
        editor->refreshNow();

        // Pointing at a palette chord shows what it is; leaving the editor shows the hint.
        auto& palette = editor->getPalette();
        const ui::PalettePanel::CellRef v7 { 5, 4 };     // the "7" row, degree V: G7
        const auto at = palette.cellBounds (v7).getCentre();
        palette.mouseMove (mouse (palette, at));
        editor->showInfoAt (editor->getLocalPoint (&palette, at.toInt()));
        check (editor->infoView().shownKey() == "display.palette" && editor->infoView().shownText().startsWith ("G7 (V7): G B D F. In the home key."),
               "pointing at G7 in the palette names it, its numeral and notes (" + editor->infoView().shownText().substring (0, 40) + ")");
        snapshot (*editor, "editor-info", fixtures, out, update);
        palette.mouseExit (mouse (palette, { -5.0f, -5.0f }));
        const juce::MouseEvent away = mouse (*editor, { -5.0f, -5.0f });
        editor->mouseExit (away);
        check (editor->infoView().shownKey().isEmpty() && editor->infoView().shownText() == ui::InfoView::hint(), "leaving the editor shows the hint");
    }
    closeEditor (*p, editor);
}

//==============================================================================
// 4: the timeline's gestures.

static void testTimeline()
{
    std::cout << "== timeline gestures ==\n";
    auto p = std::make_unique<ChordZimmerProcessor>();
    p->prepareToPlay (48000.0, 512);
    auto editor = openEditor (*p);
    editor->setSize (ChordZimmerEditor::defaultWidth, ChordZimmerEditor::defaultHeight);
    editor->refreshNow();
    auto& t = editor->getTimeline();
    auto& palette = editor->getPalette();
    const auto cellAt = [&] (int variant, int degree) { return palette.cellBounds ({ variant, degree }).getCentre(); };
    const int triad = 3;
    const auto now = [&] { return layout (p->getProgression()); };

    // Double-clicks in the palette add at the marker, each after the last.
    for (int degree : { 0, 5, 3, 4 })
        palette.mouseDoubleClick (mouse (palette, cellAt (triad, degree), juce::ModifierKeys::leftButtonModifier, 2));
    editor->refreshNow();
    check (now() == "Section 1[C:4 Am:4 F:4 G:4]" && selText (t.selection()) == "0.3",
           "four double-clicks in the palette (I vi IV V): Section 1, each after the last, the last selected (" + now() + ")");
    check (p->undoState().canUndo && p->undoState().undoLabel == "Add chord", "each is an undo step (\"Add chord\")");

    // A palette chord dropped past the end: a new section.
    {
        ProgressionChord dm = progressionChordFromCell (*palette.cell ({ triad, 1 }));
        const juce::var desc = ui::TimelinePanel::chordDragDescription (dm);
        check (t.nextBounds().getX() == t.chordBounds ({ 0, 3 }).getRight(), "the next slot sits after G, at the marker");
        const auto end = t.nextBounds().getRight() + 40.0f;    // past the next slot (a drop on it lands at the marker)
        juce::DragAndDropTarget::SourceDetails details (desc, &palette, { (int) end, (int) t.chordArea().getCentreY() });
        check (t.isInterestedInDragSource (details), "the timeline takes a palette chord's drag");
        t.itemDragMove (details);
        t.itemDropped (details);
        check (now() == "Section 1[C:4 Am:4 F:4 G:4] Section 2[Dm:4]", "Dm dropped on empty space: Section 2 (" + now() + ")");
        juce::DragAndDropTarget::SourceDetails other (juce::var ("something else"), &palette, { 10, 10 });
        check (! t.isInterestedInDragSource (other), "other drags are refused");
    }

    // Drag G's right edge 2 beats right (snap 1/8): 6 beats.
    const float ppb = (float) t.pixelsPerBeat();
    auto g = t.chordBounds ({ 0, 3 });
    dragMouse (t, { g.getRight() - 1.0f, g.getCentreY() }, { g.getRight() - 1.0f + 2.0f * ppb + 3.0f, g.getCentreY() });
    check (now() == "Section 1[C:4 Am:4 F:4 G:6] Section 2[Dm:4]" && p->undoState().undoLabel == "Resize chord",
           "G's right edge dragged 2 beats: 6 beats, one undo step (" + now() + ")");

    // Section 1's tab edge dragged to half its length: every chord halves.
    auto tab = t.tabBounds (0);
    dragMouse (t, { tab.getRight() - 1.0f, tab.getCentreY() }, { tab.getX() + tab.getWidth() * 0.5f, tab.getCentreY() });
    check (now() == "Section 1[C:2 Am:2 F:2 G:3] Section 2[Dm:4]" && p->undoState().undoLabel == "Resize section",
           "Section 1's edge dragged to half: its chords scale (" + now() + ")");
    editor->keyPressed (key ('z', cmd, 'z'));
    check (now() == "Section 1[C:4 Am:4 F:4 G:6] Section 2[Dm:4]", "Cmd-Z undoes it");
    editor->keyPressed (key ('z', cmd.withFlags (juce::ModifierKeys::shiftModifier), 'Z'));
    check (now() == "Section 1[C:2 Am:2 F:2 G:3] Section 2[Dm:4]", "Shift-Cmd-Z redoes it");

    // Drag Am into Section 2, after Dm (with nothing selected first: a drag moves the whole
    // selection, and the edge drag selected Section 1).
    t.setSelection ({});
    auto am = t.chordBounds ({ 0, 1 });
    auto dm = t.chordBounds ({ 1, 0 });
    dragMouse (t, am.getCentre(), { dm.getRight() - 3.0f, dm.getCentreY() });
    check (now() == "Section 1[C:2 F:2 G:3] Section 2[Dm:4 Am:2]" && selText (t.selection()) == "1.1" && p->undoState().undoLabel == "Move",
           "Am dragged onto Dm's second half: moved after it, still selected (" + now() + ")");
    check (selText (p->getLoopSelection()) == "1.1", "the loop region follows the selection");

    // Alt-drag Section 1's tab past the end: a copy last.
    tab = t.tabBounds (0);
    const juce::ModifierKeys alt (juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::altModifier);
    dragMouse (t, tab.getCentre(), { t.nextBounds().getRight() + 30.0f, tab.getCentreY() }, alt);   // past the next slot
    check (now() == "Section 1[C:2 F:2 G:3] Section 2[Dm:4 Am:2] Section 1[C:2 F:2 G:3]" && selText (t.selection()) == "S2"
               && p->undoState().undoLabel == "Duplicate",
           "Alt-drag Section 1's tab to the end: a copy there, selected (" + now() + ")");

    // Clicks: one chord, Shift adds, a click on empty space clears and sets the marker.
    click (t, t.chordBounds ({ 0, 1 }).getCentre());
    click (t, t.chordBounds ({ 1, 0 }).getCentre(), juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::shiftModifier));
    check (selText (t.selection()) == "0.1 1.0" && selText (p->getLoopSelection()) == "0.1 1.0", "click F, Shift-click Dm: both, the loop region too");
    editor->refreshNow();
    check (editor->getTransport().now.getName() == "F" && editor->getTransport().now.getNumeral() == "IV", "the transport shows the selected chord: F, IV");

    // Cmd-C, a click in the gap after Section 1 (the marker), Cmd-V: a new section there.
    editor->keyPressed (key ('c', cmd, 'c'));
    const auto gapX = (t.tabBounds (0).getRight() + t.tabBounds (1).getX()) * 0.5f;
    click (t, { gapX, t.chordBounds ({ 0, 0 }).getCentreY() });
    check (t.selection().empty() && t.marker() == InsertPoint::newSection (1), "a click in a gap: nothing selected, the marker between the sections");
    editor->keyPressed (key ('v', cmd, 'v'));
    check (now() == "Section 1[C:2 F:2 G:3] Section 1[F:2] Section 2[Dm:4] Section 2[Dm:4 Am:2] Section 1[C:2 F:2 G:3]"
               && p->undoState().undoLabel == "Paste",
           "Cmd-V pastes at the marker, not the end: a section per part (" + now() + ")");

    // Delete, Cmd-D, the arrows.
    t.setSelection (Selection::section (1));
    editor->keyPressed (key (juce::KeyPress::deleteKey));
    editor->keyPressed (key (juce::KeyPress::rightKey));
    check (now() == "Section 1[C:2 F:2 G:3] Section 2[Dm:4] Section 2[Dm:4 Am:2] Section 1[C:2 F:2 G:3]" && selText (t.selection()) == "0.0",
           "Delete removes the selected section; Right from nothing selects the first chord (" + now() + ")");
    t.setSelection (Selection::chord (2, 1));
    editor->keyPressed (key ('d', cmd, 'd'));
    check (now() == "Section 1[C:2 F:2 G:3] Section 2[Dm:4] Section 2[Dm:4 Am:2 Am:2] Section 1[C:2 F:2 G:3]" && selText (t.selection()) == "2.2",
           "Cmd-D duplicates Am in place, the copy selected (" + now() + ")");
    editor->keyPressed (key (juce::KeyPress::leftKey));
    editor->keyPressed (key (juce::KeyPress::leftKey));
    check (selText (t.selection()) == "2.0", "Left Left steps back two chords");

    // The menus' actions.
    check (t.setInversion ({ 0, 0 }, 1) && t.setOctave ({ 0, 0 }, -1) && t.setBass ({ 0, 1 }, 9) && t.renameSection (0, "Intro") && t.setSectionColour (0, 5),
           "inversion, octave, bass, rename and colour each change the progression");
    const auto edited = p->getProgression();
    check (edited.sections[0].name == "Intro" && edited.sections[0].colour == 5 && edited.sections[0].chords[0].inversion == 1
               && edited.sections[0].chords[0].octave == -1 && edited.sections[0].chords[1].bass == 9 && layout (edited).startsWith ("Intro[C/E:2 F/A:2"),
           "and they show: " + layout (edited).substring (0, 30));
    t.mouseDoubleClick (mouse (t, t.tabBounds (1).getCentre(), juce::ModifierKeys::leftButtonModifier, 2));
    check (t.isRenaming(), "double-clicking a tab starts renaming it");

    // Space and L toggle Play and Loop.
    const bool loopWas = get (*p, params::loop) > 0.5f;
    editor->keyPressed (key (juce::KeyPress::spaceKey, {}, ' '));
    editor->keyPressed (key ('L', {}, 'l'));
    check (get (*p, params::play) > 0.5f && (get (*p, params::loop) > 0.5f) != loopWas, "Space turns Play on; L toggles Loop");
    set (*p, params::play, 0.0f);

    // Snap: the transport's menu sets the timeline's, and it's saved.
    editor->getTransport().snap.setSelectedId ((int) Snap::Bar + 1, juce::sendNotificationSync);
    check (t.getSnap() == Snap::Bar && (int) p->uiState.getProperty ("snap", -1) == (int) Snap::Bar, "Snap Bar: the timeline snaps to bars; saved in the UI state");

    // Undo all the way back, then redo all.
    int undos = 0;
    while (p->undoProgression())
        ++undos;
    editor->refreshNow();
    check (p->getProgression().empty() && t.progression().empty() && undos == 17 && ! p->undoState().canUndo,
           "every edit was one undo step: " + juce::String (undos) + " undo back to empty");
    int redos = 0;
    while (p->redoProgression())
        ++redos;
    editor->refreshNow();
    check (redos == undos && layout (p->getProgression()) == layout (edited) && t.progression() == p->getProgression(), "and redo all the way forward again");
    closeEditor (*p, editor);
}

//==============================================================================
// 5: the palette and the navigator.

static void testPalette()
{
    std::cout << "== palette and navigator ==\n";
    auto p = std::make_unique<ChordZimmerProcessor>();
    p->prepareToPlay (48000.0, 512);
    block (*p);
    auto editor = openEditor (*p);
    editor->setSize (ChordZimmerEditor::defaultWidth, ChordZimmerEditor::defaultHeight);
    editor->refreshNow();
    auto& palette = editor->getPalette();
    auto& nav = editor->getNavigator();

    // A click sounds the cell (ii, Dm: D3 F3 A3) until let go.
    const ui::PalettePanel::CellRef dm { 3, 1 };
    const auto at = palette.cellBounds (dm).getCentre();
    check (palette.firstRow() == 2 && palette.cellAt (at) == dm, "the triads are in view at first; the cell under the mouse is ii");
    palette.mouseDown (mouse (palette, at));
    const auto on = noteOns (block (*p));
    palette.mouseUp (mouse (palette, at, {}));
    const auto off = block (*p);
    check (on == std::vector<int> { 50, 53, 57 } && noteOffs (off) == 3, "clicking ii sounds D F A (50 53 57) and letting go ends it");
    check (p->getProgression().empty(), "a click adds nothing");

    // Scrolling: up to the extended tiers and back.
    palette.scrollRows (+20);
    check (palette.firstRow() == numTierVariants - palette.visibleRows(), "scrolled to the top, the Altered tier shows");
    palette.scrollRows (-20);
    check (palette.firstRow() == 0, "and to the bottom, power chords and sus");
    palette.showRow (3);

    // The navigator.
    const auto ctx = [&] { return palette.getGrid().context; };
    nav.down.onClick();
    check (ctx().paletteKey == 5 && ctx().paletteScale == Scale::Major && ctx().homeKey == 0 && palette.getGrid().columns[3].numeral == "bVII",
           "Fifth down: the palette is F major; its fourth column reads bVII from C");
    check (! palette.getGrid().rows[3].cells[3].inKey && palette.getGrid().rows[3].cells[0].inKey, "Bb is hollow (out of C), F filled");
    check ((int) p->uiState.getProperty ("paletteFifths", 0) == -1, "the palette position is saved in the UI state");
    nav.mode.setSelectedId ((int) Scale::Dorian + 1, juce::sendNotificationSync);
    check (ctx().paletteKey == 5 && ctx().paletteScale == Scale::Dorian && (int) p->uiState.getProperty ("paletteScale", -1) == (int) Scale::Dorian,
           "mode menu Dorian: F Dorian, saved");
    nav.home.onClick();
    check (ctx().paletteKey == 0 && ctx().paletteScale == Scale::Major, "Home: back to C major");
    nav.up.onClick();
    nav.up.onClick();
    check (ctx().paletteKey == 2 && editor->getNavigatorState().distance() == 2, "Fifth up twice: D, two fifths up");
    nav.dial.onPick (10);
    check (ctx().paletteKey == 10 && editor->getNavigatorState().distance() == -2, "the dial's Bb: two fifths down");

    // Key carries an away palette along (it keeps its distance).
    set (*p, params::key, 2.0f);
    editor->refreshNow();
    check (ctx().homeKey == 2 && ctx().paletteKey == 0, "Key D: home is D, the palette two fifths down, C");
    nav.home.onClick();
    set (*p, params::key, 7.0f);
    set (*p, params::scale, (float) (int) Scale::NaturalMinor);
    editor->refreshNow();
    check (ctx().homeKey == 7 && ctx().paletteKey == 7 && ctx().paletteScale == Scale::NaturalMinor, "a palette at home follows Key and Scale (G minor)");

    // A new editor opens where the palette was left.
    nav.up.onClick();
    closeEditor (*p, editor);
    editor = openEditor (*p);
    check (editor->getPalette().getGrid().context.paletteKey == 2 && editor->getNavigatorState().distance() == 1, "a reopened editor keeps the palette's position");
    closeEditor (*p, editor);
}

//==============================================================================
// 6, 7: undo history and state.

static void testUndoAndState()
{
    std::cout << "== undo history ==\n";
    auto p = std::make_unique<ChordZimmerProcessor>();
    p->setProgression (song());
    check (! p->undoState().canUndo, "a loaded progression has no history");
    check (p->editProgression ("Rename", [] (ChordProgression& q) { return q.renameSection (0, "Intro"); }) && p->undoState().undoLabel == "Rename",
           "an edit is an undo step");
    check (! p->editProgression ("Nothing", [] (ChordProgression& q) { return q.renameSection (0, "Intro"); }) && p->undoState().undoLabel == "Rename",
           "an edit that changes nothing isn't");
    const uint32_t v = p->progressionVersion();
    check (p->undoProgression() && p->getProgression() == song() && p->progressionVersion() == v + 1 && p->undoState().canRedo, "undo goes back; the version moves on");
    p->redoProgression();

    juce::MemoryBlock saved;
    p->uiState.setProperty ("paletteFifths", 3, nullptr);
    p->uiState.setProperty ("zoom", 40.0, nullptr);
    p->getStateInformation (saved);
    auto restored = std::make_unique<ChordZimmerProcessor>();
    restored->editProgression ("Something", [] (ChordProgression& q) { return q.insertChord (InsertPoint::newSection (0), song().sections[0].chords[0]); });
    StateWatch watch;
    restored->addListener (&watch);
    restored->setStateInformation (saved.getData(), (int) saved.getSize());
    for (int i = 0; i < 5; ++i)
        runTimers (20);
    restored->removeListener (&watch);
    check (restored->getProgression() == p->getProgression() && ! restored->undoState().canUndo && ! restored->undoState().canRedo,
           "a restore brings the progression back and resets the history");
    check (! watch.changed, "a restore doesn't report a change (the set isn't marked as edited when it opens)");
    check ((int) restored->uiState.getProperty ("paletteFifths", 0) == 3 && (double) restored->uiState.getProperty ("zoom", 0.0) == 40.0,
           "the UI's preferences restore (palette position, zoom)");
    int differing = 0;
    for (auto* param : p->getParameters())
        if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (param))
            differing += get (*p, withId->paramID) != get (*restored, withId->paramID) ? 1 : 0;
    check (differing == 0, "every parameter restores (" + juce::String (differing) + " differ)");

    // Presets: one with a progression resets the history; one without keeps it.
    restored->editProgression ("Rename", [] (ChordProgression& q) { return q.renameSection (0, "A"); });
    auto preset = restored->presetState();
    preset.removeChild (preset.getChildWithName ("PROGRESSION"), nullptr);
    restored->applyPreset (preset, "User", "No progression");
    check (restored->undoState().canUndo && restored->getProgression().sections[0].name == "A", "a preset without a progression keeps it and its history");
    restored->applyPreset (p->presetState(), "User", "With one");
    check (! restored->undoState().canUndo && restored->getProgression() == p->getProgression(), "a preset with one loads it and resets the history");

    std::cout << "== editor size ==\n";
    auto sized = std::make_unique<ChordZimmerProcessor>();
    StateWatch openWatch;
    sized->addListener (&openWatch);
    auto first = openEditor (*sized);
    sized->removeListener (&openWatch);
    check (first->getWidth() == ChordZimmerEditor::defaultWidth && first->getHeight() == ChordZimmerEditor::defaultHeight && ! openWatch.changed,
           "a new instance's editor opens at the default size (1000 x 640) and doesn't report a change");
    first->setSize (1111, 777);
    closeEditor (*sized, first);
    juce::MemoryBlock state;
    sized->getStateInformation (state);
    auto reopened = std::make_unique<ChordZimmerProcessor>();
    reopened->setStateInformation (state.getData(), (int) state.getSize());
    auto second = openEditor (*reopened);
    check (second->getWidth() == 1111 && second->getHeight() == 777, "after a save and restore the editor opens at the saved size (1111 x 777)");
    closeEditor (*reopened, second);
}

//==============================================================================
// 8: Detect writes into the timeline.

namespace
{
    struct PlayHead : juce::AudioPlayHead
    {
        bool playing = true, looping = false;
        double ppq = 0.0, bpm = 120.0, loopStart = 0.0, loopEnd = 8.0;
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            info.setIsPlaying (playing);
            info.setIsLooping (looping);
            info.setLoopPoints (juce::AudioPlayHead::LoopPoints { loopStart, loopEnd });
            info.setPpqPosition (ppq);
            info.setBpm (bpm);
            info.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
            info.setPpqPositionOfLastBarStart (std::floor (ppq / 4.0) * 4.0);
            return info;
        }
        void advance (int samples, double rate)
        {
            if (! playing)
                return;
            ppq += samples * bpm / (60.0 * rate);
            if (looping && ppq >= loopEnd)
                ppq = loopStart + (ppq - loopEnd);
        }
    };
}

static void testDetect()
{
    std::cout << "== Detect into the timeline ==\n";
    auto p = std::make_unique<ChordZimmerProcessor>();
    p->prepareToPlay (48000.0, 512);
    p->setProgression (song());
    PlayHead head;
    p->setPlayHead (&head);
    set (*p, params::detect, (float) (int) params::DetectMode::Capture);
    const std::vector<std::vector<int>> chords { { 60, 64, 67 }, { 55, 59, 62 }, { 57, 60, 64 }, { 53, 57, 60 } };
    const double spb = 48000.0 * 60.0 / head.bpm;
    juce::AudioBuffer<float> audio (2, 512);
    juce::MidiBuffer midi;
    for (int b = 0; b < (int) (chords.size() * 4.0 * spb / 512.0) + 8; ++b)
    {
        midi.clear();
        const double start = head.ppq, end = head.ppq + 512 / spb;
        for (size_t c = 0; c < chords.size(); ++c)
            for (int note : chords[c])
            {
                const double on = (double) c * 4.0, off = on + 3.5;
                if (on >= start && on < end)
                    midi.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 90), (int) ((on - start) * spb));
                if (off >= start && off < end)
                    midi.addEvent (juce::MidiMessage::noteOff (1, note), (int) ((off - start) * spb));
            }
        p->processBlock (audio, midi);
        head.advance (512, 48000.0);
    }
    runTimers (50);
    const bool applied = p->applyDetect();
    const auto prog = p->getProgression();
    check (applied && prog.numSections() == 4 && prog.sections[3].name == "Detected" && layout (prog).endsWith ("Detected[C:4 G:4 Am:4 F:4]"),
           "Use result: the chords heard go on the end as \"Detected\" (" + layout (prog).fromLastOccurrenceOf ("] ", false, false) + ")");
    check (p->undoState().undoLabel == "Detect" && get (*p, params::detect) < 0.5f && p->undoProgression() && p->getProgression() == song(),
           "one undo step (\"Detect\"), and Detect is Off again");
    p->setPlayHead (nullptr);
}

//==============================================================================
// 9: no allocation while the timeline plays and the editor edits it.

static void testRealTime()
{
    std::cout << "== real time ==\n";
    auto p = std::make_unique<ChordZimmerProcessor>();
    p->prepareToPlay (48000.0, 512);
    auto editor = openEditor (*p);
    editor->setSize (ChordZimmerEditor::defaultWidth, ChordZimmerEditor::defaultHeight);
    p->setProgression (song());
    editor->refreshNow();
    set (*p, params::syncMode, 1.0f);   // Preview: its own clock, no host transport
    set (*p, params::play, 1.0f);
    auto& t = editor->getTimeline();
    juce::AudioBuffer<float> audio (2, 512);
    juce::MidiBuffer midi;
    midi.ensureSize (1 << 16);
    int allocations = 0, ons = 0;
    for (int b = 0; b < 600; ++b)
    {
        if (b % 40 == 20)
        {
            // An edit from the editor between blocks: alternately a resize and its undo, a move.
            if ((b / 40) % 3 == 0)
                t.setInversion ({ 0, b % 4 }, (b / 40) % 3);
            else if ((b / 40) % 3 == 1)
                p->undoProgression();
            else
                t.setSelection (Selection::chord (1, (b / 40) % 4));
            editor->refreshNow();
        }
        midi.clear();
        const auto before = allocCount.load();
        {
            AllocWatch watch;
            p->processBlock (audio, midi);
        }
        allocations += allocCount.load() - before;
        for (const auto m : midi)
            ons += m.getMessage().isNoteOn() ? 1 : 0;
    }
    editor->refreshNow();
    check (ons > 20 && allocations == 0, juce::String (ons) + " notes played over 600 blocks with edits between them; "
                                             + juce::String (allocations) + " allocations in processBlock");
    check (p->playhead.load() > 0.0 && editor->getTransport().now.getName().isNotEmpty(), "the transport shows the chord playing ("
                                             + editor->getTransport().now.getName() + ")");
    set (*p, params::play, 0.0f);
    closeEditor (*p, editor);
}

//==============================================================================
// 10: Match and Chord-from-notes (Phase 5).

static void testMatch (const juce::File& fixtures, const juce::File& out, bool update)
{
    std::cout << "== Match ==\n";
    auto p = std::make_unique<ChordZimmerProcessor>();
    p->prepareToPlay (48000.0, 512);
    block (*p);
    p->setProgression (song());
    auto editor = openEditor (*p);
    editor->setSize (ChordZimmerEditor::defaultWidth, ChordZimmerEditor::defaultHeight);
    editor->showKeyboard (true);
    editor->refreshNow();
    auto& match = editor->getMatch();
    auto& palette = editor->getPalette();

    editor->showMatch (true);
    check (editor->matchShown() && ! editor->performanceShown(), "Match opens its popover");
    editor->showPerformance (true);
    check (! editor->matchShown() && editor->performanceShown(), "Performance closes it: one popover at a time");
    editor->showMatch (true);

    // Listen: G B D F, a beat each (120 BPM, no host: the engine's own clock), through processBlock.
    set (*p, params::listen, 1.0f);
    block (*p);
    const int notes[] = { 67, 71, 74, 77 };
    const int blocksPerBeat = 47;          // 24000 samples / 512
    std::vector<int> passed;
    int allocations = 0;
    juce::AudioBuffer<float> audio (2, 512);
    juce::MidiBuffer midi;
    midi.ensureSize (4096);
    for (int i = 0; i < 4; ++i)
        for (int b = 0; b < blocksPerBeat; ++b)
        {
            midi.clear();
            if (b == 0)
                midi.addEvent (juce::MidiMessage::noteOn (1, notes[i], (juce::uint8) 90), 0);
            if (b == blocksPerBeat - 4)
                midi.addEvent (juce::MidiMessage::noteOff (1, notes[i]), 0);
            const auto before = allocCount.load();
            {
                AllocWatch watch;
                p->processBlock (audio, midi);
            }
            allocations += allocCount.load() - before;
            for (const auto m : midi)
                if (m.getMessage().isNoteOn())
                    passed.push_back (m.getMessage().getNoteNumber());
        }
    editor->refreshNow();
    check (passed == std::vector<int> { 67, 71, 74, 77 } && allocations == 0, "Listen: the melody passes through, no chords, no allocation in processBlock");
    const auto& ms = match.getMatches();
    check (! ms.empty() && ms.front().cell.name == "G7" && ms.front().rank == 1, "the best match is G7 (" + juce::String (ms.empty() ? "-" : ms.front().cell.name) + ")");
    check (palette.matchShown() && palette.matchRank (5, 4) == 1, "the palette shows rank 1 on G7 (the 7 row, V)");
    check (match.noteSet().weight[7] > 0.8 && match.noteSet().weight[7] < 1.0 && match.noteSet().bass == 7, "the notes heard: about 0.9 beats each, G the bass");
    check (match.fromNotesName().startsWith ("G7"), "Chord from notes: G7 (" + match.fromNotesName() + ")");
    snapshot (*editor, "editor-match", fixtures, out, update);

    // Add puts it in at the marker; Set replaces the selected chord.
    auto& t = editor->getTimeline();
    t.setSelection (Selection::chord (0, 1));
    editor->refreshNow();
    check (match.set.isEnabled(), "with a chord selected, Set is enabled");
    match.set.onClick();
    check (layout (p->getProgression()).startsWith ("Verse[C:4 G7:4 F:4") && p->undoState().undoLabel == "Set chord",
           "Set replaces the Verse's Am with G7, keeping its length (" + layout (p->getProgression()).substring (0, 24) + ")");
    match.add.onClick();
    check (layout (p->getProgression()).startsWith ("Verse[C:4 G7:4 G7:4 F:4") && p->undoState().undoLabel == "Add chord", "Add puts another after it, at the marker");

    // The picker: picked notes win over heard ones.
    match.picker.setPicked ((1u << 2) | (1u << 5) | (1u << 9));    // D F A
    editor->refreshNow();
    check (! match.getMatches().empty() && match.getMatches().front().cell.name == "Dm" && match.fromNotesName().startsWith ("Dm"),
           "picking D F A: Dm, and Chord from notes is Dm");
    match.root.setSelectedId (5 + 2, juce::sendNotificationSync);   // F
    check (match.fromNotesChord().root() == 5, "a root of F builds it on F (" + match.fromNotesName() + ")");
    match.root.setSelectedId (1, juce::sendNotificationSync);
    match.picker.setPicked ((1u << 10) | (1u << 2) | (1u << 5));   // Bb D F
    editor->refreshNow();
    const auto narrow = match.getMatches().front().cell.name;
    match.wide.setToggleState (true, juce::sendNotificationSync);
    match.wide.onClick();
    check (match.getMatches().front().cell.name == "Bb" && match.getMatches().front().fifths == -1 && narrow != "Bb",
           "Bb D F: with ±2 fifths, Bb from the F palette (" + narrow + " without)");

    // Clear forgets both.
    match.clear.onClick();
    block (*p);
    editor->refreshNow();
    check (match.noteSet().empty() && match.getMatches().empty() && ! palette.matchShown(), "Clear: no notes, no matches, the palette unfaded");

    // Listen is saved with the state (a restore sets it back, as pluginval checks), not in presets.
    juce::MemoryBlock state;
    p->getStateInformation (state);
    auto restored = std::make_unique<ChordZimmerProcessor>();
    set (*restored, params::listen, 0.0f);
    restored->setStateInformation (state.getData(), (int) state.getSize());
    auto other = std::make_unique<ChordZimmerProcessor>();
    set (*p, params::listen, 0.0f);
    juce::MemoryBlock off;
    p->getStateInformation (off);
    set (*other, params::listen, 1.0f);
    other->setStateInformation (off.getData(), (int) off.getSize());
    check (get (*restored, params::listen) > 0.5f && get (*other, params::listen) < 0.5f && ! params::isPresetParameter (params::listen),
           "Listen restores with the state, on or off; it isn't in presets");
    set (*p, params::listen, 0.0f);
    editor->showMatch (false);
    check (! palette.matchShown(), "closing Match unfades the palette");
    closeEditor (*p, editor);
}

//==============================================================================
// 11: the selection's drag-out (Phase 7, PLAN.md §3.7).

static void testDragOut()
{
    std::cout << "== Drag MIDI ==\n";
    auto p = std::make_unique<ChordZimmerProcessor>();
    p->prepareToPlay (48000.0, 512);
    block (*p);
    auto editor = openEditor (*p);
    editor->setSize (ChordZimmerEditor::defaultWidth, ChordZimmerEditor::defaultHeight);
    editor->refreshNow();
    auto& t = editor->getTimeline();
    auto& handle = t.dragHandle;
    juce::String error;
    check (! handle.writeFile (false, error).existsAsFile() && error.isNotEmpty(), "an empty timeline: nothing to drag (" + error + ")");

    p->setProgression (song());
    set (*p, params::bass, (float) (int) BassMode::Root);
    editor->refreshNow();
    check (handle.getLabel() == "Drag MIDI: all, 12 bars", "nothing selected: all of it (" + handle.getLabel() + ")");
    const auto readBack = [] (const juce::File& f, MidiSong& song)
    {
        juce::MemoryBlock data;
        std::string why;
        return f.loadFileAsData (data) && readMidiFile ((const uint8_t*) data.getData(), data.getSize(), song, why);
    };
    MidiSong all;
    const auto allFile = handle.writeFile (false, error);
    const auto expected = renderSelection (p->getProgression(), {}, p->currentSettings(), 120.0);
    check (allFile.getFileName() == "Verse-Chorus-Bridge_C.mid" && readBack (allFile, all) && all.notes.size() == expected.notes.size()
               && all.markers == expected.markers && all.markers.size() == 3 && all.name == "Verse-Chorus-Bridge_C",
           "it writes Verse-Chorus-Bridge_C.mid: the render, with Bass, and three markers (" + juce::String ((int) all.notes.size()) + " notes)");

    t.setSelection (Selection::section (1));
    editor->refreshNow();
    MidiSong chorus;
    const auto chorusFile = handle.writeFile (false, error);
    const auto chorusExpected = renderSelection (p->getProgression(), Selection::section (1), p->currentSettings(), 120.0);
    bool same = readBack (chorusFile, chorus) && chorus.notes.size() == chorusExpected.notes.size();
    for (size_t i = 0; same && i < chorus.notes.size(); ++i)
        same = chorus.notes[i].start == chorusExpected.notes[i].start && chorus.notes[i].end == chorusExpected.notes[i].end
            && chorus.notes[i].pitch == chorusExpected.notes[i].pitch;
    check (handle.getLabel() == "Drag MIDI: Chorus, 4 bars" && chorusFile.getFileName() == "Chorus_C.mid" && same
               && chorus.markers == std::vector<MidiMarker> { { 0, "Chorus" } },
           "the Chorus selected: Chorus_C.mid, its notes exactly, one marker (" + handle.getLabel() + ")");
    t.setSelection (Selection::chord (2, 1));
    editor->refreshNow();
    check (handle.getLabel().startsWith ("Drag MIDI: Bb") && handle.writeFile (true, error).getFileName() == "Bb_C chords.mid",
           "one chord: named after it; with Alt, \"chords\" (" + handle.getLabel() + ")");
    const auto at = editor->getLocalPoint (&handle, handle.getLocalBounds().getCentre());
    editor->showInfoAt (at);
    check (editor->infoView().shownKey() == "ui.dragSelection" && editor->infoView().shownText().startsWith ("Drag into a track: the selection (Bb)"),
           "pointing at it says what it holds (" + editor->infoView().shownText().substring (0, 40) + ")");
    closeEditor (*p, editor);
}

//==============================================================================
// 12: Chord Relations (Phase 6, PLAN.md §3.5).

static void testRelations (const juce::File& fixtures, const juce::File& out, bool update)
{
    std::cout << "== Chord Relations ==\n";
    auto p = std::make_unique<ChordZimmerProcessor>();
    p->prepareToPlay (48000.0, 512);
    block (*p);
    p->setProgression (song());
    auto editor = openEditor (*p);
    editor->setSize (ChordZimmerEditor::defaultWidth, ChordZimmerEditor::defaultHeight);
    editor->showKeyboard (true);
    editor->refreshNow();
    auto& palette = editor->getPalette();
    auto& t = editor->getTimeline();
    const auto nextNames = [&]
    {
        juce::StringArray n;
        for (const auto& c : palette.next.getChords())
            n.add (juce::String::fromUTF8 (c.name.c_str()));
        return n.joinIntoString (" ");
    };

    palette.relationsButton.setToggleState (true, juce::sendNotificationSync);
    palette.relationsButton.onClick();
    check (palette.relationsShown() && palette.next.isVisible(), "the Relations toggle shows them, and Next");
    check (palette.getFocus().root == 0 && palette.relationOf (3, 3).label == "IV" && palette.relationOf (3, 4).label == "V"
               && palette.relationOf (3, 5).label == "rel" && nextNames() == "F G7 Am Dm Em",
           "with nothing chosen the focus is the home tonic, C: F IV, G V, Am rel; Next F G7 Am Dm Em");

    // A click on a palette cell (Am) makes it the focus.
    const ui::PalettePanel::CellRef am { 3, 5 };
    const auto at = palette.cellBounds (am).getCentre();
    palette.mouseDown (mouse (palette, at));
    palette.mouseUp (mouse (palette, at, {}));
    editor->refreshNow();
    check (palette.getFocus().root == 9 && palette.relationOf (3, 0).label == "rel" && palette.relationOf (3, 1).label == "iv/vi"
               && palette.relationOf (3, 0).common == 2 && palette.relationOf (3, 0).distance == 2 && nextNames() == "Dm F G7 Em C",
           "clicking Am: C rel (2 in common, 2 apart), Dm iv/vi; Next Dm F G7 Em C (" + nextNames() + ")");
    snapshot (*editor, "editor-relations", fixtures, out, update);

    // Why (1.10): pointing at a cell says why it is lit against the focus (Am), first, in the
    // Info View; a Next chip says why it is suggested. Relations off: the cell's notes alone.
    const auto pointAt = [&] (juce::Component& c, juce::Point<float> p)
    {
        c.mouseMove (mouse (c, p, {}));
        editor->mouseMove (mouse (*editor, editor->getLocalPoint (&c, p), {}));
        return editor->infoView().shownText();
    };
    const auto cText = pointAt (palette, palette.cellBounds ({ 3, 0 }).getCentre());
    check (cText.startsWith ("C is the relative major of Am: they share C and E, and the key signature. C (I): C E G.") && palette.getTooltip() == cText,
           "pointing at C: why first (" + cText.upToFirstOccurrenceOf (".", true, false) + ")");
    const auto dmText = pointAt (palette, palette.cellBounds ({ 3, 1 }).getCentre());
    check (dmText.startsWith (juce::String::fromUTF8 ("Dm is iv/vi, the minor subdominant of Am: its F falls a semitone to E.")),
           "pointing at Dm: iv/vi, its F to E (" + dmText.upToFirstOccurrenceOf (".", true, false) + ")");
    const auto chipText = pointAt (palette.next, palette.next.chipBounds (0).getCentre());
    check (chipText == juce::String::fromUTF8 ("vi \xe2\x86\x92 ii is a usual move in C major: the root falls a 5th, the strongest pull there is. "
                                               "Click to hear Dm, double-click to add it at the marker.")
               && editor->infoView().shownTitle() == "Next",
           "pointing at Next's Dm: why it follows Am");
    snapshot (*editor, "editor-why", fixtures, out, update);
    palette.setLens (RelationLens::Smooth);
    const auto smoothText = pointAt (palette, palette.cellBounds ({ 3, 0 }).getCentre() + juce::Point<float> (1.0f, 0.0f));
    check (smoothText.startsWith (juce::String::fromUTF8 ("C is Am\xe2\x80\x99s relative (R): only A moves down a tone to G.")),
           "Smooth: the voice that moves (" + smoothText.upToFirstOccurrenceOf (".", true, false) + ")");
    palette.setLens (RelationLens::Function);
    palette.showRelations (false);
    const auto offText = pointAt (palette, palette.cellBounds ({ 3, 0 }).getCentre());
    check (offText.startsWith ("C (I): C E G. In the home key.") && pointAt (palette, { 2.0f, 2.0f }) != offText,
           "Relations off: the cell's notes alone");
    palette.relationsButton.setToggleState (true, juce::sendNotificationSync);
    palette.relationsButton.onClick();
    palette.mouseExit (mouse (palette, { 0.0f, 0.0f }, {}));

    // Selecting a timeline chord (the Verse's G) makes it the focus.
    t.setSelection (Selection::chord (0, 3));
    editor->refreshNow();
    check (palette.getFocus().root == 7 && palette.relationOf (3, 0).label == "IV/V" && nextNames() == "C Am F Em Dm",
           "selecting the Verse's G: C is IV/V; Next C Am F Em Dm (" + nextNames() + ")");

    // Next ▸: a double-click adds it at the marker (after G).
    palette.next.mouseDoubleClick (mouse (palette.next, palette.next.chipBounds (0).getCentre(), juce::ModifierKeys::leftButtonModifier, 2));
    check (layout (p->getProgression()).startsWith ("Verse[C:4 Am:4 F:4 G:4 C:4]"), "double-clicking Next's C adds it after G");

    // Replace with ▸: the first replacement for the Verse's first C (a 3rd below: Am).
    const auto list = replacementsFor (*p->getProgression().chord ({ 0, 0 }), 0, Scale::Major);
    check (! list.empty() && t.replaceChordWith ({ 0, 0 }, list.front().chord) && layout (p->getProgression()).startsWith ("Verse[Am:4 Am:4")
               && p->undoState().undoLabel == "Replace chord",
           "Replace with ▸ (" + juce::String (list.empty() ? "" : list.front().reason) + "): the Verse's C becomes Am, one undo step");

    // Lenses (1.4): the lens button's menu sets the palette's lens, the timeline's Replace with ▸
    // follows it, and it's saved with the plug-in.
    check (palette.getLens() == RelationLens::Function && palette.lensButton.getButtonText().startsWith ("Function"), "the lens starts on Function");
    const auto cAt = palette.cellBounds ({ 3, 0 }).getCentre();
    palette.mouseDown (mouse (palette, cAt));
    palette.mouseUp (mouse (palette, cAt, {}));
    palette.setLens (RelationLens::Smooth);
    palette.onLens (RelationLens::Smooth);
    editor->refreshNow();
    check (palette.getFocus().root == 0 && palette.relationOf (3, 2).label == "L" && palette.relationOf (3, 5).label == "R"
               && ! palette.relationOf (3, 1).related() && nextNames() == "Em Am7 Fmaj7 G Dm7" && t.getRelationLens() == RelationLens::Smooth,
           "Smooth, focus C: Em L, Am R, Dm fades; Next Em Am7 Fmaj7 G Dm7; the timeline follows (" + nextNames() + ")");
    snapshot (*editor, "editor-relations-smooth", fixtures, out, update);
    palette.setLens (RelationLens::Bold);
    palette.onLens (RelationLens::Bold);
    editor->refreshNow();
    check (nextNames() == "Edim Fm Ab E Db" && (int) p->uiState.getProperty ("relationsLens", -1) == (int) RelationLens::Bold,
           "Bold, focus C: Next Edim Fm Ab E Db; saved (" + nextNames() + ")");
    closeEditor (*p, editor);
    editor = openEditor (*p);
    check (editor->getPalette().getLens() == RelationLens::Bold && editor->getPalette().lensButton.getButtonText().startsWith ("Bold")
               && editor->getTimeline().getRelationLens() == RelationLens::Bold,
           "reopened: Bold again, on the palette and the timeline");
    editor->getPalette().setLens (RelationLens::Function);
    editor->getPalette().onLens (RelationLens::Function);

    editor->getPalette().showRelations (false);
    check (! editor->getPalette().next.isVisible(), "toggled off: Next hides");
    closeEditor (*p, editor);
}

//==============================================================================
// 13: factory templates (Phase 8, PLAN.md §2).

static void testTemplates()
{
    std::cout << "== factory templates ==\n";
    auto p = std::make_unique<ChordZimmerProcessor>();
    const auto& all = factoryPresets();
    check (p->getNumPrograms() == 19 && all[11].name == "Four Chords" && all[18].name == "Dorian Vamp",
           "19 programs: Init and 0.0.1's ten keep their numbers, the 8 templates follow");
    struct Want { const char* name; const char* layout; int key; Scale scale; };
    const Want want[] = {
        { "Four Chords", "Verse[C:4 G:4 Am:4 F:4] Chorus[F:4 C:4 G:4 Am:4]", 0, Scale::Major },
        { "Minor Axis", "Verse[Am:4 F:4 C:4 G:4] Chorus[F:4 G:4 Am:8]", 9, Scale::NaturalMinor },
        { "Two-Five-One", "A[Cm7:4 F7:4 Bbmaj7:8] Turnaround[Dm7:2 G7:2 Cm7:2 F7:2]", 10, Scale::Major },
        { "Twelve-Bar Blues", "Blues[A7:16 D7:8 A7:8 E7:4 D7:4 A7:4 E7:4]", 9, Scale::Mixolydian },
        { "Andalusian Cadence", "Cadence[Dm:4 C:4 Bb:4 A:4]", 2, Scale::HarmonicMinor },
        { "Canon Ground", "Canon[D:2 A:2 Bm:2 F#m:2 G:2 D:2 G:2 A:2]", 2, Scale::Major },
        { "Fifties", "Verse[G:4 Em:4 C:4 D:4] Bridge[C:4 Cm:4 G:8]", 7, Scale::Major },
        { "Dorian Vamp", "Vamp[Dm7:8 G7:8]", 2, Scale::Dorian },
    };
    bool allOk = true;
    juce::String why;
    for (int i = 11; i < 19; ++i)
    {
        const auto& w = want[i - 11];
        p->setCurrentProgram (i);
        const auto got = layout (p->getProgression());
        const bool ok = all[(size_t) i].name == w.name && all[(size_t) i].category == "Templates" && got == w.layout
                     && (int) get (*p, params::key) == w.key && (int) get (*p, params::scale) == (int) w.scale && ! p->undoState().canUndo;
        if (! ok && why.isEmpty())
            why = juce::String (w.name) + ": " + got;
        allOk = allOk && ok;
    }
    check (allOk, "each template loads its key, scale and progression, the history starting afresh" + (why.isEmpty() ? juce::String() : " (" + why + ")"));
    const auto before = p->getProgression();
    p->setCurrentProgram (1);   // Pop Anthem: no progression
    check (p->getProgression() == before, "a preset without a progression leaves the timeline as it was");
}

//==============================================================================
// 14: hardening (Phase 8; ChordMonkey's Phase 8 checks, for ChordZimmer's timeline).

namespace
{
    // Every effect at once, the timeline playing in Sync and keys playing chords.
    void everythingOn (ChordZimmerProcessor& p)
    {
        p.setProgression (song());
        set (p, params::chordGroup, (float) (int) ChordGroup::Thirteenths);
        set (p, params::stack, (float) (int) StackMode::PlusOneAndTwo);
        set (p, params::velocity, (float) (int) VelocityCurve::House);
        set (p, params::hold, (float) (int) HoldMode::Bar);
        set (p, params::voiceLeading, 1.0f);
        set (p, params::voicing, (float) (int) VoicingMode::Wide);
        set (p, params::bass, (float) (int) BassMode::RootFifth);
        set (p, params::strum, (float) (int) StrumMode::Up);
        set (p, params::play, 1.0f);
    }

    // Parameters that aren't finite, or outside their range.
    int insaneParameters (ChordZimmerProcessor& p)
    {
        int n = 0;
        for (auto* param : p.getParameters())
            if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (param))
            {
                const float v = r->getValue();
                n += std::isfinite (v) && v >= 0.0f && v <= 1.0f ? 0 : 1;
            }
        return n;
    }

    // A key (C3) still plays a chord, and letting go ends it.
    bool playsAChord (ChordZimmerProcessor& p)
    {
        set (p, params::listen, 0.0f);
        set (p, params::analyse, 0.0f);
        set (p, params::detect, 0.0f);
        set (p, params::enable, 1.0f);
        const auto on = noteOns (block (p, { juce::MidiMessage::noteOn (1, 48, (juce::uint8) 100) }));
        block (p, { juce::MidiMessage::noteOff (1, 48) });
        block (p);
        return on.size() >= 3 && p.soundingNotes.load() == 0;
    }
}

static void testHardening()
{
    std::cout << "== hardening: no allocation on the audio thread ==\n";
    {
        const int before = allocCount.load();
        {
            AllocWatch watch;
            allocSink = new int (8);
            delete static_cast<int*> (allocSink);
            allocSink = std::malloc (1 << 20);
            std::free (allocSink);
        }
        check (allocCount.load() - before >= 2, "the malloc hook sees allocations (" + juce::String (allocCount.load() - before) + " counted)");
    }
    {
        // Two instances with everything on under a looping transport; between blocks (as the
        // host and the message thread would) parameters change, the transport stops, starts and
        // moves its loop, the timeline is edited, previews start, Listen turns on, bypass toggles.
        auto a = std::make_unique<ChordZimmerProcessor>();
        auto b = std::make_unique<ChordZimmerProcessor>();
        PlayHead head;
        head.looping = true;
        head.loopEnd = 16.0;
        for (auto* p : { a.get(), b.get() })
        {
            p->setPlayHead (&head);
            p->prepareToPlay (48000.0, 256);
            everythingOn (*p);
        }
        juce::AudioBuffer<float> audio (2, 256);
        juce::MidiBuffer midi;
        midi.ensureSize (1 << 16);
        std::mt19937 rng (8);
        int allocations = 0, blocks = 0, peak = 0, bypassed = 0, edits = 0;
        for (int i = 0; i < 4000; ++i)
        {
            if (rng() % 50 == 0) set (*a, params::key, (float) (rng() % 12));
            if (rng() % 90 == 0) set (*a, params::chordGroup, (float) (rng() % numChordGroups));
            if (rng() % 120 == 0) set (*b, params::syncMode, (float) (rng() % 2));
            if (rng() % 150 == 0) set (*a, params::loop, (float) (rng() % 2));
            if (rng() % 200 == 0) set (*b, params::listen, (float) (rng() % 2));
            if (rng() % 200 == 0) head.playing = ! head.playing;
            if (rng() % 300 == 0) { head.loopStart = (double) (rng() % 4); head.loopEnd = head.loopStart + 0.5 + (rng() % 8); }
            if (rng() % 40 == 0) a->pushUiNote (48 + (int) (rng() % 30), 100, rng() % 2 == 0);
            if (rng() % 60 == 0)
            {
                ++edits;
                const int s = (int) (rng() % 3);
                a->editProgression ("Fuzz", [&] (ChordProgression& q) { return q.validSection (s) && q.resizeSection (s, 384 + (int) (rng() % 8) * 96); });
                if (rng() % 2 == 0)
                    a->undoProgression();
                b->setLoopSelection (Selection::section (s));
            }
            if (rng() % 70 == 0)
            {
                const auto prog = a->getProgression();
                if (const auto* c = prog.chord ({ 0, (int) (rng() % 4) }))
                    b->previewChord (*c, rng() % 2 == 0 ? 0.0 : 1.0);
                else
                    b->endPreview();
            }
            if (rng() % 100 == 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (1);   // the timers
            for (auto* p : { a.get(), b.get() })
            {
                midi.clear();
                if (rng() % 8 == 0)
                    midi.addEvent (rng() % 2 == 0 ? juce::MidiMessage::noteOn (1, 36 + (int) (rng() % 48), (juce::uint8) 90)
                                                  : juce::MidiMessage::noteOff (1, 36 + (int) (rng() % 48)), (int) (rng() % 256));
                const bool bypass = p == b.get() && i % 500 > 480;
                const int before = allocCount.load();
                {
                    AllocWatch watch;
                    if (bypass)
                        p->processBlockBypassed (audio, midi);
                    else
                        p->processBlock (audio, midi);
                }
                allocations += allocCount.load() - before;
                bypassed += bypass ? 1 : 0;
                peak = std::max (peak, midi.getNumEvents());
                ++blocks;
            }
            head.advance (256, 48000.0);
        }
        check (allocations == 0, juce::String (blocks) + " blocks of two instances with everything on and the timeline playing (" + juce::String (edits)
                                     + " edits, " + juce::String (bypassed) + " bypassed, up to " + juce::String (peak) + " events out): "
                                     + juce::String (allocations) + " allocations in processBlock");
        for (auto* p : { a.get(), b.get() })
            p->setPlayHead (nullptr);
    }

    std::cout << "== hardening: damaged saved states ==\n";
    {
        auto p = std::make_unique<ChordZimmerProcessor>();
        p->prepareToPlay (44100.0, 512);
        std::mt19937 rng (88);
        int insane = 0;
        for (int i = 0; i < 300; ++i)
        {
            juce::MemoryBlock junk ((size_t) (rng() % 4096));
            for (size_t k = 0; k < junk.getSize(); ++k)
                junk[k] = (char) (rng() & 0xff);
            if (i % 3 == 0 && junk.getSize() > 8)
                std::memcpy (junk.getData(), "VC2!", 4);   // JUCE's binary-XML header, garbage after
            p->setStateInformation (junk.getData(), (int) junk.getSize());
            insane += insaneParameters (*p);
        }
        p->setStateInformation (nullptr, 0);
        p->setStateInformation ("xx", -5);
        check (insane == 0 && playsAChord (*p), "300 blobs of random bytes (a third with a valid header) are ignored; the instance still plays");

        const char* values[] = { "nan", "inf", "-inf", "1e300", "-1e300", "abc", "", "0x7fffffff", "-0" };
        int worst = 0;
        for (const char* v : values)
        {
            juce::String xml ("<ChordZimmer program=\"99999\" presetName=\"\">");
            for (auto* param : p->getParameters())
                if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (param))
                    xml << "<PARAM id=\"" << r->paramID << "\" value=\"" << v << "\"/>";
            xml << "<PARAM id=\"noSuchParameter\" value=\"1\"/><PARAM id=\"key\" value=\"3\"/>"
                   "<PROGRESSION text=\"czp1 S:9:" << v << " C:99:0.4.7:384:0:0:-1\"/><WORKSPACE version=\"1\"><PATTERN index=\"7\" text=\"" << v << "\"/></WORKSPACE>"
                   "<UI keyboard=\"maybe\" width=\"-1\" height=\"1e9\" paletteFifths=\"" << v << "\" paletteScale=\"999\" snap=\"-7\" zoom=\"" << v << "\"/></ChordZimmer>";
            juce::MemoryBlock state;
            juce::AudioProcessor::copyXmlToBinary (*juce::parseXML (xml), state);
            p->setStateInformation (state.getData(), (int) state.getSize());
            worst = std::max (worst, insaneParameters (*p));
            worst += p->getProgression().empty() ? 0 : 1;       // the damaged progression text loads empty
            std::unique_ptr<juce::AudioProcessorEditor> editor (p->createEditorIfNeeded());   // opens with the UI's garbage
            if (auto* e = dynamic_cast<ChordZimmerEditor*> (editor.get()))
                e->refreshNow();
            p->editorBeingDeleted (editor.get());
            editor.reset();
            worst += p->getCurrentProgram() < 0 || p->getCurrentProgram() >= p->getNumPrograms() ? 1 : 0;
        }
        check (worst == 0 && playsAChord (*p), "states whose every value is nan, inf, -inf, +/-1e300, text or empty, with unknown IDs, a damaged "
                                               "progression and workspace and a nonsense UI: parameters stay in range, the progression loads "
                                               "empty, the editor opens, the instance plays");

        auto tree = p->presetState();
        tree.getChildWithProperty ("id", params::key).setProperty ("value", "nan", nullptr);
        set (*p, params::key, 5.0f);
        p->applyPreset (tree, "User", "Damaged");
        check ((int) get (*p, params::key) == 0, "a preset whose Key is NaN loads Key's default (C)");
    }

    std::cout << "== hardening: host edge cases ==\n";
    {
        auto p = std::make_unique<ChordZimmerProcessor>();
        p->prepareToPlay (48000.0, 512);
        juce::AudioBuffer<float> none (2, 0), huge (2, 8192), mono (1, 512);
        auto run = [&p] (juce::AudioBuffer<float>& audio, std::initializer_list<juce::MidiMessage> events, bool bypass = false)
        {
            juce::MidiBuffer midi;
            for (const auto& e : events)
                midi.addEvent (e, 0);
            if (bypass)
                p->processBlockBypassed (audio, midi);
            else
                p->processBlock (audio, midi);
            return midi;
        };

        const auto zero = run (none, { juce::MidiMessage::noteOn (1, 48, (juce::uint8) 100) });
        const auto big = run (huge, { juce::MidiMessage::noteOff (1, 48), juce::MidiMessage::noteOn (1, 50, (juce::uint8) 100) });
        const auto monoOut = run (mono, { juce::MidiMessage::noteOff (1, 50) });
        check (noteOns (zero) == std::vector<int> { 48, 52, 55 } && noteOns (big) == std::vector<int> { 50, 53, 57 } && noteOffs (big) == 3
                   && noteOffs (monoOut) == 3 && p->soundingNotes.load() == 0,
               "a zero-length block plays its key; an 8192-sample block after prepareToPlay (..., 512) and a mono block work");

        run (mono, { juce::MidiMessage::noteOn (1, 48, (juce::uint8) 100) });
        const auto bypassed = run (mono, { juce::MidiMessage::noteOn (1, 64, (juce::uint8) 90) }, true);
        check (noteOffs (bypassed) == 3 && noteOns (bypassed) == std::vector<int> { 64 }, "host bypass while a chord sounds ends it and passes input through");
        run (mono, { juce::MidiMessage::noteOff (1, 64), juce::MidiMessage::noteOff (1, 48) }, true);

        // The timeline playing in Preview, then the host's all-notes-off, a reset and a rate change.
        p->setProgression (song());
        set (*p, params::syncMode, 1.0f);
        set (*p, params::play, 1.0f);
        const auto started = run (mono, {});
        const auto allOff = run (mono, { juce::MidiMessage::allNotesOff (1) });
        int cc = 0;
        for (const auto m : allOff)
            cc += m.getMessage().isAllNotesOff() ? 1 : 0;
        set (*p, params::play, 0.0f);
        run (mono, {});
        run (mono, { juce::MidiMessage::noteOn (1, 48, (juce::uint8) 100) });
        p->releaseResources();
        const auto afterRelease = run (mono, {});
        p->prepareToPlay (96000.0, 128);
        run (mono, { juce::MidiMessage::noteOff (1, 48), juce::MidiMessage::noteOn (1, 52, (juce::uint8) 100) });
        p->prepareToPlay (44100.0, 2048);
        const auto afterRate = run (mono, {});
        run (mono, { juce::MidiMessage::noteOff (1, 52) });
        check (noteOns (started).size() == 3 && noteOffs (allOff) >= 3 && cc == 1 && noteOffs (afterRelease) == 3 && noteOffs (afterRate) == 3
                   && p->soundingNotes.load() == 0,
               "the timeline in Preview stops on the host's all-notes-off (the CC passes on); releaseResources and a rate change end a chord");

        const juce::uint8 sysex[] = { 0x43, 0x10, 0x4c, 0x00, 0x00, 0x7e, 0x00 };
        const auto passed = run (mono, { juce::MidiMessage::createSysExMessage (sysex, (int) sizeof (sysex)) });
        bool sysexIntact = false;
        for (const auto m : passed)
            sysexIntact |= m.getMessage().isSysEx() && m.getMessage().getSysExDataSize() == (int) sizeof (sysex)
                        && std::memcmp (m.getMessage().getSysExData(), sysex, sizeof (sysex)) == 0;
        check (sysexIntact, "SysEx passes through unchanged");

        juce::MidiBuffer flood;
        for (int i = 0; i < 2900; ++i)
            flood.addEvent (juce::MidiMessage::noteOn (1, 36 + i % 48, (juce::uint8) 100), i % 400);
        for (int n = 0; n < 128; ++n)
            flood.addEvent (juce::MidiMessage::noteOff (1, n), 450);
        juce::AudioBuffer<float> audio (2, 512);
        p->processBlock (audio, flood);
        run (mono, {});
        check (p->soundingNotes.load() == 0, "2900 note-ons and 128 key-ups in one block (input holds 2048): the key-ups get in, nothing sounds after");
    }

    std::cout << "== hardening: many instances ==\n";
    {
        std::vector<std::unique_ptr<ChordZimmerProcessor>> all;
        for (int i = 0; i < 64; ++i)
        {
            all.push_back (std::make_unique<ChordZimmerProcessor>());
            all.back()->prepareToPlay (44100.0, 256);
            all.back()->setProgression (song());
        }
        int played = 0;
        for (auto& p : all)
            played += noteOns (block (*p, { juce::MidiMessage::noteOn (1, 48, (juce::uint8) 100) })).size() == 3 ? 1 : 0;
        std::shuffle (all.begin(), all.end(), std::mt19937 (64));
        while (all.size() > 2)
            all.pop_back();
        int ended = 0;
        for (auto& p : all)
        {
            block (*p, { juce::MidiMessage::noteOff (1, 48) });
            ended += p->soundingNotes.load() == 0 ? 1 : 0;
        }
        check (played == 64 && ended == 2, "64 instances with a progression play; destroyed in random order, the last two still work");
    }
}

//==============================================================================
// The benchmark (PLAN.md §6 Phase 8: 8 instances under 1 % CPU each; Tests/run_bench.sh).

static int runBench (double seconds)
{
    constexpr int instances = 8;
    constexpr double rate = 44100.0;
    std::cout << "== CPU per instance (" << instances << " instances, " << seconds << " s of audio at 44.1 kHz, 120 BPM) ==\n"
              << "   scenario           block   mean % of real time   99.9th percentile / worst block (% of a block's duration)\n";
    const char* names[] = { "idle", "timeline (Sync)", "everything on", "Preview", "Listen", "Detect" };
    double worstMean = 0.0;
    for (int scenario = 0; scenario < 6; ++scenario)
        for (const int blockSize : { 32, 128, 512 })
        {
            std::vector<std::unique_ptr<ChordZimmerProcessor>> procs;
            PlayHead head;
            head.looping = true;
            head.loopEnd = 48.0;
            head.playing = scenario != 3;
            for (int i = 0; i < instances; ++i)
            {
                procs.push_back (std::make_unique<ChordZimmerProcessor>());
                auto& p = *procs.back();
                p.setPlayHead (&head);
                p.prepareToPlay (rate, blockSize);
                if (scenario == 1 || scenario == 3)
                {
                    p.setProgression (song());
                    set (p, params::play, 1.0f);
                }
                if (scenario == 2)
                    everythingOn (p);
                if (scenario == 3)
                    set (p, params::syncMode, 1.0f);
                if (scenario == 4)
                    set (p, params::listen, 1.0f);
                if (scenario == 5)
                    set (p, params::detect, (float) (int) params::DetectMode::Capture);
            }
            // Listen, Detect and everything on: sixteenth notes up and down a scale come in.
            const int sixteenth = (int) (rate * 60.0 / 120.0 / 4.0);
            int tuneNote = -1;
            juce::AudioBuffer<float> audio (2, blockSize);
            juce::MidiBuffer midi;
            midi.ensureSize (1 << 16);
            const int numBlocks = (int) (seconds * rate / blockSize);
            double total = 0.0, worst = 0.0;
            std::vector<double> times;
            times.reserve ((size_t) numBlocks * instances);
            for (int n = 0; n < numBlocks; ++n)
            {
                juce::MidiBuffer tune;
                if (scenario == 2 || scenario >= 4)
                    for (int64_t smp = ((int64_t) n * blockSize + sixteenth - 1) / sixteenth * sixteenth; smp < (int64_t) (n + 1) * blockSize; smp += sixteenth)
                    {
                        const int at = (int) (smp - (int64_t) n * blockSize);
                        if (tuneNote >= 0)
                            tune.addEvent (juce::MidiMessage::noteOff (1, tuneNote), at);
                        const int step = (int) ((smp / sixteenth) % 14);
                        tuneNote = 60 + scaleOffset (Scale::NaturalMinor, step < 7 ? step : 14 - step);
                        tune.addEvent (juce::MidiMessage::noteOn (1, tuneNote, (juce::uint8) 100), at);
                    }
                for (auto& p : procs)
                {
                    midi.clear();
                    midi.addEvents (tune, 0, -1, 0);
                    const auto t0 = std::chrono::steady_clock::now();
                    p->processBlock (audio, midi);
                    const double dt = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
                    total += dt;
                    worst = std::max (worst, dt);
                    times.push_back (dt);
                }
                head.advance (blockSize, rate);
            }
            const double audioSeconds = numBlocks * blockSize / rate;
            const double mean = 100.0 * total / instances / audioSeconds;
            const double peak = 100.0 * worst / (blockSize / rate);
            std::nth_element (times.begin(), times.begin() + (long) (times.size() * 999 / 1000), times.end());
            const double p999 = 100.0 * times[times.size() * 999 / 1000] / (blockSize / rate);
            worstMean = std::max (worstMean, mean);
            std::printf ("   %-17s %6d   %10.4f%%            %8.3f%% / %.3f%%\n", names[scenario], blockSize, mean, p999, peak);
            for (auto& p : procs)
                p->setPlayHead (nullptr);
        }
    check (worstMean < 1.0, "every scenario and block size: under 1% of one core per instance (worst mean " + juce::String (worstMean, 4) + "%)");
    return failures == 0 ? 0 : 1;
}

//==============================================================================
// 15: MIDI files dropped in (Phase 9).

static void testImport()
{
    std::cout << "== MIDI import ==\n";
    auto p = std::make_unique<ChordZimmerProcessor>();
    p->prepareToPlay (48000.0, 512);
    p->setProgression (song());
    auto editor = openEditor (*p);
    editor->setSize (ChordZimmerEditor::defaultWidth, ChordZimmerEditor::defaultHeight);
    editor->refreshNow();
    auto& t = editor->getTimeline();
    const auto dir = juce::File::getCurrentWorkingDirectory().getChildFile ("fixtures/import");

    check (t.isInterestedInFileDrag ({ dir.getChildFile ("block_chords.mid").getFullPathName() }) && ! t.isInterestedInFileDrag ({ "/tmp/a.wav" }),
           "the timeline takes .mid files, not others");
    // Dropped past the end: a new section named after the file.
    const float end = t.tabBounds (2).getRight() + 40.0f;
    t.filesDropped ({ dir.getChildFile ("block_chords.mid").getFullPathName() }, (int) end, 40);
    check (layout (p->getProgression()).endsWith ("block_chords[C:4 G:4 Am:4 F:4]") && p->undoState().undoLabel == "Import MIDI"
               && selText (t.selection()) == "S3",
           "block_chords.mid dropped past the end: a section of its chords, one undo step, selected");
    check (editor->infoView().shownKey() == "display.import" && editor->infoView().shownText().startsWith ("block_chords.mid: 4 chords in 1 section"),
           "the Info View says what came in (" + editor->infoView().shownText() + ")");

    // Its markers make sections; dropped into the Verse (after its first chord) the chords join it.
    p->undoProgression();
    editor->refreshNow();
    const auto into = t.chordBounds ({ 0, 1 }).getX() + 2.0f;
    check (t.importFile (dir.getChildFile ("sections.mid"), into) && layout (p->getProgression()).startsWith ("Verse[C:4 C:4 G:4 F:4 G:4 Am:4"),
           "sections.mid dropped inside the Verse: its four chords go in there (" + layout (p->getProgression()).substring (0, 40) + ")");
    p->undoProgression();
    editor->refreshNow();
    check (t.importFile (dir.getChildFile ("sections.mid"), end) && layout (p->getProgression()).endsWith ("Verse[C:4 G:4] Chorus[F:4 G:4]"),
           "…and past the end: its two marked sections, Verse and Chorus");

    // A melody only: nothing for the timeline, and the Info View says to use Match.
    const auto before = p->getProgression();
    check (! t.importFile (dir.getChildFile ("melody_only.mid"), end) && p->getProgression() == before
               && editor->infoView().shownText().contains ("has no chords"),
           "melody_only.mid on the timeline: no chords, nothing changes, a hint to drop it on Match");
    check (! t.importFile (dir.getChildFile ("not_midi.mid"), end) && editor->infoView().shownText().contains ("not a MIDI file"), "a text file: says so");
    // 1.1: drums on channel 1 (as Live exports a clip) and a busy comp, read a beat at a time.
    check (! t.importFile (dir.getChildFile ("live_drums.mid"), end) && editor->infoView().shownText().contains ("is all drums"),
           "live_drums.mid: nothing changes, the Info View says it's all drums");
    editor->refreshNow();
    const float pastAll = t.tabBounds (p->getProgression().numSections() - 1).getRight() + 40.0f;
    check (t.importFile (dir.getChildFile ("busy_comp.mid"), pastAll) && layout (p->getProgression()).endsWith ("busy_comp[C:4 Am:4]")
               && editor->infoView().shownText().contains ("read a beat at a time"),
           "busy_comp.mid: C Am, the Info View saying it was read a beat at a time (" + layout (p->getProgression()).fromLastOccurrenceOf ("] ", false, false) + "; " + editor->infoView().shownText() + ")");
    p->undoProgression();
    editor->refreshNow();

    // On Match: the melody is the note set.
    editor->showMatch (true);
    auto& match = editor->getMatch();
    check (match.isInterestedInFileDrag ({ dir.getChildFile ("melody_only.mid").getFullPathName() }), "Match takes .mid files too");
    match.filesDropped ({ dir.getChildFile ("chords_melody.mid").getFullPathName() }, 10, 10);
    editor->refreshNow();
    check (match.importedName() == "chords_melody.mid" && match.noteSet().weight[0] == 5.0 && ! match.getMatches().empty()
               && match.getMatches().front().cell.name == "Am",
           "chords_melody.mid on Match: its melody (not its chords) is matched: Am first (" + juce::String (match.getMatches().empty() ? "-" : match.getMatches().front().cell.name) + ")");
    match.picker.setPicked ((1u << 0) | (1u << 4) | (1u << 7));
    check (match.getMatches().front().cell.name == "C", "picked notes still win over the file");
    match.clear.onClick();
    editor->refreshNow();
    check (match.importedName().isEmpty() && match.noteSet().empty(), "Clear forgets the file");
    // Import MIDI… and Open .mid… (the file chooser replaced): at the marker; on Match.
    p->setProgression (song());
    editor->refreshNow();
    t.setSelection (Selection::chord (0, 0));    // the marker after the Verse's C
    t.chooseFile = [dir] (std::function<void (const juce::File&)> then) { then (dir.getChildFile ("block_chords.mid")); };
    t.importButton.onClick();
    check (layout (p->getProgression()).startsWith ("Verse[C:4 C:4 G:4 Am:4 F:4 Am:4") && p->undoState().undoLabel == "Import MIDI",
           "Import MIDI… (block_chords.mid chosen): its chords go in at the marker, after the Verse's C (" + layout (p->getProgression()).substring (0, 40) + ")");
    editor->showMatch (true);
    match.chooseFile = [dir] (std::function<void (const juce::File&)> then) { then (dir.getChildFile ("melody_only.mid")); };
    match.openFile.onClick();
    editor->refreshNow();
    check (match.importedName() == "melody_only.mid" && ! match.getMatches().empty(), "Open .mid… on Match: the file's melody is matched");
    editor->showMatch (false);
    closeEditor (*p, editor);
}

// Follow (1.2): the palette brings the playing chord on screen, stepping round the circle of
// fifths for a borrowed one; once per change; saved with the plug-in; keyboard chords too.
static void testFollow()
{
    std::cout << "== Follow ==\n";
    auto p = std::make_unique<ChordZimmerProcessor>();
    p->prepareToPlay (48000.0, 512);
    block (*p);
    p->setProgression (song());
    auto editor = openEditor (*p);
    editor->setSize (ChordZimmerEditor::defaultWidth, ChordZimmerEditor::defaultHeight);
    editor->refreshNow();
    auto& palette = editor->getPalette();
    const auto& state = editor->getNavigatorState();
    const auto inView = [&] (int variant) { return variant >= palette.firstRow() && variant < palette.firstRow() + palette.visibleRows(); };

    // Off (the default): the Bridge's bVI (Ab) plays, the palette stays in C.
    check (! palette.following(), "Follow is off at first");
    p->playhead = 33.0;
    p->playingChord = 10;
    editor->refreshNow();
    check (state.fifths == 0, "off: the Bridge's Ab plays, the palette stays at home");

    // On: Ab is the IV of Eb major, three fifths down.
    palette.followBox.setToggleState (true, juce::sendNotification);
    editor->refreshNow();
    const auto ab = followSpot ((1u << 8) | (1u << 0) | (1u << 3), 8, state);
    check (state.fifths == -3 && ab.exact && inView (ab.variant) && (bool) p->uiState.getProperty ("follow", false),
           "on: the palette steps to Eb major (-3), Ab's row in view; saved (" + juce::String (state.fifths) + ")");
    const auto& cell = palette.getGrid().rows[(size_t) ab.variant].cells[(size_t) ab.degree];
    check (cell.exists && cell.name == "Ab", "the cell there is Ab");

    // Once per change: the palette moved by hand stays while the same chord plays.
    editor->getNavigator().goHome();
    editor->refreshNow();
    check (state.fifths == 0, "moved home by hand while the Ab still plays: it stays home");

    // The Chorus's ii7 (Dm7): in C major, the 7th row brought into view.
    palette.scrollRows (-20);
    p->playingChord = 8;
    editor->refreshNow();
    const auto dm7 = followSpot ((1u << 2) | (1u << 5) | (1u << 9) | (1u << 0), 2, state);
    check (state.fifths == 0 && dm7.exact && inView (dm7.variant), "the Chorus's Dm7: here in C, its row scrolled into view");

    // Stopped, then the same chord again: followed again.
    p->playingChord = 10;
    editor->refreshNow();
    check (state.fifths == -3, "the Ab again (after the Dm7): back to Eb major");
    editor->getNavigator().goHome();
    p->playhead = -1.0;
    p->playingChord = -1;
    editor->refreshNow();
    p->playhead = 33.0;
    p->playingChord = 10;
    editor->refreshNow();
    check (state.fifths == -3, "stopped, then the same Ab: followed again");
    p->playhead = -1.0;
    p->playingChord = -1;
    editor->getNavigator().goHome();
    editor->refreshNow();

    // A keyboard: Bb D F held (the on-screen keyboard) sounds Bb; F major (-1) holds it.
    for (int n : { 58, 62, 65 })
        p->pushUiNote (n, 100, true);
    block (*p);
    editor->refreshNow();
    check (state.fifths == -1, "Bb D F played on the keyboard: the palette steps to F major (-1) (" + juce::String (state.fifths) + ")");
    for (int n : { 58, 62, 65 })
        p->pushUiNote (n, 0, false);
    block (*p);
    editor->refreshNow();

    // Saved with the plug-in: a new editor opens ticked.
    editor.reset();
    auto again = openEditor (*p);
    again->refreshNow();
    check (again->getPalette().following(), "a new editor opens with Follow ticked");
}

static void testNextSlot (const juce::File& fixtures, const juce::File& out, bool update)
{
    std::cout << "== next slot ==\n";
    auto p = std::make_unique<ChordZimmerProcessor>();
    p->prepareToPlay (48000.0, 512);
    block (*p);
    p->setProgression (song());
    auto editor = openEditor (*p);
    editor->setSize (ChordZimmerEditor::defaultWidth, ChordZimmerEditor::defaultHeight);
    editor->refreshNow();
    auto& t = editor->getTimeline();
    const auto now = [&] { return layout (p->getProgression()); };
    const auto names = [&]
    {
        juce::StringArray a;
        for (const auto& c : t.nextSuggestions())
            a.add (juce::String::fromUTF8 (c.name.c_str()));
        return a.joinIntoString (" ");
    };

    // Zoomed out, all of it in view. After the Bridge's C (I), Bb two back: from I, F G7 Am Dm Em.
    t.setPixelsPerBeat (8.0);
    check (t.nextBounds().getRight() < (float) t.chordArea().getRight(), "zoomed out: the slot in view");
    snapshot (*editor, "editor-next", fixtures, out, update);
    check (t.nextBounds().getX() == t.chordBounds ({ 2, 2 }).getRight() && t.nextBounds().getWidth() > 0.0f, "the slot right after the last chord");
    check (names() == "F G7 Am Dm Em" && t.nextIndex() == 0, "its suggestions after C: F G7 Am Dm Em (" + names() + ")");

    // Selecting moves nothing: the slot stays at the end.
    const auto chorus = t.chordBounds ({ 1, 0 });
    const auto slot = t.nextBounds();
    t.setSelection (Selection::chord (0, 1));
    check (t.chordBounds ({ 1, 0 }) == chorus && t.nextBounds() == slot && names() == "F G7 Am Dm Em", "Am selected: nothing moves, the slot stays at the end");

    // The wheel down a notch: the next one (G7).
    juce::MouseWheelDetails wheel {};
    wheel.deltaY = -0.2f;
    t.mouseWheelMove (mouse (t, t.nextBounds().getCentre()), wheel);
    check (t.nextIndex() == 1, "the wheel down a notch on it: G7, the 2nd");

    // A double-click adds it at the end, whatever is selected; the slot moves on after it. From
    // V: C Am F Em Dm, and C was two back, so Am first.
    t.mouseDoubleClick (mouse (t, t.nextBounds().getCentre(), juce::ModifierKeys::leftButtonModifier, 2));
    check (now().endsWith ("Bridge[Ab:4 Bb:4 C:8 G7:4]") && p->undoState().undoLabel == "Add chord" && selText (t.selection()) == "2.3",
           "a double-click on it adds G7 at the end, one undo step, selected (" + now() + ")");
    check (t.nextBounds().getX() == t.chordBounds ({ 2, 3 }).getRight() && names() == "Am C F Em Dm" && t.nextIndex() == 0,
           "the slot moves on after it: Am C F Em Dm, no bounce back to C first (" + names() + ")");

    // Right-click's list: the 2nd (C).
    check (t.addNext (1) && now().endsWith ("Bridge[Ab:4 Bb:4 C:8 G7:4 C:4]"), "the list's 2nd: C added (" + now() + ")");

    // A palette chord dropped on the slot goes in there.
    {
        auto& palette = editor->getPalette();
        const juce::var desc = ui::TimelinePanel::chordDragDescription (progressionChordFromCell (*palette.cell ({ 3, 1 })));
        const auto at = t.nextBounds().getCentre();
        juce::DragAndDropTarget::SourceDetails details (desc, &palette, { (int) at.x, (int) at.y });
        t.itemDragMove (details);
        t.itemDropped (details);
        check (now().endsWith ("Bridge[Ab:4 Bb:4 C:8 G7:4 C:4 Dm:4]"), "Dm dropped on the slot: in the Bridge (" + now() + ")");
    }

    // Nothing on an empty timeline.
    p->setProgression ({});
    editor->refreshNow();
    check (t.nextSuggestions().empty() && t.nextBounds().isEmpty(), "an empty timeline: no slot");
}

//==============================================================================
// 17: the guide keyboard (1.5, Guide.h).

static void testGuide (const juce::File& fixtures, const juce::File& out, bool update)
{
    std::cout << "== guide keyboard ==\n";
    auto p = std::make_unique<ChordZimmerProcessor>();
    p->prepareToPlay (48000.0, 512);
    block (*p);
    p->setProgression (song());
    auto editor = openEditor (*p);
    editor->setSize (ChordZimmerEditor::defaultWidth, ChordZimmerEditor::defaultHeight);
    editor->showKeyboard (true);
    editor->refreshNow();
    auto& keys = editor->getOutputKeys();
    // One letter per pitch class from C: R root, c 3rd/5th, x other chord notes, k in key, . out.
    const auto roles = [&]
    {
        std::string s;
        for (auto r : keys.getGuideRoles())
            s += r == GuideRole::Root ? 'R' : r == GuideRole::ChordTone ? 'c' : r == GuideRole::Extension ? 'x' : r == GuideRole::InKey ? 'k' : '.';
        return s;
    };
    check (! keys.guideShown(), "the guide starts off");

    editor->showGuide (true);
    check (keys.guideShown() && roles() == "R.k.ck.c.k.k" && (bool) p->uiState.getProperty ("guide", false),
           "on, nothing chosen: the home tonic C (C root, E G, the rest of C major in key); saved (" + roles() + ")");

    // A palette click (G7) makes it the guide's chord while nothing plays.
    auto& palette = editor->getPalette();
    const auto g7 = palette.cellBounds ({ 5, 4 }).getCentre();
    palette.mouseDown (mouse (palette, g7));
    palette.mouseUp (mouse (palette, g7, {}));
    editor->refreshNow();
    check (roles() == "k.c.kx.R.k.c", "clicking G7: G root, B D, F the 7th (" + roles() + ")");

    // Playing: the timeline's chord wins (the Verse's IV, F).
    p->playhead = 9.25;
    p->playingChord = 2;
    editor->refreshNow();
    check (roles() == "c.k.kR.k.c.k", "the Verse's F playing: F root, A C (" + roles() + ")");
    snapshot (*editor, "editor-guide", fixtures, out, update, [&] { p->playhead = 9.25; p->playingChord = 2; });
    p->playhead = -1.0;
    p->playingChord = -1;

    closeEditor (*p, editor);
    editor = openEditor (*p);
    check (editor->getOutputKeys().guideShown(), "reopened: the guide is on again");
    editor->showGuide (false);
    check (! editor->getOutputKeys().guideShown() && ! (bool) p->uiState.getProperty ("guide", true), "off again, saved");
    closeEditor (*p, editor);
}

//==============================================================================
// 18: the two-key palette (1.6, TwoKeys.h).

static void testTwoKeys (const juce::File& fixtures, const juce::File& out, bool update)
{
    std::cout << "== two keys ==\n";
    auto p = std::make_unique<ChordZimmerProcessor>();
    p->prepareToPlay (48000.0, 512);
    block (*p);
    p->setProgression (song());
    auto editor = openEditor (*p);
    editor->setSize (ChordZimmerEditor::defaultWidth, ChordZimmerEditor::defaultHeight);
    editor->showKeyboard (true);
    editor->refreshNow();
    auto& palette = editor->getPalette();
    const auto numerals = [] (const PaletteGrid& g)
    {
        juce::StringArray n;
        for (const auto& c : g.columns)
            n.add (juce::String::fromUTF8 (c.numeral.c_str()));
        return n.joinIntoString (" ");
    };
    check (! palette.twoKeysShown() && ! palette.secondLabel.isVisible() && palette.visibleRows() == 4, "off at first: one band, four rows");

    palette.twoKeysButton.setToggleState (true, juce::dontSendNotification);
    palette.twoKeysButton.onClick();
    const juce::String label = palette.secondLabel.getText();
    check (palette.twoKeysShown() && palette.secondLabel.isVisible() && palette.secondChoice() == secondScaleAuto
               && numerals (palette.getSecondGrid()) == juce::String::fromUTF8 ("i ii\xc2\xb0 bIII iv v bVI bVII") && label.startsWith ("C Natural Minor (parallel)")
               && (bool) p->uiState.getProperty ("twoKeys", false) && (int) p->uiState.getProperty ("secondScale", 0) == secondScaleAuto,
           juce::String::fromUTF8 ("2 Keys: C Natural Minor (parallel) under C major, i ii\xc2\xb0 bIII \xe2\x80\xa6; saved (") + label + ")");

    // Both bands show the same rows, the second under the first, column under column.
    const ui::PalettePanel::CellRef c { 3, 0, 0 }, eb { 3, 2, 1 }, e { 3, 2, 0 };
    const auto top = palette.cellBounds (c), low = palette.cellBounds (eb);
    check (palette.visibleRows() == 2 && ! top.isEmpty() && ! low.isEmpty() && low.getY() > palette.secondLabel.getBottom() - 1
               && top.getBottom() <= palette.secondLabel.getY() + 1 && std::abs (low.getCentreX() - palette.cellBounds (e).getCentreX()) < 0.5f,
           "two rows a band; the second band under its label, Eb under Em");
    check (palette.cell (eb) != nullptr && palette.cell (eb)->name == "Eb" && ! palette.cell (eb)->inKey
               && palette.cellAt (low.getCentre()) == eb && palette.describe (eb).startsWith ("Eb (bIII): Eb G Bb. Out of the home key: Eb Bb."),
           "its cells: Eb (bIII), out of C major, found and described (" + palette.describe (eb).upToFirstOccurrenceOf (".", true, false) + ")");

    // A click on a second-band cell hears it and makes it the focus; Relations light it.
    palette.relationsButton.setToggleState (true, juce::sendNotificationSync);
    palette.relationsButton.onClick();
    palette.mouseDown (mouse (palette, low.getCentre()));
    palette.mouseUp (mouse (palette, low.getCentre(), {}));
    editor->refreshNow();
    const auto rel = [&] (int v, int d, int band) { const auto& r = palette.relationOf (v, d, band); return juce::String (r.label) + ":" + juce::String (r.common); };
    const juce::String rels = rel (3, 0, 1) + " " + rel (3, 5, 1) + " " + rel (3, 6, 1) + " " + rel (3, 0, 0) + " " + rel (3, 5, 0);
    check (palette.getFocus().root == 3 && rels == "rel:2 IV/bIII:1 V/bIII:1 :1 :0",
           "clicking Eb: the focus; under it Cm rel, Ab IV/bIII, Bb V/bIII; above, C one note in common, Am none (" + rels + ")");
    palette.showRelations (false);
    snapshot (*editor, "editor-two-keys", fixtures, out, update);

    // Another mode from the label's menu (here as the menu does it); ◀ ▶ move both bands.
    palette.setTwoKeys (true, (int) Scale::Dorian);
    palette.onTwoKeys (true, (int) Scale::Dorian);
    check (palette.secondLabel.getText().startsWith ("C Dorian") && palette.cell ({ 3, 1, 1 })->name == "Dm" && palette.cell ({ 3, 1, 1 })->inKey
               && (int) p->uiState.getProperty ("secondScale", -1) == (int) Scale::Dorian,
           "C Dorian chosen: Dm in key; saved");
    editor->getNavigator().stepFifth (-1);
    check (palette.secondLabel.getText().startsWith ("F Dorian") && palette.cell ({ 3, 0, 1 })->name == "Fm", "a fifth down: F major over F Dorian");
    editor->getNavigator().goHome();

    closeEditor (*p, editor);
    editor = openEditor (*p);
    check (editor->getPalette().twoKeysShown() && editor->getPalette().secondChoice() == (int) Scale::Dorian, "reopened: two keys, Dorian, again");
    editor->getPalette().twoKeysButton.setToggleState (false, juce::dontSendNotification);
    editor->getPalette().twoKeysButton.onClick();
    check (! editor->getPalette().twoKeysShown() && editor->getPalette().visibleRows() == 4 && ! (bool) p->uiState.getProperty ("twoKeys", true),
           "off: one band of four rows again; saved");
    closeEditor (*p, editor);
}

static void testMelody (const juce::File& fixtures, const juce::File& out, bool update)
{
    std::cout << "== the melody lane ==\n";
    auto p = std::make_unique<ChordZimmerProcessor>();
    p->prepareToPlay (48000.0, 512);
    block (*p);
    p->setProgression (song());
    auto editor = openEditor (*p);
    editor->setSize (ChordZimmerEditor::defaultWidth, ChordZimmerEditor::defaultHeight);
    editor->showKeyboard (true);
    editor->refreshNow();
    auto& tl = editor->getTimeline();
    const int chordRow = tl.chordArea().getHeight();
    check (! tl.melodyShown() && tl.laneArea().isEmpty() && ! tl.melodyHandle.isVisible() && tl.getHeight() == ui::TimelinePanel::preferredHeight(),
           "off at first: no lane, no Drag melody");

    const int rows = editor->getPalette().visibleRows();
    tl.melodyButton.setToggleState (true, juce::dontSendNotification);
    tl.melodyButton.onClick();
    editor->refreshNow();
    const int lane = ui::TimelinePanel::preferredHeight (true) - ui::TimelinePanel::preferredHeight();
    check (editor->getHeight() == ChordZimmerEditor::defaultHeight + lane && editor->getPalette().visibleRows() == rows,
           "the window grows by the lane, so the palette keeps its " + juce::String (rows) + " rows");
    check (tl.melodyShown() && tl.getHeight() == ui::TimelinePanel::preferredHeight (true) && tl.chordArea().getHeight() == chordRow
               && tl.laneArea().getY() > tl.chordArea().getBottom() && tl.melodyHandle.isVisible() && (bool) p->uiState.getProperty ("melody", false),
           "Melody: the lane under the chords (the chord row as tall as before), Drag melody beside the button; saved");

    // A click on empty space: a note of the snap's length (an eighth), at the pitch clicked.
    const auto at = [&] (int tick, int pitch) { return juce::Point<float> (tl.laneX (tick) + 2.0f, tl.yOfPitch (pitch)); };
    click (tl, at (0, 72));
    const auto m = [&] { return p->getProgression().melody; };   // a copy (getProgression returns one)
    check (m().size() == 1 && m()[0] == MelodyNote { 0, 48, 72, 100 } && p->undoState().undoLabel == "Add note" && tl.selectedNote() == 0,
           "a click: C4 for an eighth at the start; one undo step (Add note); selected");
    check (tl.laneTooltip (tl.noteBounds (m()[0]).getCentre()).startsWith ("C4, 0.5 beats: the root of C"),
           "it says what it is over the chord above (" + tl.laneTooltip (tl.noteBounds (m()[0]).getCentre()).upToFirstOccurrenceOf (".", false, false) + ")");

    // Drawn longer: pressed on a beat and dragged a beat and a half.
    dragMouse (tl, at (96, 76), { tl.laneX (240) + 1.0f, tl.yOfPitch (76) });
    check (m().size() == 2 && m()[1] == MelodyNote { 96, 144, 76, 100 }, "drawn: E4 from beat 2, a beat and a half (to the eighth nearest the mouse)");

    // Moved a beat later and two semitones up; then its right edge dragged to make it a beat.
    const auto e4 = tl.noteBounds (m()[1]);
    dragMouse (tl, e4.getCentre(), e4.getCentre() + juce::Point<float> ((float) (tl.laneX (192) - tl.laneX (96)), tl.yOfPitch (78) - tl.yOfPitch (76)));
    check (m().size() == 2 && m()[1] == MelodyNote { 192, 144, 78, 100 } && p->undoState().undoLabel == "Move note", "moved: F#4 from beat 3");
    const auto f4 = tl.noteBounds (m()[1]);
    dragMouse (tl, { f4.getRight() - 1.5f, f4.getCentreY() }, { tl.laneX (288) + 1.0f, f4.getCentreY() });
    check (m()[1] == MelodyNote { 192, 96, 78, 100 } && p->undoState().undoLabel == "Resize note", "resized: a beat");
    editor->refreshNow();
    check (tl.melodyHandle.getLabel() == "Drag melody: 2 notes", "Drag melody counts them (" + tl.melodyHandle.getLabel() + ")");

    // The drag-out: a clip of its own.
    juce::String error;
    const auto file = p->writeMelodyExport (error);
    juce::MemoryBlock bytes;
    MidiSong song2;
    std::string why;
    check (file.loadFileAsData (bytes) && readMidiFile ((const uint8_t*) bytes.getData(), bytes.getSize(), song2, why) && song2.notes.size() == 2
               && song2.notes[1].pitch == 78 && song2.notes[1].start == 1920 && song2.notes[1].end == 2880,
           "Drag melody writes the notes as a .mid (F#4 at beat 3, a beat)");

    // Delete while selected; undo brings it back.
    tl.selectNote (1);
    check (tl.deleteSelection() && m().size() == 1 && p->undoProgression() && m().size() == 2, "Delete: the selected note goes; undo: back");

    // Ghost notes from a file, from its start; the drums left out. Kept: they become the melody.
    MidiSong tune;
    tune.ppq = 960;
    tune.notes = { { 0, 960, 79, 90, 0, 0 }, { 960, 1920, 81, 90, 0, 0 }, { 1920, 3840, 84, 90, 0, 0 }, { 0, 120, 36, 100, 9, 0 } };
    const auto ghostFile = out.getChildFile ("ghost-tune.mid");
    const auto tuneBytes = writeMidiFile (tune);
    ghostFile.replaceWithData (tuneBytes.data(), tuneBytes.size());
    juce::String said;
    tl.onImport = [&] (const juce::String& s) { said = s; };
    check (tl.importGhosts (ghostFile, 0) && p->getProgression().ghosts.size() == 3 && m().size() == 2 && tl.highPitch() >= 84 && tl.lowPitch() <= 72
               && said.startsWith ("ghost-tune.mid: 3 ghost notes in the melody lane; the drums left out"),
           "Ghost notes: G4 A4 C5 behind the melody, the range fitted to them (" + said.upToFirstOccurrenceOf (".", false, false) + ")");
    editor->refreshNow();
    tl.selectNote (-1);
    snapshot (*editor, "editor-melody", fixtures, out, update);

    // Saved with the plug-in (czp2), and read back.
    juce::MemoryBlock state;
    p->getStateInformation (state);
    auto restored = std::make_unique<ChordZimmerProcessor>();
    restored->setStateInformation (state.getData(), (int) state.getSize());
    check (restored->getProgression() == p->getProgression() && restored->getProgression().ghosts.size() == 3, "saved and restored: the melody and the ghost notes");

    check (tl.keepGhostNotes() && p->getProgression().ghosts.empty() && m().size() == 5, "Keep ghost notes as melody: five notes, no ghosts");
    check (tl.clearMelody() && m().empty() && p->undoProgression() && m().size() == 5, "Clear melody; undo");

    closeEditor (*p, editor);
    editor = openEditor (*p);
    check (editor->getTimeline().melodyShown() && editor->getTimeline().getHeight() == ui::TimelinePanel::preferredHeight (true), "reopened: the lane again");
    editor->getTimeline().melodyButton.setToggleState (false, juce::dontSendNotification);
    editor->getTimeline().melodyButton.onClick();
    check (! editor->getTimeline().melodyShown() && editor->getTimeline().getHeight() == ui::TimelinePanel::preferredHeight()
               && editor->getHeight() == ChordZimmerEditor::defaultHeight
               && ! (bool) p->uiState.getProperty ("melody", true) && p->getProgression().melody.size() == 5,
           "off: the lane hidden (the melody kept); saved");
    closeEditor (*p, editor);
}

//==============================================================================
// 1.8: the link, ChordZimmer Track.

static void testLink (const juce::File& fixtures, const juce::File& out, bool update)
{
    std::cout << "== the link and ChordZimmer Track ==\n";
    LinkMemory mem;
    mem.ready();
    auto p = std::make_unique<ChordZimmerProcessor>();
    auto t = std::make_unique<TrackProcessor>();
    p->useLink (&mem);
    t->useLink (&mem);
    p->prepareToPlay (48000.0, 512);
    t->prepareToPlay (48000.0, 512);
    auto withTune = song();
    withTune.melody = { { 0, 96, 72, 100 } };
    p->setProgression (withTune);
    PlayHead head;
    p->setPlayHead (&head);
    t->setPlayHead (&head);

    const auto setT = [&t] (const char* id, float plain)
    {
        auto* param = t->state.getParameter (id);
        param->setValueNotifyingHost (param->convertTo0to1 (plain));
    };
    juce::AudioBuffer<float> audio (2, 512);
    std::vector<int> mainCh2, trackOns;
    const auto run = [&] (int blocks)
    {
        for (int b = 0; b < blocks; ++b)
        {
            juce::MidiBuffer m, tm;
            p->processBlock (audio, m);
            t->processBlock (audio, tm);
            for (const auto meta : m)
                if (meta.getMessage().isNoteOn() && meta.getMessage().getChannel() == 2)
                    mainCh2.push_back (meta.getMessage().getNoteNumber());
            for (const auto meta : tm)
                if (meta.getMessage().isNoteOn())
                    trackOns.push_back (meta.getMessage().getNoteNumber());
            head.advance (512, 48000.0);
        }
    };

    auto editor = std::unique_ptr<ui::TrackEditor> (dynamic_cast<ui::TrackEditor*> (t->createEditor()));
    head.playing = false;
    run (2);
    editor->refresh();
    check (p->linkState.load() == 1 && p->linkFollowed.load() && editor->statusText().startsWith ("Following ChordZimmer on link A"),
           "ChordZimmer leads link A; a Track on A follows it, and ChordZimmer sees it (" + editor->statusText() + ")");

    int total = 0;
    juce::StringArray missing;
    for (auto* param : t->getParameters())
        if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (param))
        {
            ++total;
            if (editor->boundParameters().count (withId->paramID) == 0)
                missing.add (withId->paramID);
        }
    check (total == trackparams::numParameters && missing.isEmpty(),
           "the Track: " + juce::String (total) + " parameters, every one with a control" + (missing.isEmpty() ? juce::String() : ": not " + missing.joinIntoString (", ")));

    // Melody (the default): the lane plays on the Track, not on ChordZimmer's channel 2.
    set (*p, params::play, 1.0f);
    head.playing = true;
    head.ppq = 0.0;
    mainCh2.clear();
    trackOns.clear();
    run (8);
    editor->refresh();
    juce::String got;
    for (int n : trackOns)
        got << n << " ";
    check (trackOns == std::vector<int> { 72 } && mainCh2.empty() && editor->chordText() == "C" && editor->keyText() == "C Major",
           "Melody: C5 on the Track and nothing on ChordZimmer's channel 2; the Track shows C, in C Major (" + got + "/ "
               + juce::String ((int) mainCh2.size()) + " / " + editor->chordText() + " / " + editor->keyText() + ")");
    snapshotOf (*editor, "track-melody", fixtures, out, update);

    setT (trackparams::part, 1.0f);
    setT (trackparams::rhythm, 1.0f);
    head.ppq = 3.9;
    trackOns.clear();
    mainCh2.clear();
    run (12);   // across the bar line into Am
    editor->refresh();
    check (! trackOns.empty() && trackOns.back() == 45 && editor->chordText() == "Am" && editor->isShowing (trackparams::rhythm)
               && ! editor->isShowing (trackparams::octave),
           "Bass, every beat: A1 under Am; Bass's controls shown (the melody goes back to ChordZimmer 1.5 s later)");
    snapshotOf (*editor, "track-bass", fixtures, out, update);

    setT (trackparams::link, 2.0f);
    run (1);
    editor->refresh();
    check (editor->statusText() == "No ChordZimmer on link B: set Link to B on ChordZimmer" && editor->chordText().isEmpty(),
           "Link B: no ChordZimmer leads it; the Track says so");
    set (*p, params::link, 2.0f);
    run (1);
    editor->refresh();
    check (editor->statusText().startsWith ("Following ChordZimmer on link B") && p->linkState.load() == 1, "ChordZimmer's Link B: followed again");
    snapshotOf (*editor, "track-unlinked", fixtures, out, update);   // (linked again: the chord, in Bass)

    // A second ChordZimmer on B: taken.
    auto p2 = std::make_unique<ChordZimmerProcessor>();
    p2->useLink (&mem);
    p2->prepareToPlay (48000.0, 512);
    set (*p2, params::link, 2.0f);
    {
        juce::MidiBuffer m;
        p2->processBlock (audio, m);
    }
    check (p2->linkState.load() == 2 && p->linkState.load() == 1, "a second ChordZimmer on link B is told it's taken");

    // Saved and restored.
    juce::MemoryBlock saved;
    t->getStateInformation (saved);
    TrackProcessor restored;
    restored.setStateInformation (saved.getData(), (int) saved.getSize());
    check (restored.settings().link == 2 && restored.settings().part == TrackPart::Bass && restored.settings().rhythm == BassRhythm::Beats,
           "the Track's settings save and restore (Link B, Bass, Beats)");

    closeEditor (*t, editor);
    p->setPlayHead (nullptr);
    t->setPlayHead (nullptr);
}

//==============================================================================
// 1.9: the piano roll.

static void testRoll (const juce::File& fixtures, const juce::File& out, bool update)
{
    std::cout << "== the piano roll ==\n";
    auto p = std::make_unique<ChordZimmerProcessor>();
    p->prepareToPlay (48000.0, 512);
    block (*p);
    p->setProgression (song());
    auto editor = openEditor (*p);
    editor->setSize (ChordZimmerEditor::defaultWidth, ChordZimmerEditor::defaultHeight);
    editor->refreshNow();
    auto& tl = editor->getTimeline();
    tl.melodyButton.setToggleState (true, juce::dontSendNotification);
    tl.melodyButton.onClick();
    editor->refreshNow();
    const auto m = [&] { return p->getProgression().melody; };
    const auto notes = [&]
    {
        juce::String s;
        for (const auto& n : p->getProgression().melody)
            s << (s.isEmpty() ? "" : " ") << n.start << "+" << n.ticks << ":" << (int) n.pitch << (n.velocity != 100 ? "v" + juce::String ((int) n.velocity) : "");
        return s;
    };
    const auto sel = [&]
    {
        juce::String s;
        for (const auto& n : tl.selectedNotes())
            s << (s.isEmpty() ? "" : " ") << n.start << ":" << (int) n.pitch;
        return s;
    };
    const auto label = [&] { return p->undoState().undoLabel; };
    const auto at = [&] (int tick, int pitch) { return juce::Point<float> (tl.laneX (tick) + 2.0f, tl.yOfPitch (pitch)); };
    const auto centre = [&] (int tick, int pitch)
    {
        const int i = findMelodyNote (p->getProgression(), MelodyNote { tick, 1, (uint8_t) pitch, 100 });
        return i >= 0 ? tl.noteBounds (m()[(size_t) i]).getCentre() : juce::Point<float> {};
    };
    const auto keyDown = [&] (const juce::KeyPress& k) { editor->keyPressed (k); editor->refreshNow(); };
    const juce::ModifierKeys shift { juce::ModifierKeys::shiftModifier | juce::ModifierKeys::leftButtonModifier };
    const juce::ModifierKeys alt { juce::ModifierKeys::altModifier | juce::ModifierKeys::leftButtonModifier };
    const auto channel2 = [&]
    {
        juce::String s;
        for (const auto meta : block (*p))
            if (meta.getMessage().isNoteOn() && meta.getMessage().getChannel() == 2)
                s << meta.getMessage().getNoteNumber() << "v" << (int) meta.getMessage().getVelocity() << " ";
        return s.trim();
    };

    // Its height: the edge under it dragged 60 px down; the window grows with it.
    const int h0 = editor->getHeight();
    check (tl.rollHeightPx() == ui::TimelinePanel::defaultRollHeight && tl.laneArea().getHeight() > 100 && ! tl.keyboardArea().isEmpty()
               && tl.velocityButton.isVisible(),
           "Melody: the piano roll, " + juce::String (tl.rollHeightPx()) + " px with its keyboard, and Velocity in the title row");
    const auto grip = tl.gripArea().getCentre().toFloat();
    dragMouse (tl, grip, grip + juce::Point<float> (0.0f, 60.0f));
    editor->refreshNow();
    check (tl.rollHeightPx() == ui::TimelinePanel::defaultRollHeight + 60 && editor->getHeight() == h0 + 60
               && (int) p->uiState.getProperty ("rollHeight", 0) == tl.rollHeightPx(),
           "its bottom edge dragged 60 px: the roll and the window 60 px taller; saved");

    // The wheel scrolls its pitches; Alt+wheel zooms them.
    const auto mid = tl.laneArea().getCentre().toFloat();
    const int low0 = tl.lowPitch();
    const float row0 = tl.rowHeightPx();
    juce::MouseWheelDetails w {};
    w.deltaY = 0.5f;
    tl.mouseWheelMove (mouse (tl, mid, {}), w);
    const int low1 = tl.lowPitch();
    tl.mouseWheelMove (mouse (tl, mid, juce::ModifierKeys::altModifier), w);
    check (low1 == low0 + 3 && tl.rowHeightPx() > row0, "the wheel: three semitones higher; Alt+wheel: taller rows (" + juce::String (row0) + " to "
                                                         + juce::String (tl.rowHeightPx()) + " px)");
    tl.zoomRows (8.0 / tl.rowHeightPx());
    tl.scrollPitches (64 - tl.lowPitch());
    check (tl.lowPitch() == 64 && tl.highPitch() >= 86, "8 px rows, scrolled to E4 … " + juce::String (tl.highPitch()));

    // Three notes, then all three selected with Shift-clicks.
    click (tl, at (0, 72));
    click (tl, at (96, 76));
    click (tl, at (192, 79));
    check (notes() == "0+48:72 96+48:76 192+48:79" && sel() == "192:79", "three clicks: C4 E4 G4, the last selected");
    click (tl, centre (0, 72), shift);
    click (tl, centre (96, 76), shift);
    check (sel() == "0:72 96:76 192:79", "Shift-click adds the other two");
    click (tl, centre (96, 76), shift);
    check (sel() == "0:72 192:79", "Shift-click on a selected note takes it out");
    click (tl, centre (96, 76), shift);

    // Dragged together: two beats later, a tone up.
    dragMouse (tl, centre (0, 72), centre (0, 72) + juce::Point<float> (tl.laneX (192) - tl.laneX (0), tl.yOfPitch (74) - tl.yOfPitch (72)));
    check (notes() == "192+48:74 288+48:78 384+48:81" && label() == "Move notes" && sel() == "192:74 288:78 384:81",
           "dragged: all three two beats later and a tone up, one undo step (Move notes), still selected");

    // Alt-drag: copies a bar later.
    dragMouse (tl, centre (192, 74), centre (192, 74) + juce::Point<float> (tl.laneX (576) - tl.laneX (192), 0.0f), alt);
    check (notes() == "192+48:74 288+48:78 384+48:81 576+48:74 672+48:78 768+48:81" && label() == "Duplicate notes" && sel() == "576:74 672:78 768:81",
           "Alt-dragged: copies a bar later, the copies selected");

    // Cmd-C, then Cmd-V with the mouse at beat 11: pasted there, pitches as they were.
    keyDown (key ('C', cmd, 'c'));
    tl.setPasteTick (960);
    keyDown (key ('V', cmd, 'v'));
    check (m().size() == 9 && sel() == "960:74 1056:78 1152:81" && label() == "Paste notes" && tl.hasCopiedNotes(),
           "Cmd-C, Cmd-V at the mouse (beat 11): the three again, selected");

    // The start edge dragged an eighth earlier: all three start earlier, their ends kept.
    const auto first = tl.noteBounds (m()[(size_t) findMelodyNote (p->getProgression(), MelodyNote { 960, 1, 74, 100 })]);
    dragMouse (tl, { first.getX() + 1.5f, first.getCentreY() }, { tl.laneX (912) + 1.0f, first.getCentreY() });
    check (notes().endsWith ("912+96:74 1008+96:78 1104+96:81") && label() == "Resize notes",
           "their start edges an eighth earlier, ends kept (Resize notes; " + notes().fromFirstOccurrenceOf ("768+48:81 ", false, false) + ", "
               + juce::String (first.getWidth()) + " px wide)");

    // A box (Shift-drag on empty space) around the first three.
    keyDown (juce::KeyPress (juce::KeyPress::escapeKey));
    check (tl.selectedNotes().empty(), "Escape: nothing selected");
    dragMouse (tl, at (150, 84), at (500, 73), shift);
    check (sel() == "192:74 288:78 384:81", "a box from beat 2.5 to 6 over C#4 … C5: the first three (" + sel() + ")");

    // Velocity: dragged 20 px up, all three 20 harder; the one held plays at its new velocity.
    tl.velocityButton.setToggleState (true, juce::dontSendNotification);
    tl.velocityButton.onClick();
    editor->refreshNow();
    channel2();
    dragMouse (tl, centre (288, 78), centre (288, 78) + juce::Point<float> (0.0f, -20.0f));
    const auto heard = channel2();
    check (notes().startsWith ("192+48:74v120 288+48:78v120 384+48:81v120") && label() == "Velocity" && heard == "78v120",
           "Velocity: dragged up 20 px, all three at 120; F#4 heard at 120 on channel 2 (" + heard + "; " + notes().upToFirstOccurrenceOf (" 576", false, false) + ")");
    snapshot (*editor, "editor-roll-velocity", fixtures, out, update);
    tl.velocityButton.setToggleState (false, juce::dontSendNotification);
    tl.velocityButton.onClick();

    // The arrows move them; Delete removes them.
    keyDown (juce::KeyPress (juce::KeyPress::upKey));
    check (sel() == "192:75 288:79 384:82" && label() == "Move notes", "Up: a semitone higher");
    keyDown (juce::KeyPress (juce::KeyPress::rightKey));
    check (sel() == "240:75 336:79 432:82", "Right: an eighth later (the snap)");
    keyDown (juce::KeyPress (juce::KeyPress::deleteKey));
    check (m().size() == 6 && tl.selectedNotes().empty() && label() == "Delete notes", "Delete: the three go");

    // A chord from notes: D4 F4 A4 C5 over Am, D clicked as the root: Dm7 set there.
    for (int pitch : { 74, 77, 81, 84 })
        click (tl, at (480, pitch));
    std::vector<MelodyNote> four;
    for (const auto& n : m())
        if (n.start == 480)
            four.push_back (n);
    tl.setSelectedNotes (four);
    check (tl.chordFromNotesName (74) == "Dm7" && tl.chordFromSelectedNotes (74, false) && label() == "Chord from notes"
               && layout (p->getProgression()).startsWith ("Verse[C:4 Dm7:4 F:4 G:4]"),
           "D F A C, D as the root: Dm7 in place of Am (" + layout (p->getProgression()).upToFirstOccurrenceOf ("]", true, false) + ")");
    check (tl.chordFromSelectedNotes (77, true) && layout (p->getProgression()).contains ("Dm7/F") == false, "Add: the chord from them at the marker too");

    // The keyboard: a click plays its pitch on channel 2.
    click (tl, { (float) tl.keyboardArea().getCentreX(), tl.yOfPitch (72) });
    check (channel2() == "72v100", "a click on the roll's keyboard plays C4 on channel 2");

    // Cmd-A selects every note.
    keyDown (key ('A', cmd, 'a'));
    check ((int) tl.selectedNotes().size() == (int) m().size(), "Cmd-A: every note selected");
    tl.setSelectedNotes (four);
    editor->refreshNow();
    snapshot (*editor, "editor-roll", fixtures, out, update);

    closeEditor (*p, editor);
    editor = openEditor (*p);
    check (editor->getTimeline().rollHeightPx() == ui::TimelinePanel::defaultRollHeight + 60, "reopened: the roll as tall as it was left");
    editor->getTimeline().melodyButton.setToggleState (false, juce::dontSendNotification);
    editor->getTimeline().melodyButton.onClick();
    closeEditor (*p, editor);
}

// 1.11: the outline of the note a click would add, notes put past the end holding the last chord
// on, and the ruler in Preview.
static void testClickAhead (const juce::File& fixtures, const juce::File& out, bool update)
{
    std::cout << "== the outline, past the end, the ruler (1.11) ==\n";
    auto p = std::make_unique<ChordZimmerProcessor>();
    p->prepareToPlay (48000.0, 512);
    block (*p);
    ChordProgression two;
    two.sections.push_back (sectionOf ("Verse", "I V", 0));
    p->setProgression (two);
    auto editor = openEditor (*p);
    editor->setSize (ChordZimmerEditor::defaultWidth, ChordZimmerEditor::defaultHeight);
    editor->refreshNow();
    auto& tl = editor->getTimeline();
    tl.melodyButton.setToggleState (true, juce::dontSendNotification);
    tl.melodyButton.onClick();
    editor->refreshNow();
    tl.zoomRows (8.0 / tl.rowHeightPx());
    tl.scrollPitches (64 - tl.lowPitch());
    const auto notes = [&]
    {
        juce::String t;
        for (const auto& n : p->getProgression().melody)
            t << (t.isEmpty() ? "" : " ") << n.start << "+" << n.ticks << ":" << (int) n.pitch;
        return t;
    };
    const auto at = [&] (int tick, int pitch) { return juce::Point<float> (tl.laneX (tick) + 2.0f, tl.yOfPitch (pitch)); };
    const auto hover = [&] (juce::Point<float> pt) { tl.mouseMove (mouse (tl, pt, {})); };
    const auto now = [&] { return layout (p->getProgression()); };

    // The outline: the note a click adds, its role as it will play.
    hover (at (96, 76));
    check (tl.hoverNoteShown() && tl.hoverNoteNow() == MelodyNote { 96, 48, 76, 100 } && tl.getTooltip().startsWith ("E4: a chord tone of C. Click to add it"),
           "over empty space at beat 2, E4: an eighth outlined there; \"" + tl.getTooltip().upToFirstOccurrenceOf (".", true, false) + "\"");
    hover (at (100, 77));
    check (tl.hoverNoteNow() == MelodyNote { 96, 48, 77, 100 } && tl.getTooltip().startsWith ("F4: in the key, outside C"), "F4 there: in the key, outside C");
    click (tl, at (96, 76));
    hover (at (100, 76));
    check (! tl.hoverNoteShown(), "over a note: no outline");
    hover ({ (float) tl.keyboardArea().getCentreX(), tl.yOfPitch (72) });
    check (! tl.hoverNoteShown(), "over the keyboard: none");
    tl.setVelocityMode (true);
    hover (at (200, 72));
    check (! tl.hoverNoteShown(), "in Velocity: none (a drag there selects)");
    tl.setVelocityMode (false);

    // Past the end: the last chord, G, will hold on to it.
    hover (at (816, 71));
    check (tl.hoverNoteShown() && tl.hoverNoteNow().start == 816 && tl.getTooltip().startsWith ("B3: past the chords, so G will hold on to it."),
           "past the end (beat 9.5), B3: \"" + tl.getTooltip().upToFirstOccurrenceOf (".", true, false) + "\"");
    snapshot (*editor, "editor-roll-outline", fixtures, out, update);
    click (tl, at (816, 71));
    check (notes() == "96+48:76 816+48:71" && now() == "Verse[C:4 G:8]" && p->undoState().undoLabel == "Add note",
           "a click there: the note, and G holds to the end of bar 3 (" + now() + "), one undo step");
    p->undoProgression();
    editor->refreshNow();
    check (notes() == "96+48:76" && now() == "Verse[C:4 G:4]", "undo: the note goes and G is a bar again");
    p->undoProgression();
    editor->refreshNow();

    // A note dragged past the end, and one moved within: only the one past the end holds G on.
    click (tl, at (672, 74));
    const auto b = tl.noteBounds (p->getProgression().melody[0]).getCentre();
    dragMouse (tl, b, b + juce::Point<float> (tl.laneX (1248) - tl.laneX (672), 0.0f));
    check (notes() == "1248+48:74" && now() == "Verse[C:4 G:12]" && p->undoState().undoLabel == "Move note",
           "a note dragged to beat 14: G holds to the end of bar 4 (" + now() + ")");
    p->setProgression (two);
    editor->refreshNow();

    // The ruler: Preview plays from a click; Sync leaves it to the song.
    const auto ruler = [&] (int tick)
    {
        const float x = (float) tl.layout().xOfTick (tick) + 1.0f;
        click (tl, { x, (float) tl.rulerArea().getCentreY() });
        block (*p);
        block (*p);
        return p->playhead.load();
    };
    tl.mouseMove (mouse (tl, { (float) tl.layout().xOfTick (384) + 1.0f, (float) tl.rulerArea().getCentreY() }, {}));
    check (ruler (384) < 0.0 && tl.getTooltip().contains ("Sync mode"), "Sync: a click on the ruler doesn't move anything; the tip says why");
    set (*p, params::syncMode, 1.0f);
    editor->refreshNow();
    check (std::abs (ruler (480) - 5.0) < 1.0e-9, "Preview, stopped: a click at beat 6 puts the playhead there (5 beats in)");
    tl.setSelection (Selection::chord (0, 1));
    editor->refreshNow();
    check (std::abs (ruler (96) - 4.0) < 1.0e-9 && tl.selection().chords.size() == 1,
           "Loop on, G selected: a click before it plays from the loop region's start (beat 5); the selection kept");
    tl.mouseMove (mouse (tl, { (float) tl.layout().xOfTick (96) + 1.0f, (float) tl.rulerArea().getCentreY() }, {}));
    check (tl.getTooltip().startsWith ("Ruler: click to play from there (Preview)"), "the tip in Preview: \"" + tl.getTooltip().upToFirstOccurrenceOf (".", true, false) + "\"");
    set (*p, params::syncMode, 0.0f);

    editor->getTimeline().melodyButton.setToggleState (false, juce::dontSendNotification);
    editor->getTimeline().melodyButton.onClick();
    closeEditor (*p, editor);
}

//==============================================================================
// 1.12: melody lanes.

static void testLanes (const juce::File& fixtures, const juce::File& out, bool update)
{
    std::cout << "== melody lanes (1.12) ==\n";
    LinkMemory mem;
    mem.ready();
    auto p = std::make_unique<ChordZimmerProcessor>();
    p->useLink (&mem);
    p->prepareToPlay (48000.0, 512);
    block (*p);
    ChordProgression two;
    two.sections.push_back (sectionOf ("Verse", "I V", 0));
    two.melody = { { 0, 96, 72, 100, 0 }, { 0, 192, 76, 90, 1 } };
    p->setProgression (two);
    auto editor = openEditor (*p);
    editor->setSize (ChordZimmerEditor::defaultWidth, ChordZimmerEditor::defaultHeight);
    editor->refreshNow();
    auto& tl = editor->getTimeline();
    tl.melodyButton.setToggleState (true, juce::dontSendNotification);
    tl.melodyButton.onClick();
    editor->refreshNow();
    tl.zoomRows (8.0 / tl.rowHeightPx());
    tl.scrollPitches (66 - tl.lowPitch());
    const auto notes = [&]
    {
        juce::String t;
        for (const auto& n : p->getProgression().melody)
            t << (t.isEmpty() ? "" : " ") << n.start << "+" << n.ticks << ":" << (int) n.pitch << "/" << (n.lane + 1);
        return t;
    };
    const auto at = [&] (int tick, int pitch) { return juce::Point<float> (tl.laneX (tick) + 2.0f, tl.yOfPitch (pitch)); };
    const auto tab = [&] (int lane)
    {
        const auto r = tl.laneTabs.getLocalBounds().toFloat();
        return juce::Point<float> (r.getWidth() * ((float) lane + 0.5f) / (float) maxMelodyLanes, r.getCentreY());
    };

    check (tl.laneTabs.isVisible() && tl.melodyLaneShown() == 0 && tl.melodyHandle.getLabel() == "Drag melody: 1 note",
           "the roll shows the tabs, lane 1 picked; Drag melody counts lane 1's note (" + tl.melodyHandle.getLabel() + ")");
    tl.laneTabs.mouseMove (mouse (tl.laneTabs, tab (1), {}));
    check (tl.laneTabs.getTooltip().startsWith ("Lane 2: 1 note, on MIDI channel 3"), "tab 2's tip: \"" + tl.laneTabs.getTooltip().upToFirstOccurrenceOf (",", false, false) + "\"");
    tl.laneTabs.mouseExit (mouse (tl.laneTabs, tab (1), {}));

    // Lane 2's E5 is faint: not a note of the roll's, but the tip names it.
    tl.mouseMove (mouse (tl, at (120, 76), {}));
    check (tl.noteAt (at (120, 76)) < 0 && tl.getTooltip().startsWith ("E4 in lane 2: pick tab 2"),
           "over lane 2's E4: \"" + tl.getTooltip().upToFirstOccurrenceOf (":", false, false) + "\"");
    click (tl, at (120, 76));
    check (notes() == "0+96:72/1 0+192:76/2 96+48:76/1", "a click there adds to lane 1, under lane 2's note: " + notes());
    p->undoProgression();
    editor->refreshNow();

    // Tab 2: the roll edits lane 2.
    click (tl.laneTabs, tab (1));
    editor->refreshNow();
    check (tl.melodyLaneShown() == 1 && (int) p->uiState.getProperty ("melodyLane", -1) == 1 && tl.melodyHandle.getLabel() == "Drag melody: 1 note"
               && tl.melodyHandle.getTooltip().contains ("lane 2 (1 note"),
           "tab 2 picked: saved in the UI state; Drag melody carries lane 2 (" + tl.melodyHandle.getTooltip().upToFirstOccurrenceOf (")", true, false) + ")");
    click (tl, at (384, 79));
    check (notes() == "0+96:72/1 0+192:76/2 384+48:79/2" && p->undoState().undoLabel == "Add note", "a click adds to lane 2: " + notes());
    {
        block (*p);   // the click's preview out of the way
        click (tl, { (float) tl.keyboardArea().getCentreX(), tl.yOfPitch (67) });
        juce::String heard;
        for (const auto meta : block (*p))
            if (meta.getMessage().isNoteOn())
                heard << meta.getMessage().getNoteNumber() << "@" << meta.getMessage().getChannel() << " ";
        check (heard.trim() == "67@3", "the roll's keyboard sounds on lane 2's channel, 3 (" + heard.trim() + ")");
    }
    tl.selectAllNotes();
    check (tl.selectedNotes().size() == 2 && tl.selectedNotes()[0].lane == 1 && tl.selectedNotes()[1].lane == 1, "Select all: lane 2's two notes only");
    snapshot (*editor, "editor-roll-lanes", fixtures, out, update);
    tl.setSelectedNotes ({});
    editor->setSize (ChordZimmerEditor::minWidth, ChordZimmerEditor::defaultHeight);
    editor->refreshNow();
    check (tl.velocityButton.getX() >= 84 && tl.velocityButton.isVisible() && tl.laneTabs.getRight() < tl.melodyHandle.getX(),
           "at the narrowest window the title row still clears TIMELINE (Velocity at x " + juce::String (tl.velocityButton.getX()) + ")");
    editor->setSize (ChordZimmerEditor::defaultWidth, ChordZimmerEditor::defaultHeight);
    editor->refreshNow();

    juce::String error;
    const auto file = p->writeMelodyExport (error, 1);
    MidiSong song2;
    juce::MemoryBlock bytes;
    std::string why;
    const bool read = file.loadFileAsData (bytes) && readMidiFile ((const uint8_t*) bytes.getData(), bytes.getSize(), song2, why);
    check (read && file.getFileName() == "Melody 2.mid" && song2.notes.size() == 2, "Drag melody on lane 2: Melody 2.mid with its two notes");
    p->writeMelodyExport (error, 3);
    check (error == "Nothing to drag: lane 4 is empty.", "an empty lane: \"" + error + "\"");

    // Saved and read back, with the lane picked.
    juce::MemoryBlock state;
    p->getStateInformation (state);
    closeEditor (*p, editor);
    auto q = std::make_unique<ChordZimmerProcessor>();
    q->setStateInformation (state.getData(), (int) state.getSize());
    check (q->getProgression() == p->getProgression() && (int) q->uiState.getProperty ("melodyLane", -1) == 1, "the lanes and the lane picked are saved");
    {
        auto e2 = openEditor (*q);
        e2->refreshNow();
        check (e2->getTimeline().melodyLaneShown() == 1, "opened again: lane 2 picked");
        closeEditor (*q, e2);
    }

    // Playing: lane 1 on channel 2, lane 2 on 3; a Track on Lane 2 takes it over.
    auto t = std::make_unique<TrackProcessor>();
    t->useLink (&mem);
    t->prepareToPlay (48000.0, 512);
    PlayHead head;
    p->setPlayHead (&head);
    t->setPlayHead (&head);
    juce::AudioBuffer<float> audio (2, 512);
    std::vector<int> ch2, ch3, trackOns;
    const auto run = [&] (int blocks, bool withTrack)
    {
        for (int b = 0; b < blocks; ++b)
        {
            juce::MidiBuffer m, tm;
            p->processBlock (audio, m);
            if (withTrack)
                t->processBlock (audio, tm);
            for (const auto meta : m)
                if (meta.getMessage().isNoteOn() && meta.getMessage().getChannel() == 2)
                    ch2.push_back (meta.getMessage().getNoteNumber());
                else if (meta.getMessage().isNoteOn() && meta.getMessage().getChannel() == 3)
                    ch3.push_back (meta.getMessage().getNoteNumber());
            for (const auto meta : tm)
                if (meta.getMessage().isNoteOn())
                    trackOns.push_back (meta.getMessage().getNoteNumber());
            head.advance (512, 48000.0);
        }
    };
    const auto list = [] (const std::vector<int>& v)
    {
        juce::String s;
        for (int n : v)
            s << n << " ";
        return s.trim();
    };
    set (*p, params::play, 1.0f);
    head.ppq = 0.0;
    run (8, false);
    check (list (ch2) == "72" && list (ch3) == "76", "lane 1's C4 on channel 2, lane 2's E4 on channel 3 (" + list (ch2) + " / " + list (ch3) + ")");

    auto* laneParam = t->state.getParameter (trackparams::lane);
    laneParam->setValueNotifyingHost (laneParam->convertTo0to1 (1.0f));
    auto te = std::unique_ptr<ui::TrackEditor> (dynamic_cast<ui::TrackEditor*> (t->createEditor()));
    run (2, true);
    head.ppq = 0.0;
    ch2.clear();
    ch3.clear();
    trackOns.clear();
    run (8, true);
    te->refresh();
    check (list (ch2) == "72" && ch3.empty() && list (trackOns) == "76" && te->isShowing (trackparams::lane),
           "a Track on Lane 2: E4 there, nothing on channel 3, lane 1 still on 2; its Lane shown (" + list (ch2) + " / " + list (ch3) + " / " + list (trackOns) + ")");
    snapshotOf (*te, "track-lane", fixtures, out, update);
    te.reset();
    p->setPlayHead (nullptr);
    t->setPlayHead (nullptr);
}

// 1.13: the built-in sound (Synth.h) in the processor: Off by default in a plug-in and Keys in
// the Standalone; it plays what goes out, the MIDI unchanged; level, bypass, reset and mono;
// saved with the state, not in presets; a long run at small blocks stays finite and in range.
static void testSound()
{
    std::cout << "== built-in sound (1.13) ==\n";
    const auto run = [] (ChordZimmerProcessor& p, int channels = 2, int samples = 512, bool bypassed = false)
    {
        juce::AudioBuffer<float> audio (channels, samples);
        audio.clear();
        juce::MidiBuffer midi;
        if (bypassed)
            p.processBlockBypassed (audio, midi);
        else
            p.processBlock (audio, midi);
        float peak = 0.0f;
        bool finite = true;
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < samples; ++i)
            {
                const float v = audio.getSample (c, i);
                finite = finite && std::isfinite (v);
                peak = std::max (peak, std::abs (v));
            }
        struct Result { float peak; bool finite; std::vector<int> ons; float left, right; };
        return Result { finite ? peak : 99.0f, finite, noteOns (midi), audio.getMagnitude (0, 0, samples), audio.getMagnitude (channels - 1, 0, samples) };
    };

    auto p = std::make_unique<ChordZimmerProcessor>();
    p->prepareToPlay (48000.0, 512);
    check ((int) get (*p, params::sound) == 0 && std::abs (get (*p, params::soundLevel) - 80.0f) < 1.0e-3f,
           "a plug-in starts with the sound Off, its level at 80%");
    run (*p);
    p->previewNote (60, 100, 0.5);
    auto r = run (*p);
    check (r.peak == 0.0f && r.ons == std::vector<int> { 60 }, "Off: a previewed note goes out as MIDI and the audio stays silent");

    set (*p, params::sound, (float) (int) SynthPatch::Keys);
    for (int i = 0; i < 40; ++i) run (*p);   // the note above ends
    p->previewNote (64, 100, 0.5);
    r = run (*p);
    check (r.peak > 0.01f && r.peak <= 1.0f && r.left > 0.0f && r.right > 0.0f && r.ons == std::vector<int> { 64 },
           "Keys: the previewed note sounds in both channels (peak " + juce::String (r.peak, 3) + ") and still goes out as MIDI");
    const float loud = r.peak;

    set (*p, params::soundLevel, 0.0f);
    for (int i = 0; i < 20; ++i) r = run (*p);
    check (r.peak < 1.0e-3f, "level 0%: silent (" + juce::String (r.peak, 5) + ")");
    set (*p, params::soundLevel, 80.0f);

    for (int i = 0; i < 40; ++i) run (*p);
    p->previewNote (67, 110, 4.0);
    run (*p);
    run (*p, 2, 512, true);
    r = run (*p, 2, 512, true);
    check (r.peak == 0.0f, "bypassed: a sounding note fades out within a block, then silence");

    run (*p);
    p->previewNote (67, 110, 4.0);
    run (*p);
    p->reset();
    r = run (*p);
    check (r.peak < 0.05f * loud, "reset() (the host stops processing): silent from the next block");

    p->setBusesLayout ({ {}, { juce::AudioChannelSet::mono() } });
    p->prepareToPlay (44100.0, 512);
    p->previewNote (60, 100, 0.5);
    r = run (*p, 1);
    check (r.finite && r.peak > 0.01f && r.peak <= 1.0f, "a mono output: the sound plays (peak " + juce::String (r.peak, 3) + ")");
    p->setBusesLayout ({ {}, { juce::AudioChannelSet::stereo() } });

    // Playing a progression for 20 s at 64-sample blocks, with the Pad (the loudest): finite, in range.
    p->prepareToPlay (48000.0, 64);
    ChordProgression prog;
    prog.sections.push_back (sectionOf ("Verse", "I vi IV V", 0));
    prog.melody = { { 0, 96, 72, 127, 0 }, { 96, 96, 76, 127, 1 }, { 192, 192, 79, 127, 2 } };
    p->setProgression (prog);
    set (*p, params::sound, (float) (int) SynthPatch::Pad);
    set (*p, params::stack, 3.0f);   // +1&2: three times the notes
    set (*p, params::syncMode, 1.0f);
    set (*p, params::play, 1.0f);
    float worst = 0.0f;
    bool allFinite = true;
    int loudBlocks = 0;
    for (int i = 0; i < 48000 * 20 / 64; ++i)
    {
        r = run (*p, 2, 64);
        allFinite = allFinite && r.finite;
        worst = std::max (worst, r.peak);
        loudBlocks += r.peak > 0.01f ? 1 : 0;
    }
    check (allFinite && worst <= 1.0f && loudBlocks > 48000 * 10 / 64,
           "20 s of the progression stacked +1&2 with the Pad: finite, peak " + juce::String (worst, 3) + ", sounding most of the time");
    set (*p, params::play, 0.0f);
    set (*p, params::stack, 0.0f);

    // Saved with the state; not in presets.
    juce::MemoryBlock saved;
    p->getStateInformation (saved);
    auto restored = std::make_unique<ChordZimmerProcessor>();
    restored->setStateInformation (saved.getData(), (int) saved.getSize());
    restored->applyPreset (PresetManager::factoryTree (1), "Test", "Test");
    check ((int) get (*restored, params::sound) == (int) SynthPatch::Pad && ! params::isPresetParameter (params::sound)
               && ! params::isPresetParameter (params::soundLevel),
           "Sound restores with the state, and a preset leaves it");

    // The Standalone starts with Keys; its saved state still wins.
    juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Standalone);
    auto standalone = std::make_unique<ChordZimmerProcessor>();
    juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Undefined);
    const int startsWith = (int) get (*standalone, params::sound);
    set (*p, params::sound, 0.0f);
    juce::MemoryBlock off;
    p->getStateInformation (off);
    standalone->setStateInformation (off.getData(), (int) off.getSize());
    check (startsWith == (int) SynthPatch::Keys && (int) get (*standalone, params::sound) == 0,
           "the Standalone starts with Keys; a saved state with Off restores Off");

    // 1.14: in the AU (a MIDI FX: Logic ignores its audio) the Sound card isn't shown, Sound
    // stays on the host's list, and nothing sounds even with it set.
    {
        juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_AudioUnit);
        auto au = std::make_unique<ChordZimmerProcessor>();
        juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Undefined);
        au->prepareToPlay (48000.0, 512);
        set (*au, params::sound, (float) (int) SynthPatch::Keys);
        au->previewNote (60, 100, 0.5);
        const auto sounded = run (*au);
        auto editor = openEditor (*au);
        editor->showPerformance (true);
        editor->refreshNow();
        int soundControls = 0, shown = 0;
        std::function<void (juce::Component&)> scan = [&] (juce::Component& c)
        {
            if (auto* pc = dynamic_cast<ui::ParamControl*> (&c); pc != nullptr && (pc->getParamId() == params::sound || pc->getParamId() == params::soundLevel))
            {
                ++soundControls;
                shown += pc->isShowing() ? 1 : 0;
            }
            for (auto* child : c.getChildren())
                scan (*child);
        };
        scan (*editor);
        check (au->hasNoAudioOut() && soundControls == 2 && shown == 0 && sounded.peak == 0.0f && sounded.ons == std::vector<int> { 60 },
               "the AU: the Sound card hidden (" + juce::String (shown) + " of " + juce::String (soundControls) + " controls showing), silent with Sound on Keys, the note still sent");
        closeEditor (*au, editor);
    }

    // A state saved before 1.13 has no Sound: the Standalone stays on Keys, a plug-in on Off.
    auto old = juce::ValueTree::fromXml (*juce::AudioProcessor::getXmlFromBinary (off.getData(), (int) off.getSize()));
    for (const auto* id : { params::sound, params::soundLevel })
        old.removeChild (old.getChildWithProperty ("id", juce::String (id)), nullptr);
    juce::MemoryBlock before;
    juce::AudioProcessor::copyXmlToBinary (*old.createXml(), before);
    standalone->setStateInformation (before.getData(), (int) before.getSize());
    set (*restored, params::sound, (float) (int) SynthPatch::Organ);
    restored->setStateInformation (before.getData(), (int) before.getSize());
    check ((int) get (*standalone, params::sound) == (int) SynthPatch::Keys && (int) get (*restored, params::sound) == 0
               && std::abs (get (*standalone, params::soundLevel) - 80.0f) < 1.0e-3f,
           "a state from before 1.13: the Standalone on Keys at 80%, a plug-in Off");
}

//==============================================================================
// 1.14: the installed Audio Units (MIDI FX, type 'aumi', for Logic), loaded through JUCE's AU host
// as a host loads them: each is a MIDI effect that takes and makes MIDI, at this version; with
// the host's transport running, ChordZimmer's test pattern sends C, Dm, Em… on the beats, every
// note ended; ChordZimmer Track, a second AU in the same process on the same link, plays the bass
// of each chord. Run by Tests/run_auhost.sh after Tools/install.sh (not by run_snapshot.sh: it
// needs the installed AUs).
namespace auhost
{
    struct PlayHead final : juce::AudioPlayHead
    {
        double rate = 48000.0, bpm = 120.0;
        int64_t sample = 0;
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            info.setIsPlaying (true);
            info.setBpm (bpm);
            info.setTimeSignature (TimeSignature { 4, 4 });
            info.setTimeInSamples (sample);
            info.setTimeInSeconds ((double) sample / rate);
            const double ppq = (double) sample / rate * bpm / 60.0;
            info.setPpqPosition (ppq);
            info.setPpqPositionOfLastBarStart (std::floor (ppq / 4.0) * 4.0);
            return info;
        }
    };

    std::unique_ptr<juce::AudioPluginInstance> load (juce::AudioUnitPluginFormat& format, const juce::File& bundle, juce::PluginDescription& desc)
    {
        juce::OwnedArray<juce::PluginDescription> found;
        format.findAllTypesForFile (found, bundle.getFullPathName());
        if (found.isEmpty())
            return {};
        desc = *found[0];
        juce::String error;
        auto p = format.createInstanceFromDescription (desc, 48000.0, 512, error);
        if (p == nullptr)
            std::cout << "  (" << error << ")\n";
        return p;
    }

    // JUCE's AU host stamps the MIDI an AU sends with the wall clock (every event at the block's
    // start), so the test takes the AU's MIDI output itself, with the sample offsets the AU gives,
    // as Logic does.
    struct Heard { int64_t sample; int note; bool on; };
    struct Recorder
    {
        std::vector<Heard> events;
        const int64_t* blockStart = nullptr;
        static OSStatus callback (void* user, const AudioTimeStamp*, UInt32, const MIDIPacketList* list)
        {
            auto& r = *static_cast<Recorder*> (user);
            const MIDIPacket* packet = &list->packet[0];
            for (UInt32 i = 0; i < list->numPackets; ++i)
            {
                // A packet may hold several messages (a chord's notes, all at one sample).
                for (UInt16 at = 0; at + 2 < packet->length; at += 3)
                {
                    const int status = packet->data[at] & 0xf0;
                    if (status != 0x90 && status != 0x80)
                        break;
                    r.events.push_back ({ *r.blockStart + (int64_t) packet->timeStamp, packet->data[at + 1], status == 0x90 && packet->data[at + 2] > 0 });
                    if (std::getenv ("AUHOST_DEBUG") != nullptr)
                        std::cout << "    " << (status == 0x90 ? "on " : "off ") << (int) packet->data[at + 1] << " at " << *r.blockStart << "+" << packet->timeStamp << "\n";
                }
                packet = MIDIPacketNext (packet);
            }
            return noErr;
        }
        bool attach (juce::AudioPluginInstance& p)
        {
            AUMIDIOutputCallbackStruct info {};
            info.midiOutputCallback = callback;
            info.userData = this;
            auto* client = p.getAudioUnitClient();
            return client != nullptr
                && AudioUnitSetProperty (client->getAudioUnitHandle(), kAudioUnitProperty_MIDIOutputCallback, kAudioUnitScope_Global, 0, &info, sizeof (info)) == noErr;
        }
    };

    // Puts a plug-in state (getStateInformation's bytes) into an AU, as a host restoring a project
    // does: the AU's state is a property list with JUCE's state under "jucePluginState".
    bool restoreJuceState (juce::AudioPluginInstance& p, const juce::MemoryBlock& juceState)
    {
        juce::MemoryBlock auState;
        p.getStateInformation (auState);
        CFDataRef bytes = CFDataCreate (nullptr, (const UInt8*) auState.getData(), (CFIndex) auState.getSize());
        CFPropertyListFormat format {};
        auto list = (CFPropertyListRef) CFPropertyListCreateWithData (nullptr, bytes, kCFPropertyListMutableContainers, &format, nullptr);
        CFRelease (bytes);
        if (list == nullptr || CFGetTypeID (list) != CFDictionaryGetTypeID())
            return false;
        CFDataRef value = CFDataCreate (nullptr, (const UInt8*) juceState.getData(), (CFIndex) juceState.getSize());
        CFDictionarySetValue ((CFMutableDictionaryRef) list, CFSTR ("jucePluginState"), value);
        CFRelease (value);
        CFDataRef out = CFPropertyListCreateData (nullptr, list, format, 0, nullptr);
        CFRelease (list);
        if (out == nullptr)
            return false;
        p.setStateInformation (CFDataGetBytePtr (out), (int) CFDataGetLength (out));
        CFRelease (out);
        return true;
    }

    bool setParam (juce::AudioPluginInstance& p, const juce::String& name, float normalised)
    {
        for (auto* param : p.getParameters())
            if (param->getName (64) == name)
            {
                param->setValueNotifyingHost (normalised);
                return true;
            }
        return false;
    }
}

static int runAuHost (const juce::String& version)
{
    std::cout << "== the installed Audio Units (1.14) ==\n";
    const auto dir = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library/Audio/Plug-Ins/Components");
    juce::AudioUnitPluginFormat format;
    juce::PluginDescription zd, td;
    auto zimmer = auhost::load (format, dir.getChildFile ("ChordZimmer.component"), zd);
    auto track = auhost::load (format, dir.getChildFile ("ChordZimmer Track.component"), td);
    check (zimmer != nullptr && track != nullptr, "both AUs load: " + zd.createIdentifierString() + ", " + td.createIdentifierString());
    if (zimmer == nullptr || track == nullptr)
        return 1;
    check (zimmer->isMidiEffect() && zimmer->acceptsMidi() && zimmer->producesMidi() && zd.version == version && zd.manufacturerName == "Alistair Rutherford"
               && zd.name == "ChordZimmer" && zd.category == "MidiEffects",
           "ChordZimmer: a MIDI effect that takes and makes MIDI, " + zd.manufacturerName + " " + zd.name + " " + zd.version + " (" + zd.category + ")");
    check (track->isMidiEffect() && track->acceptsMidi() && track->producesMidi() && td.version == version && td.name == "ChordZimmer Track",
           "ChordZimmer Track: a MIDI effect that takes and makes MIDI, " + td.name + " " + td.version);
    check (zimmer->getParameters().size() >= params::numParameters, "ChordZimmer's parameters: " + juce::String (zimmer->getParameters().size()));

    auhost::PlayHead head;
    for (auto* p : { zimmer.get(), track.get() })
    {
        p->setPlayHead (&head);
        p->enableAllBuses();
        p->prepareToPlay (head.rate, 512);
    }
    const bool testSet = auhost::setParam (*zimmer, "Test pattern", 1.0f);
    const bool partSet = auhost::setParam (*track, "Part", 0.5f);     // Bass
    check (testSet && partSet, "set by name through the AU: ChordZimmer's Test pattern on, the Track's Part to Bass");

    auhost::Recorder zr, tr;
    zr.blockStart = tr.blockStart = &head.sample;
    check (zr.attach (*zimmer) && tr.attach (*track), "the test takes each AU's MIDI output (with its sample offsets)");

    // Runs both, ChordZimmer then the Track, in 512-sample blocks from sample 0.
    const auto play = [&] (double seconds)
    {
        zr.events.clear();
        tr.events.clear();
        head.sample = 0;
        for (int b = 0; b < (int) (head.rate * seconds / 512.0); ++b)
        {
            for (auto* p : { zimmer.get(), track.get() })
            {
                juce::AudioBuffer<float> audio (juce::jmax (2, p->getTotalNumOutputChannels(), p->getTotalNumInputChannels()), 512);
                audio.clear();
                juce::MidiBuffer midi;
                p->processBlock (audio, midi);
            }
            head.sample += 512;
        }
    };
    const auto samplesPerBeat = (int64_t) (head.rate * 60.0 / head.bpm);
    const auto names = [] (const std::set<int>& pcs)
    {
        juce::String t;
        for (int pc : pcs)
            t << (t.isEmpty() ? "" : " ") << juce::MidiMessage::getMidiNoteName (pc, true, false, 4);
        return t.isEmpty() ? juce::String ("nothing") : t;
    };
    // The pitch classes struck in [from, to) beats, and whether every one of them was at `from`'s sample.
    const auto struck = [&] (const std::vector<auhost::Heard>& h, int from, int to, bool& exact)
    {
        std::set<int> pcs;
        for (const auto& e : h)
            if (e.on && e.sample >= from * samplesPerBeat && e.sample < to * samplesPerBeat)
            {
                pcs.insert (e.note % 12);
                exact = exact && e.sample == from * samplesPerBeat;
            }
        return pcs;
    };
    const auto allEnd = [] (const std::vector<auhost::Heard>& h, int& held)
    {
        std::map<int, int> down;
        int stray = 0;
        for (const auto& e : h)
            if (e.on) ++down[e.note];
            else if (--down[e.note] < 0) ++stray;
        held = 0;
        for (auto& [note, n] : down)
            held += n > 0 ? 1 : 0;
        return stray == 0;
    };
    const std::set<int> c { 0, 4, 7 }, dm { 2, 5, 9 }, em { 4, 7, 11 }, f { 0, 5, 9 };

    // 1. Keys: the test pattern presses C, D, E… on the host's beats (24000 samples apart: no
    // block boundary). ChordZimmer's chords land on the beat's sample; the Track, hearing them
    // through the link, follows within the block (TrackEngine.h: keys are followed a block behind).
    {
        play (4.0);
        bool exact = true;
        const auto b0 = struck (zr.events, 0, 1, exact), b1 = struck (zr.events, 1, 2, exact), b2 = struck (zr.events, 2, 3, exact);
        int held = 0;
        const bool ends = allEnd (zr.events, held);
        check (b0 == c && b1 == dm && b2 == em && exact,
               "keys: ChordZimmer's chords on the host's beats, each at the beat's exact sample: " + names (b0) + " | " + names (b1) + " | " + names (b2));
        check (ends && held <= 3 && zr.events.size() >= 8 * 6, juce::String ((int) zr.events.size()) + " note events; every note ends");
        int late = 0;
        std::vector<int> bassPcs;
        for (const auto& e : tr.events)
            if (e.on)
            {
                bassPcs.push_back (e.note % 12);
                const auto beatSample = (e.sample + 511) / samplesPerBeat * samplesPerBeat;   // the beat it follows
                late += std::abs (e.sample - beatSample) >= 512 ? 1 : 0;
            }
        check (bassPcs.size() >= 3 && bassPcs[0] == 0 && bassPcs[1] == 2 && bassPcs[2] == 4 && late == 0,
               "keys: ChordZimmer Track (another AU, the same link) plays each chord's bass within the block: "
                   + juce::String (bassPcs.size() >= 3 ? juce::MidiMessage::getMidiNoteName (bassPcs[0], true, false, 4) + " " + juce::MidiMessage::getMidiNoteName (bassPcs[1], true, false, 4)
                                                          + " " + juce::MidiMessage::getMidiNoteName (bassPcs[2], true, false, 4) : "too few"));
    }

    // 2. The timeline: a progression loaded with the AU's state (as a Logic project restores it),
    // played in Sync. Both AUs strike each bar's chord at its exact sample.
    {
        auhost::setParam (*zimmer, "Test pattern", 0.0f);
        play (1.0);   // the test pattern's last notes end
        ChordZimmerProcessor source;
        ChordProgression prog;
        prog.sections.push_back (sectionOf ("Verse", "I ii iii IV", 0));
        source.setProgression (prog);
        set (source, params::play, 1.0f);
        set (source, params::loop, 0.0f);
        juce::MemoryBlock saved;
        source.getStateInformation (saved);
        const bool restored = auhost::restoreJuceState (*zimmer, saved);
        bool playOn = false;
        for (auto* param : zimmer->getParameters())
            playOn = playOn || (param->getName (64) == "Play" && param->getValue() > 0.5f);
        check (restored && playOn, "the AU takes a state with a progression and Play on (as a saved project)");
        play (16.0);
        bool zExact = true, tExact = true;
        std::set<int> z[4], t[4];
        for (int bar = 0; bar < 4; ++bar)
        {
            z[bar] = struck (zr.events, 4 * bar, 4 * bar + 4, zExact);
            t[bar] = struck (tr.events, 4 * bar, 4 * bar + 4, tExact);
        }
        check (z[0] == c && z[1] == dm && z[2] == em && z[3] == f && zExact,
               "timeline (loaded with the AU's state, Sync): ChordZimmer's I ii iii IV at each bar's exact sample: "
                   + names (z[0]) + " | " + names (z[1]) + " | " + names (z[2]) + " | " + names (z[3]));
        check (t[0] == std::set<int> { 0 } && t[1] == std::set<int> { 2 } && t[2] == std::set<int> { 4 } && t[3] == std::set<int> { 5 } && tExact,
               "timeline: ChordZimmer Track's bass at the same samples: " + names (t[0]) + " | " + names (t[1]) + " | " + names (t[2]) + " | " + names (t[3]));
        int held = 0;
        check (allEnd (zr.events, held) && allEnd (tr.events, held), "timeline: no stray note-offs from either");
    }

    for (auto* p : { zimmer.get(), track.get() })
        p->releaseResources();
    zimmer.reset();
    track.reset();
    std::cout << (failures == 0 ? "\nauhost: all passed\n" : "\n*** auhost: " + std::to_string (failures) + " failure(s)\n");
    return failures == 0 ? 0 : 1;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc >= 3 && juce::String (argv[1]) == "--au-host")
        return runAuHost (argv[2]);
    if (argc >= 2 && juce::String (argv[1]) == "--bench")
        return runBench (argc >= 3 ? juce::String (argv[2]).getDoubleValue() : 20.0);
    if (argc < 3)
    {
        std::cerr << "usage: ChordZimmerSnapshot <fixtures dir> <output dir> [--update | --no-pixels]\n"
                     "       ChordZimmerSnapshot --bench [seconds]\n"
                     "       ChordZimmerSnapshot --au-host <version>\n";
        return 2;
    }
    const juce::File fixtures (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
    const juce::File out (juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]));
    const bool update = argc > 3 && juce::String (argv[3]) == "--update";
    comparePixels = ! (argc > 3 && juce::String (argv[3]) == "--no-pixels");
    fixtures.createDirectory();
    out.createDirectory();

    testSnapshots (fixtures, out, update);
    testTimeline();
    testPalette();
    testUndoAndState();
    testDetect();
    testRealTime();
    testMatch (fixtures, out, update);
    testDragOut();
    testRelations (fixtures, out, update);
    testTemplates();
    testHardening();
    testImport();
    testFollow();
    testNextSlot (fixtures, out, update);
    testGuide (fixtures, out, update);
    testTwoKeys (fixtures, out, update);
    testMelody (fixtures, out, update);
    testLink (fixtures, out, update);
    testRoll (fixtures, out, update);
    testClickAhead (fixtures, out, update);
    testLanes (fixtures, out, update);
    testSound();

    std::cout << (failures == 0 ? "\nsnapshot: all passed\n" : "\n*** snapshot: " + std::to_string (failures) + " failure(s)\n");
    return failures == 0 ? 0 : 1;
}
