# ChordZimmer

A MIDI chord plug-in for macOS, a VST3 for Ableton Live and (since 1.14) an Audio Unit MIDI FX
for Logic Pro, for writing chord progressions: a **chord
palette** by scale degree and complexity, colour-coded by chord family and marked in or out of
key; **borrowing** around the circle of fifths and from parallel modes; a section-based
**progression timeline**; **matching chords to a melody**; **chord relations**; and drag-out to
MIDI clips. It sends MIDI to an instrument (in Live on another track, in Logic on the same
channel strip); a simple built-in sound (1.13) lets you hear it without one.
It's a fork of [ChordMonkey](../chordmonkey). The plan and its status are in [PLAN.md](PLAN.md).

**Version 1.14.0** (2026-12-13: Audio Units for Logic; 1.13.0 added a built-in sound; 1.12.0 added four melody lanes; 1.11.0 added the note outline, notes past the end, and the ruler in Preview; 1.10.0 added "why" explanations; 1.9.0 added the piano roll; 1.8.0 added ChordZimmer Track, a linked companion plug-in; 1.7.0 added the melody lane; 1.6.0 added the two-key palette; 1.5.0 added the guide keyboard; 1.4.0 added Relations lenses; 1.3.0 added the next slot; 1.2.1 made the playing chord stand out; 1.2.0 added Follow; 1.1.0 tuned the MIDI import on real files; 1.0.0 finished PLAN.md's phases). What changed:
[CHANGELOG.md](CHANGELOG.md).

![The ChordZimmer editor in the Night Studio theme](docs/editor.png)

## What it does

- **Palette:** the chords of the palette's key and mode, by degree (columns, headed by their
  numerals in the home key) and complexity (rows: power and sus, triads, 6ths and 7ths, colour,
  extended, altered). Teal: major family; violet: minor; slate: the rest. Filled: every note in
  the home key; a ring: not. Click to hear, drag onto the timeline, double-click to add.
- **Key navigator** (the footer): the home key (Key, Scale), ⌂ Home, ◀ ▶ a fifth down or up to
  borrow, the parallel modes, and a circle-of-fifths dial.
- **Timeline:** sections of chords. Drag a chord or a section's tab to move it (Alt: copy, also
  between sections), drag an edge to resize (snap 1/16 … a bar), click and Shift-click to select
  (the selection is the loop region), right-click for inversion, octave, bass, *Replace with ▸*,
  rename, colour. Undo and redo for every edit (Cmd-Z, Shift-Cmd-Z).
- **Next slot** (the timeline's end): a faded chord with a dashed edge after the last chord
  suggests what comes next, in the home key and never on the root of the chord before it. Click
  to hear it, double-click to add it (the slot moves on), scroll on it for four more,
  right-click for the list. At the end of each 4 bars of a section it closes the phrase: the
  tonic after V, else V.
- **Transport:** Play, Loop, **Sync** (locked to Live's song position from a start bar) or
  **Preview** (its own clock at Live's tempo, also with Live stopped), Start bar, Snap. In Preview,
  click the timeline's ruler to play from there (while stopped, the next Play starts there; with
  Loop on, a click outside the loop region plays from its start).
- **Match** (the footer): turn **Listen** on and play a phrase in, from the keys or a clip on a
  track routed in, or pick notes on the strip: the 8 palette chords that fit best are ranked, on
  the palette too. *Chord from notes* turns any notes into a chord (Set replaces the selected one,
  Add puts it in).
- **Relations** (the palette's title row): for the chord last chosen, each palette chord's
  function (V/vi, IV, rel, sub), notes in common and voice-leading distance, and **Next ▸**, five
  usual follow-ups. The **lens** beside it (1.4) changes what lights: **Function** (the above),
  **Smooth** (chords whose notes move 3 semitones or fewer in all, with P, L and R between
  triads) or **Bold** (borrowed chords, chromatic mediants, bII, the tritone). Next ▸ and the
  timeline's *Replace with ▸* follow the lens. **Why** (1.10): point at a chord while Relations
  is on and the Info View starts with why it lights (or doesn't): "G7 is V7, the dominant of C:
  its B leads up to C, its F falls to E"; in Smooth the voices that move, in Bold where it's
  borrowed from or what makes it a contrast. Point at a Next ▸ chip for why it follows.
- **Follow** (the palette's title row, a tick box): the chord playing, from the timeline or a
  keyboard, is brought into view: the palette scrolls to its row, and steps round the circle of
  fifths to its key when it's borrowed. Once each time the chord changes, so ◀ ▶ stay yours
  while it holds; a chord no palette has lights the nearest one on its root.
- **2 Keys** (the palette, over the row labels): a second band under the palette, its key in
  another mode (the parallel minor under major, major under minor; its label's menu picks any
  mode), the same rows column under column, so you can compare and borrow without switching.
  ◀ ▶ move both; its chords play, drag and add like the rest.
- **Guide** (the top bar, beside Keys): marks each key of the keyboard with its role in the
  chord playing, else the one last clicked or selected: amber the root, teal the 3rd and 5th,
  violet the other chord notes, a dot the rest of the home key. Unmarked keys are out of key, so
  a bassline or a melody over the chord is easy to find.
- **Melody** (the timeline's title row): a melody lane under the chords, on the same time
  scale. Click to add a note (the snap's length), drag to draw it longer, drag a note to move it
  or its right edge to resize it, double-click to delete. Each note is coloured by its role over
  the chord above it, as the guide colours keys: amber the root, teal a chord tone, violet an
  extension, grey in key, rose out of key. It plays with the timeline on MIDI channel 2. Right-
  click for **ghost notes** from a `.mid` (a tune to trace, drawn faint; *Keep ghost notes as
  melody* turns them into notes), and **Drag melody** carries the notes out as a clip of their own.
- **The piano roll** (the melody lane since 1.9): drag its bottom edge for more room (the window
  grows with it); a keyboard down its left (click a key to hear it); the wheel scrolls its pitches,
  Alt+wheel (or pinch with Alt, or Alt-Cmd +/−) zooms them. Select notes with a click, Shift-click
  and a box (Shift-drag on empty space); drag them together (Alt-drag for a copy), drag either
  edge to resize them. With the roll last clicked: Cmd-C / X, Cmd-V at the mouse (an amber mark
  on the roll's top edge shows where), Cmd-D, Cmd-A, Delete, the arrows (a snap step; ↑ ↓ a
  semitone, Shift an octave). **Velocity** (beside Drag melody): drag notes up or down for their
  velocity, and the one held plays at it when you let go. Right-click a note among several
  selected for a **chord from the notes** with it as the root, set over the chord under them or
  added at the marker. Over empty space, an outline shows the note a click would add, coloured by
  its role as it will play. A note you put past the last chord makes that chord hold on to the
  end of the note's bar, so it plays.
- **Melody lanes** (since 1.12): four melodies, picked with the tabs **1–4** beside Drag melody. The
  roll edits the lane picked; the others show faintly in their tab's colour (point at one to see
  its lane). Lane 1 plays on MIDI channel 2, lane 2 on 3, lane 3 on 4, lane 4 on 5, unless a
  ChordZimmer Track set to that lane plays it. Drag melody, Select all, Clear and Keep ghost notes
  act on the lane picked; paste puts notes in it.
- **Drag MIDI** (the timeline's title row): the selection, or everything, as a MIDI clip with the
  section names as markers. And the other way: **Import MIDI…** (beside it) opens a `.mid` and puts
  its chords in at the insertion marker (its markers become sections; drum parts are left out, on
  any channel; a busy arrangement or arpeggios are read a beat at a time); **Open .mid…** on Match
  matches its melody. In the Standalone you can also drop the file on either. (In Live, use the
  buttons: Live keeps a clip's drag to itself, and hides the plug-in window while the Finder is in
  front, so drops don't reach it. Drag a clip to the desktop first to get a file.)
- **Performance** (the footer): strum, velocity, voicing, bass, voice leading, octave, stack, and
  what keys played in do (chords of the home key, Heard, Detect).
- **Sound** (in Performance, since 1.13): a built-in sound that plays what ChordZimmer sends, so
  you hear it before it's routed to an instrument: **Keys** (electric piano), **Pad** (soft
  detuned saws) or **Organ** (drawbars), and a Level. It's Off in the plug-in, so it doesn't
  double the instrument after it, and starts on Keys in the Standalone. The MIDI out is the same
  either way. No samples: it's synthesized.
- **Presets:** the factory presets, your own, and **Templates** (Four Chords, Minor Axis,
  Two-Five-One, Twelve-Bar Blues, Andalusian Cadence, Canon Ground, Fifties, Dorian Vamp), which
  load a key, a scale and a progression to start from.

The Info View along the bottom says what anything under the mouse does.

**ChordZimmer Track** (a second VST3, since 1.8) goes on your melody and bass tracks and follows
the ChordZimmer on the same **Link** (A–D, in ChordZimmer's top bar; A by default). It plays one
part, chosen with **Part**:

- **Melody**: one of ChordZimmer's melody lanes (**Lane** 1–4), on this track (an octave up or
  down if you like), and ChordZimmer stops sending that lane on its own channel. One Track per
  lane gives each melody its own instrument.
- **Bass**: each chord's bass note (its lowest, so a slash chord's bass; or its root) in the octave
  chosen, held, or struck every beat or eighth while the song plays.
- **Fit**: what you play on this track, each note moved to the nearest note of the chord (or of
  ChordZimmer's key).

While ChordZimmer's timeline plays in Sync, the Track runs its own copy of it against Live's clock,
so its notes land on the same sample as the chords. Otherwise (Preview, chords played on the
keys or the palette) it follows what ChordZimmer sounds, a block behind. Its window shows whether
it's following, the chord and key, and a keyboard marking the chord's root and tones. The link is
shared memory on this Mac, so a Track follows a ChordZimmer in another host too; in ChordZimmer, a
teal dot beside Link means a Track follows, a rose one that another ChordZimmer has that letter.

## Build, test, install

Needs Xcode and JUCE 8.0.14 at `~/Development/JUCE` (or `--juce DIR`; for the tests, `JUCE=DIR`).

```bash
Tests/run_tests.sh
```

```bash
Tools/install.sh --validate
```

```bash
Tests/run_snapshot.sh
```

```bash
Tests/run_bench.sh
```

- `run_tests.sh`: the core tests (plain C++, no JUCE): theory, palette, navigator, progression,
  timeline gestures, playback, Match, Relations, export, the melody lane and piano roll, the link and the Track.
- `install.sh --validate`: builds the VST3, the AU and the Standalone, and ChordZimmer Track's
  VST3 and AU (`ChordZimmerTrack.jucer`), (Release, universal), signs them ad hoc, installs them in
  `~/Library/Audio/Plug-Ins/VST3`, `~/Library/Audio/Plug-Ins/Components` and `~/Applications`,
  and runs `pluginval` at strictness 10 on all four plug-ins and `auval` on both AUs.
- `run_auhost.sh` (after `install.sh`): loads the installed AUs through JUCE's AU host, as a host
  does, and checks that ChordZimmer sends chords on the host's beats and that ChordZimmer Track,
  linked to it, plays their bass.
- `run_snapshot.sh`: the editor snapshot test (JUCE): renders the editor against the reference
  images in `Tests/fixtures/snapshot` (`--update` after a deliberate UI change, `--no-pixels` on
  another Mac), scripts the mouse gestures, and checks state, presets, real-time safety (no
  allocation in `processBlock`), damaged states and host edge cases.
- `run_bench.sh`: CPU per instance for 8 instances (PLAN.md's target: under 1%).

CI (`.github/workflows/build.yml`) runs the core tests, the clean install with pluginval, the
snapshot test without pixel comparison, and the benchmark. User presets live in
`~/Music/ChordZimmer/Presets/`.

## In Live

1. Turn on *Use VST3 Plug-In System Folders* (Settings → Plug-Ins) and rescan.
2. Put ChordZimmer on a MIDI track, and an instrument on another with *MIDI From: <that track> →
   ChordZimmer*. Arm that track, or set its Monitor to *In*, to hear ChordZimmer while Live is
   stopped (Preview, the palette).
3. Open the plug-in window, pick a key (the footer) or a template (the presets), and drag or
   double-click chords onto the timeline. Play in Sync follows Live's transport; Preview plays on
   its own.
4. Drag *Drag MIDI* onto a track for a clip, or record the instrument track while it plays.
5. For a melody or bass part: put **ChordZimmer Track** on another MIDI track, pick its Part, and
   give an instrument track *MIDI From: <that track> → ChordZimmer Track*. Its Link letter has to
   match ChordZimmer's (both A at first).

Notes:

- After installing a new version, quit and restart Live: it keeps the old plug-in loaded until it
  quits.
- A ChordZimmer saved in a set keeps that set's list of automatable parameters: one saved before a
  version that added parameters (Listen, in Phase 5) doesn't show the new ones until the device is
  put in again.
- Live hides plug-in windows while it isn't the front app.

## In Logic Pro

Since 1.14 both plug-ins are also Audio Units of the MIDI FX kind, for Logic's MIDI FX slot.
(Live doesn't list AU MIDI effects; it uses the VST3s.)

1. Install (`Tools/install.sh`, or copy the two `.component` bundles to
   `~/Library/Audio/Plug-Ins/Components`), then start Logic: it checks new Audio Units as it
   starts (Settings → Plug-in Manager lists them).
2. Make a Software Instrument track with the instrument you want. In its channel strip, click the
   **MIDI FX** slot above the instrument and pick Audio Units → Alistair Rutherford →
   **ChordZimmer**. The instrument plays what ChordZimmer sends.
3. Open ChordZimmer's window and write as in Live; Play in Sync follows Logic's transport.
4. For a melody or bass part: on another Software Instrument track, put **ChordZimmer Track** in
   the MIDI FX slot, on ChordZimmer's Link letter, and pick its Part.

Notes:

- ChordZimmer's melody lanes go out on MIDI channels 2–5, to the same instrument as the chords
  unless a ChordZimmer Track takes them; most Logic instruments play every channel.
- In the AU the **Sound** card isn't shown: Logic plays a MIDI FX's MIDI through the instrument
  and ignores its audio.
- Not yet tried in Logic itself (it isn't installed where 1.14 was made): the AUs pass `auval`
  and `pluginval` and are tested in JUCE's AU host. Logic may process a track's MIDI FX only
  while the track is selected or record-enabled, or has a region playing: if ChordZimmer is
  silent while stopped, select its track.

## Licence

Apache License 2.0 ([LICENSE](LICENSE)). The embedded fonts, Space Grotesk and Inter, are under
the SIL Open Font License 1.1 ([Resources/Fonts](Resources/Fonts)).
