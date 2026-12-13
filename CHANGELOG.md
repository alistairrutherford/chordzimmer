# Changelog

## 1.14.0 (2026-12-13): Audio Units for Logic

Published as a GitHub release, as a universal macOS zip with both plug-ins as VST3 and AU, and
the Standalone (signed ad hoc, not notarized).

- **ChordZimmer and ChordZimmer Track as Audio Units** for Logic Pro: MIDI FX (type `aumi`), in
  a Software Instrument track's MIDI FX slot, above its instrument, which plays what they send.
  The same code and parameters as the VST3s; a project saves and restores them the same way.
  The Track links to ChordZimmer as in Live (the link's shared memory spans formats).
- In the AU the **Sound** card isn't shown, and the built-in sound stays off: Logic plays a MIDI
  FX's MIDI through the instrument and ignores its audio.
- Live doesn't list AU MIDI effects, so it shows only the VST3s, as before.
- `Tools/install.sh` builds and installs both `.component` bundles in
  `~/Library/Audio/Plug-Ins/Components`; `--validate` runs pluginval (strictness 10) on them too,
  and `auval -strict`. New `Tests/run_auhost.sh`: loads the installed AUs through JUCE's AU host,
  takes their MIDI with the sample offsets they give (as Logic does), and checks ChordZimmer's
  chords on the host's beats at their exact samples (from keys and from a timeline restored with
  the AU's state, in Sync) and ChordZimmer Track's bass following them over the link. The
  snapshot test checks the AU build's hidden Sound card.
- Not yet tried in Logic itself.

## 1.13.0 (2026-12-13): a built-in sound

Published as a GitHub release, as a universal macOS zip with both plug-ins and the Standalone
(signed ad hoc, not notarized).

- **Sound** (a new card in Performance): a built-in synth plays what ChordZimmer sends (the
  chords, the melody lanes, the previews and notes passed through) into its stereo output, so
  it can be heard before it's routed to an instrument. **Keys**: an electric piano that decays
  while held, longer low down. **Pad**: three detuned saws through a soft low-pass, a slow
  swell and a long release. **Organ**: four sine drawbars, held at full. **Level** 0–100%.
- **Off in the plug-in, Keys in the Standalone**: in a DAW the instrument after ChordZimmer plays
  the MIDI, so the sound would double it; the Standalone has no instrument, so it starts on Keys.
  A saved state keeps what was picked (a Standalone state saved before 1.13 opens on Keys);
  presets don't change it.
- 32 notes at once (a 33rd replaces the oldest, faded in 3 ms so it doesn't click); the sustain
  pedal holds; All Notes Off, a patch change, host bypass and a host reset silence it at once.
  The MIDI that goes out doesn't change. No samples, no allocation or locks while playing.
- Two host parameters, **Sound** and **Sound level**, appended (30 in all).
- `test_synth` (new: silence, each patch at its pitch at 44.1–192 kHz, the decay, swell and
  hold, note-off, the pedal, channels, All Notes Off, a patch change, 40 notes, and the same
  samples at any block size); the snapshot test (Off and Keys in the processor, the MIDI
  unchanged, level 0, bypass, reset, a mono output, 20 s of a stacked progression at 64-sample
  blocks, the state and presets, the Standalone's default, a state from before 1.13), with the `editor-performance`
  reference re-recorded for the Sound card.

## 1.12.0 (2026-12-13): melody lanes

Published as a GitHub release, as a universal macOS zip with both plug-ins and the Standalone
(signed ad hoc, not notarized).

- **Four melody lanes**: tabs 1–4 beside Drag melody pick the lane the piano roll edits. The other
  lanes show faintly in their tab's colour, and the hover text names a faint note's lane; a click
  there adds to the lane picked. A tab with notes has a dot; its hover text gives the count and
  channel. The lane picked is saved with the plug-in. Each lane holds up to 512 notes, and notes of
  one pitch may overlap in different lanes.
- **Each lane on its own channel**: lane 1 on MIDI channel 2 (as before), lane 2 on 3, lane 3 on 4,
  lane 4 on 5. The roll's previews (its keyboard, a note dragged or let go) sound on the lane
  picked's channel too.
- **ChordZimmer Track's Lane**: with Part on Melody, Lane 1–4 picks the lane it plays. ChordZimmer
  stops sending that lane only, so one Track per lane gives each melody its own instrument. Sets
  saved before 1.12 open on Lane 1.
- The roll's edits act on the lane picked: Select all, the box, Clear lane (was Clear melody),
  Keep ghost notes, paste. **Drag melody** carries the lane picked (`Melody.mid` for lane 1,
  `Melody 2.mid` …).
- Saved text: a melody all in lane 1 is written as before (`czp2`), so it still opens in 1.7–1.11;
  with a note in another lane it's `czp3`, each melody token with its lane. The link's shared
  memory changes layout, so ChordZimmer and ChordZimmer Track must both be 1.12.
- `test_lanes` (new: lanes side by side, the saved text and its strict reading, the edits that take
  a lane, the Timeline, playback of each lane on its channel and a lane switched off, at every
  block size); `test_link` (a Track on Lane 2 while ChordZimmer keeps lane 1); the snapshot test
  (the tabs, a faint note's text, adding in each lane, Select all, the drag-out file, saving the
  lane picked, the narrowest window, a Track on Lane 2), with new `editor-roll-lanes` and
  `track-lane` references.

## 1.11.0 (2026-12-13): the outline, notes past the end, the ruler

Published as a GitHub release, as a universal macOS zip with both plug-ins and the Standalone
(signed ad hoc, not notarized).

- **The note a click would add**: over empty space in the piano roll, an outline at the snap and
  the pitch under the mouse, in the colour of its role as it will play; the hover text names it
  ("E4: a chord tone of C. Click to add it…"). Not over a note, the keyboard, or in Velocity.
- **Notes past the end play**: a note the roll puts past the last chord (added, drawn, moved,
  copied, resized, pasted, nudged) makes the last chord hold on to the end of the bar where the
  note ends, in the same undo step, as far as a chord can (16 bars). Past the end the outline
  and hover text say so ("B3: past the chords, so G will hold on to it"). Older notes past the
  end, and ghost notes kept as melody, leave the chords alone.
- **The ruler in Preview**: a click on the timeline's ruler plays from there, on the snap; while
  stopped, the playhead moves there and the next Play starts there. With Loop on, a click outside
  the loop region plays from its start; the selection is kept. In Sync mode the song decides, and
  the hover text says so. A mark on the ruler shows where a click goes.
- `holdForMelody` and `melodyRoleHeld` (`Melody.h`), `ProgressionPlayer::locate` and
  `ChordEngine::requestLocate`, tested in `test_roll` and `test_player` (locate while playing, while
  stopped, outside the loop region, past the end; Sync ignoring it; at every block size); the
  snapshot test hovers, clicks past the end, undoes, drags a note past the end and clicks the
  ruler in both modes, with a new `editor-roll-outline` reference.

## 1.10.0 (2026-12-12): why

Published as a GitHub release, as a universal macOS zip with both plug-ins and the Standalone
(signed ad hoc, not notarized).

- **Why**: while Relations is on, pointing at a palette chord puts one line before its notes in
  the Info View, saying why it is lit against the focus, or why not, in the lens:
  - **Function**: the dominant ("G7 is V7, the dominant of C: its B leads up to C, its F falls to
    E"; secondary ones as V7/vi), the subdominant (the plagal close; in minor, "its Ab falls a
    semitone to G"), the relative (the notes and key signature shared), the tritone sub (the
    dominant's tritone, the root a semitone above), else the notes in common.
  - **Smooth**: the voices that move ("C is Am's relative (R): only A moves down a tone to G"),
    voices added or dropped, or how far past 3 semitones.
  - **Bold**: the mode a chord is borrowed from and the notes the home key hasn't, or what makes
    it a chromatic mediant, bII or tritone away.
- Pointing at a **Next ▸** chip says why it is suggested: the usual move between the two degrees
  and the root's motion ("vi → ii is a usual move in C major: the root falls a 5th…"), a
  secondary dominant resolving, a borrowed chord going home; Smooth: the voices' moves.
- Notes are spelled in each chord's own key (E7's leading note is G#, C#7's 3rd E#), its altered
  tones by interval (Edim's 5th is Bb, C+'s G#); a shared tritone as the focus has it.
- `core/model/Why.h` (`whyRelated`, `whyNext`, JUCE-free) with `test_why` (hand-worked lines in
  each lens, then every cell and Next chip of 16 home keys and scales in all three lenses, over
  24,000 lines, each a sentence of at most 200 characters). The snapshot test points at cells and
  a chip and reads the Info View; a new `editor-why` reference.

## 1.9.0 (2026-12-12): the piano roll

- The melody lane becomes a **piano roll** (`ui/PianoRoll.cpp`). Its height (76–420 px, 140 at
  first) is dragged at its bottom edge and saved with the plug-in; the window grows or shrinks
  with it. A keyboard down its left edge, the Cs named; a click plays the key on channel 2. The
  wheel scrolls its pitches (sideways or with Shift: the timeline), Alt+wheel, Alt+pinch and
  Alt-Cmd +/− zoom them (4–22 px a semitone); it fits the notes when shown or after ghost notes.
- **Selection** of many notes: click, Shift- or Cmd-click (adds or takes away), a box (Shift- or
  Cmd-drag on empty space; any drag on empty space in Velocity), Cmd-A, Escape. Dragging a
  selected note moves them all (Alt: copies them), on the snap grid and in pitch; either edge
  resizes them all (the start edge snaps to the grid, the ends are kept). Each is one undo step.
- With the roll last clicked: **Cmd-C / X / V** (pasted at the mouse's snapped tick, marked by an
  amber mark on the roll's top edge, pitches as copied; else right after the copied notes),
  **Cmd-D** (right after them), **Delete**, the **arrows** (a snap step; ↑ ↓ a semitone, Shift an
  octave). A click on the chords hands the keys back to them.
- **Velocity** (the title row): notes show their velocity as a bar and number; dragging one up or
  down changes the selection's velocity (Shift: finer), and the held note plays at its new
  velocity on release (`ChordZimmerProcessor::previewNote`, channel 2, from the audio thread
  through a FIFO). Out of it, a note's brightness follows its velocity.
- **Chord from notes**: right-click a note among two or more selected: *Set <chord> over the chord
  under them* (the chord under the first note, its bass the lowest note's) or *Add <chord> at the
  marker*, the note clicked as the root (`chordFromMelodyNotes`, on `chordFromNotes`).
- Core: `Melody.h` gains group edits that keep the lane's rules (no overlaps, ranges, the note
  limit): `moveMelodyNotes`, `duplicateMelodyNotes`, `resizeMelodyNotes`, `changeMelodyVelocity`,
  `removeMelodyNotes`, `melodyNotesIn`, `copyMelodyNotes`/`pasteMelodyNotes`, with `test_roll`.
  The snapshot test drives the roll (height and window, wheel and zoom, Shift-click, group move,
  Alt-copy, copy and paste at the mouse, start edges, box, Velocity with the note heard, arrows,
  Delete, chord from notes, the keyboard, Cmd-A) with two new references.

## 1.8.0 (2026-12-12): ChordZimmer Track

- **ChordZimmer Track**, a second VST3 (`ChordZimmerTrack.jucer`, `Source/track`), for melody and
  bass tracks. It follows the ChordZimmer on its **Link** (A–D) and plays one **Part**:
  **Melody** (the melody lane, Octave −3…3; ChordZimmer stops sending it on channel 2 while a Track
  plays it, and takes it back 1.5 s after none does), **Bass** (each chord's bass or root note in
  Octave C−1…C4, Hold, Beats or Eighths, Velocity), or **Fit** (notes played on the track moved to
  the nearest note of the chord or the key, the lower one on a tie; each note-off follows its
  note). Channel sets its output channel. Not linked, Link Off or Enable off: notes pass through.
- In Sync the Track runs its own `ProgressionPlayer` on ChordZimmer's timeline against its own
  host clock, so its chord lines fall on the same samples; otherwise it follows the chord
  ChordZimmer sounds (Preview, the keys, the palette) from the start of the next block.
- Its window: Link, Part and the part's controls, whether it's following ("in time with its
  timeline" or "the chords it plays") or which letter to set on ChordZimmer, the chord and key
  now, and a keyboard (C1–B5) marking the root, the chord's tones, the key, and the notes playing.
- ChordZimmer: a **Link** parameter (Off, A–D; A by default; not in presets) in the top bar, with a
  teal dot while a Track follows and a rose one when another ChordZimmer already leads the letter.
- The link is POSIX shared memory (`core/engine/SharedLink.h`), one object per user, so it works
  across plug-in binaries and processes; `core/engine/LinkHub.h` holds the layout: per letter, an
  owner with a heartbeat (a leader silent for 1.5 s is replaced), the score (timeline, key, scale,
  Play, Sync, Loop, Start bar) and the live chord in seqlocks, written lock-free from the audio
  thread. `core/engine/TrackEngine.h` is the Track's engine.
- `test_link` (claims, takeover, torn reads under a writer thread, two mappings of one name, and
  a Track following `ChordEngine` under the fake host at every block size: Bass on the leader's
  samples across loops, Melody with the leader going quiet, Fit to chord and key, keys, the leader
  going, Link Off). The snapshot test links a ChordZimmer and a Track in one process (on a link of
  its own) with three Track references; the editor references redrawn for the Link control.
  `install.sh` builds and installs both, `run_validation.sh` validates both.

## 1.7.0 (2026-12-12): the melody lane

- **Melody** (a button in the timeline's title row, saved with the plug-in, off at first) opens
  a lane under the chord blocks, on the timeline's time scale; the window grows by the lane's
  height so the palette keeps its rows. Click empty space for a note of the snap's length at the
  pitch clicked, drag to draw it longer; drag a note to move it (on the snap grid, and in pitch),
  its right edge to resize it; double-click or Delete removes it. Each edit is one undo step.
  The pitch range fits the notes (15 semitones at least), with the Cs labelled.
- Each note is coloured by its role over the chord beneath its start, in the guide keyboard's
  colours: **amber** the root, **teal** a chord tone, **violet** an extension, **grey** in the
  home key, **rose** out of it. Pointing at a note says so ("D4, 2 beats: in the key, outside Am").
- The melody plays with the timeline on **MIDI channel 2**, past the chord effects, in Sync and
  Preview, looped or once: a note starts on its tick, ends at its end or where playback wraps,
  jumps or stops; a locate into a note leaves it silent until it comes round.
- **Ghost notes**: the lane's right-click menu (*Ghost notes from MIDI…*) or a `.mid` dropped on
  the lane (from the bar it lands on) brings a file's notes in faint, drums left out (as Import
  MIDI finds them), to trace over; *Keep ghost notes as melody* turns them into notes, *Clear
  ghost notes* and *Clear melody* empty them. Ghost notes don't play or export.
- **Drag melody** (beside Melody): the melody as a MIDI clip of its own, from the timeline's start.
- The melody and ghost notes are saved with the progression: its text is `czp2` with `M:` and
  `G:` tokens when there are any, and stays `czp1` (readable by older builds) when there aren't.
- `core/model/Melody.h` (the notes, their edits, `ghostsFromSong`, `melodyRole`, `renderMelody`),
  `core/engine/MelodyPlayer.h` (playback from the spans of timeline the `ProgressionPlayer` now
  records each segment), `TimelineLayout::tickOfX`; `test_melody` (the text, the edits, ghost
  notes, roles, the drag-out, x and tick, and playback under the fake host at every block size).
  The snapshot test's melody checks (drawing, moving, resizing, Delete and undo, ghost notes,
  Drag melody, saved and restored) and an `editor-melody` reference; the Info View scan runs
  with the lane shown; the other references redrawn for the new button.

## 1.6.0 (2026-12-12): the two-key palette

- **2 Keys** (a button over the row labels, saved with the plug-in, off at first) splits the
  palette into two bands: the palette's key as before, and under it the same key in another
  mode, the same rows column under column and scrolled together (two rows a band at the default
  size, the triads and the row above). The second band's label names it and opens a menu:
  **Parallel** (Natural Minor under a major-family scale, Major under anything else) or any
  scale. ◀ ▶ and the dial move both bands; numerals and in-key marks stay against the home key.
- Its chords do all the palette's do: click to hear (and set the Relations focus), drag to the
  timeline, double-click or right-click to add; Relations tag them too. Match ranks the first
  band only. Orbs too small for two lines show the chord's name alone.
- `secondScaleFor`, `secondScaleChoice` and `secondContext` in `core/theory/TwoKeys.h`, with
  `test_twokeys` (worked out by hand); `PalettePanel::CellRef` gained a `band`. The snapshot
  test's two-key checks and an `editor-two-keys` reference; the Info View scan points at the
  second key's label too; the other references redrawn for the new button.

## 1.5.0 (2026-12-12): the guide keyboard

- **Guide** (a button beside Keys, saved with the plug-in, off at first) marks every key of the
  keyboard with its role in the chord playing (the timeline's, else the notes sounding: three
  pitch classes or more), else in the chord last clicked or selected (else the home tonic):
  a band along the key's foot, **amber** for the root, **teal** for the 3rd and 5th (a sus
  chord's 2nd or 4th, a diminished or augmented 5th when there's no perfect one), **violet**
  for the other chord notes (6ths, 7ths, 9ths …); a dim dot for the rest of the home scale;
  nothing out of key. The octave labels move up above the band.
- `GuideRole` and `guideRoles` in `core/theory/Guide.h`, with `test_guide` (every role string
  worked out by hand); the snapshot test's guide checks (off at first, the tonic, a palette
  click, the timeline's chord while playing, saved and restored) and an `editor-guide`
  reference; the other references redrawn for the new button.

## 1.4.0 (2026-12-12): Relations lenses

- **A lens for Relations:** a menu button beside the Relations toggle (saved with the plug-in,
  Function at first) chooses what lights on the palette and what Next ▸ and the timeline's
  *Replace with ▸* offer:
  - **Function**, as before: V/x, IV/x, the relative, the tritone sub, two notes in common.
  - **Smooth**, voice leading: chords whose notes move 1–3 semitones in all from the focus;
    triads one move apart are tagged **P** (C–Cm), **L** (C–Em) and **R** (C–Am). Next ▸ is the
    home palette's nearest triad, 7th or maj7 on each root (after C: Em Am7 Fmaj7 G Dm7).
  - **Bold**, contrast with a thread back: **mix** (out of the home scale but in one of its
    parallel modes on the home key: Fm, Ab, Bb in C major), **med** (a chromatic mediant: same
    quality, root a 3rd away, at most one note in common), **bII** and **tt** (the same quality
    a tritone away). Next ▸ looks across the parallel modes and every key round the circle
    (after C: Edim Fm Ab E Db); *Replace with ▸* says where each comes from ("borrowed from C
    Mixolydian").
- In Smooth and Bold, *Replace with ▸* lists at most 8 of the lens's chords, then the usual
  substitutes (a 3rd below and above, parallel, sus …), then more of the lens's if there's room.
- The next slot keeps Function's suggestions in every lens.
- `RelationLens`, `smoothRelationTo`, `boldRelationTo` and the lens arguments of
  `paletteRelations`, `nextChords` and `replacementsFor` in `Relations.h`; `Relation::related()`
  now reads a `highlighted` flag set by each lens. `test_relations`' lens checks (by hand), the
  snapshot test's lens checks and the `editor-relations-smooth` reference; the other references
  redrawn for the new button.

## 1.3.0 (2026-11-29): the next slot

Published as a GitHub release, as a universal macOS zip (signed ad hoc, not notarized).

- **The next slot:** a faded chord with a dashed edge after the timeline's last chord suggests
  what comes next. Click it to hear it, double-click to add it (the slot then moves on after
  it), scroll up or down on it for the other four, right-click for the list; a palette chord
  dropped on it goes there. Its dots show which of the five it is. The suggestions are always
  in the home key and never on the root of the chord before (or after) them. They start from
  Next ▸'s list for the chord before, with three rules on top: in the bar that ends each 4
  bars of a section it closes the phrase (the tonic after V or vii°, else V); otherwise the chord
  two back isn't first (C G suggests Am before C); and on an empty start, I vi IV V ii. It
  stays at the end, so selecting a chord never moves the others.
- **Next ▸** (Relations) no longer suggests a chord on the focus's own root: after Cm or C7 in
  C major, C isn't offered.
- `core/model/NextSlot.h` (`nextSlotAt`, `slotSuggestions`), room for the slot in
  `TimelineLayout` (`TimelineGhost`), `test_next`; the snapshot test's next-slot checks and the
  `editor-next` reference.

## 1.2.1 (2026-11-25)

The first version published as a GitHub release, as a universal macOS zip (signed ad hoc, not
notarized).

- **The chord playing stands out on the palette:** its button grows a little, with an amber ring
  and an amber glow behind it, steady between beats (so a keyboard's chord shows as clearly as
  the timeline's) and brighter on each beat. Before, only its own glow and a faint wash pulsed.
  When it's also Relations' focus, the white focus ring goes outside the amber one.

## 1.2.0 (2026-11-25): Follow

- **Follow**, a tick box in the palette's title row (saved with the plug-in, off at first):
  the chord playing is brought into view. It's the timeline's chord while it plays, else the
  notes sounding from a keyboard (a MIDI keyboard, keys playing chords, the on-screen keys;
  three pitch classes or more). The palette scrolls to its row and, when it's borrowed, steps
  round the circle of fifths (nearest first, keeping its mode) to the key that holds it. A
  chord no palette has lights the nearest cell on its root with the same 3rd, in the nearest
  palette that has one. It acts once each time the chord changes, so ◀ ▶ and the scroll stay
  yours while a chord holds.
- `core/theory/Follow.h` (`followSpot`, `followOrder`) and `test_follow`; the snapshot test
  plays a borrowed chord, a 7th chord out of view and a keyboard chord with Follow on.
- A tick box in the Night Studio style (`LookAndFeel::drawToggleButton`).

## 1.1.0 (2026-11-25): MIDI import on real files

Found by running 71 real files through the import (`Tools/import_report.cpp`): Ableton's
Expressive Chords pack, exported clips from Live, and multi-track songs.

- **Drum parts are found on any channel.** Live exports every clip on channel 1 and names the
  track after the clip, so 1.0 turned a drum clip into dozens of tiny chords (F#5, D7b5 …). A
  part is drums when it's on channel 10, its track is named drum… or perc…, or it plays like a
  kit (short notes, mostly on the kick-to-ride keys, a hi-hat with a kick or snare, or kick and
  snare struck together). The Info View says when a file is all drums.
- **Busy files are read a beat at a time.** In a full arrangement every arpeggio or melody note
  started a new chord (a 13-track song gave 440 half-beat chords, 184 of them dropped at the
  256 limit); arpeggios gave almost none. Now, when most chords would be shorter than a beat,
  or most notes fall outside chords while several sound together, the chords are read from
  what sounds in each beat, neighbouring beats of one chord merged, passing notes left out:
  the same song reads Am Bm C6 D6 | Cmaj7 D Em … in 147 chords. Block chords keep the onset
  reading, which keeps their voicing and bass changes. The Info View says which was used.
- Neighbouring chords that come out the same merge into one.
- `Tools/import_report.cpp`: what the import makes of any `.mid` files, to judge it on real
  material; fixtures `live_drums.mid`, `live_band.mid` and `busy_comp.mid`.

## 1.0.0 (2026-11-25)

The first release: every phase of PLAN.md §6 (0–9), checked in Ableton Live 12. The phases
below say what each one added.

- **Palette** by scale degree and complexity, colour-coded, in-key filled and out-of-key
  hollow; **borrowing** around the circle of fifths and from parallel modes.
- **Timeline** of sections and chords: drag in from the palette, resize, move, Option-drag to
  copy, undo; plays in time with Live (Sync) or on its own (Preview), loops the selection.
- **Match** a melody (Listen, the note picker, or a `.mid`) against the palette, and **Chord
  from notes**; **Chord Relations** (what comes next, what can replace a chord).
- **Drag MIDI** of the selection into Live as a clip; **Import MIDI…** of a `.mid`'s chords
  into the timeline; factory template progressions on the preset menu.

### Fixed since Phase 9

- A chord's **Inversion** menu offers only the inversions it has (a triad: root position, 1st
  and 2nd).
- Walked six fifths down, the palette reads **Gb** (Cb, Db …), not F#, and its header says
  "6 fifths down", not "up".
- **MIDI import** leaves out channel 10 (General MIDI's drums); the Info View says so.
- Tests: `band_drums.mid` (a piano and drums) joins the import fixtures.

## Phase 9, MIDI files in (in 1.0.0)

PLAN.md §6, Phase 9 (the optional one).

- **Drop a .mid on the timeline:** its chords go in where it lands, as one undo step. Chords
  are found as Detect finds them (struck together or rolled, three notes or a power chord, a
  rhythm on one chord counted once, a melody line on top left out) and named with their
  inversions and bass notes. The file's markers become sections (so a Drag MIDI export comes
  back as it was), else one section named after the file. The Info View says what came in.
- **Drop a .mid on Match:** its melody (the notes outside its chords) is what's matched, until
  Clear; picked notes still win.
- **Import MIDI…** (the timeline's title row, and its empty space's menu) and **Open .mid…**
  (Match) do the same through a file chooser: in Live, drops don't reach the plug-in window
  (Live keeps a clip's drag to itself, and hides the window while the Finder is in front).
- Tests: `test_import` on nine fixture files written by `Tools/gen_import_fixtures.py`; the
  snapshot test drops files on the timeline and on Match.

## Phase 8, hardening and install (in 1.0.0)

PLAN.md §6, Phase 8.

- **Templates** in the presets (a new category, after the existing presets, whose program
  numbers stay): Four Chords, Minor Axis, Two-Five-One, Twelve-Bar Blues, Andalusian Cadence,
  Canon Ground, Fifties and Dorian Vamp. Each loads a key, a scale and a progression of named
  sections; the other presets leave the timeline alone.
- **Benchmark** (`Tests/run_bench.sh`): 8 instances, idle, the timeline in Sync, everything on,
  Preview, Listen and Detect at 32/128/512-sample blocks; the worst mean is about 0.2% of a core
  per instance (the target is under 1%).
- **Hardening checks** in the snapshot test (ChordMonkey's, for the timeline): no allocation in
  `processBlock` with everything on while the timeline plays and is edited, previews start and
  Listen toggles; damaged saved states (random bytes; NaN, infinite and junk values; a broken
  progression, workspace and UI); zero-length, 8192-sample and mono blocks, bypass, the host's
  all-notes-off during Preview, a reset and a sample-rate change, SysEx, an input flood; 64
  instances.
- **CI** also runs the snapshot test (without pixel comparison) and the benchmark;
  `Tests/snapshot_build.sh` builds the snapshot app against a JUCE elsewhere.
- **README** rewritten: what it does, building and testing, using it in Live.

## Phase 6, Chord Relations (in 1.0.0)

PLAN.md §6, Phase 6; §3.5.

- **Relations** (a toggle in the palette's title row): for the chord last clicked in the palette
  or selected on the timeline (the home tonic until then), every palette chord shows how it
  relates: its **function** as an amber tag (V/vi and V7/vi for a dominant, IV/vi or iv/vi for a
  subdominant, rel for the relative major or minor, sub for a tritone substitute), its **notes in
  common** as dots, and its **voice-leading distance** (the fewest semitones the voices move) as
  a number. Chords with no function and under two notes in common fade; the focus has a white
  ring.
- **Next ▸** beside the toggle: five chords that usually follow the focus, from a transition table
  of our own (one for major homes, one for minor); a secondary dominant suggests its target
  first. Click to hear, double-click to add at the insertion marker.
- **Replace with ▸** in a timeline chord's right-click menu: its substitutes (a 3rd below and
  above, parallel, sus, the 9th, the 7th, tritone sub), then the palette chords sharing two or
  more notes with it, nearest first. One undo step.
- Tests: `test_relations` (C major and A minor worked out by hand: functions, common tones,
  distances, Next, Replace with); the snapshot test checks the focus from the palette and the
  timeline, Next and Replace with, with a new reference image (`editor-relations`).

## Phase 7, the selection's drag-out (in 1.0.0)

PLAN.md §6, Phase 7; §3.7.

- **Drag MIDI** (the timeline's title row): drag it into a track, or the Finder, for a MIDI clip
  of the selection: the chords and sections selected, back to back in order, or the whole
  progression when nothing is selected. It plays the chords as ChordZimmer would (voicing, bass,
  strum, velocity), at the host's tempo and meter; hold Alt for the chords without strum. The
  file is named after its sections and the key (`Verse-Chorus_C.mid`; one chord: `Dm7_C.mid`),
  and the section names are MIDI markers at their starts. The handle says what it holds.
- **Changed:** **Listen** is now saved with the state (still not in presets): leaving it out made a
  restore keep whatever value it had, which pluginval's state test caught.
- **Removed:** the workspace pattern's drag-out from the processor (it has had no control since
  Phase 4).
- MIDI files: markers are written (and read back).
- Tests: `test_render` checks what a drag-out holds, its name, the markers through the file, and
  that a selection's export is what a host records with it as the loop region; the snapshot
  test drags out the whole progression and a selection.

## Phase 5, Match and Chord-from-notes (in 1.0.0)

PLAN.md §6, Phase 5; §3.4.

- **Match** (the footer's Match button): a popover over the transport and timeline, so the
  palette stays in view.
  - **Listen** (a new parameter, appended; not in presets): notes played in, from the
    keys or a clip, pass through and are kept with their lengths. *Last* picks how much counts
    (1–16 bars of playing; a silence afterwards doesn't push it away). *Use heard* copies them to
    the picker, *Clear* forgets them.
  - **Note picker:** a one-octave strip of 12 keys; teal shows how long each note was heard,
    amber the notes picked. Picked notes, if any, are what's matched; else what was heard.
  - **Matches:** the 8 palette chords that fit best, ranked (`core/theory/Matcher.h`): long notes
    on the root and 3rd count most, a note a semitone above a chord tone counts against, and each
    colour tone (7th, 9th …) has a small cost, so passing notes don't pull in extended chords.
    Ties: in key before borrowed, then the lower tier. *±2 fifths* also searches the palettes two
    fifths either side. Click a chip to hear it, double-click to add it. The palette shows the
    ranks on its orbs and fades the rest while Match is open.
  - **Chord from notes:** the notes as one chord on a root (*Auto*: the one its name suggests)
    and an optional bass, named for any set of notes (C7#9, Fm(maj7), C(b9), Cadd9/D …). *Set*
    replaces the selected timeline chord (keeping its length), *Add* puts it in at the marker.
- Tests: `test_matcher` (melodies, scoring and ties, borrowing, all 12 keys, the note window,
  Listen through the engine, chords from every set of notes); the snapshot test checks Match
  through `processBlock` (no allocation), the palette's ranks, Set and Add, and Listen not
  being saved, with a new reference image (`editor-match`).

## Phase 4, the editor (in 1.0.0)

The palette, the key navigator and the timeline (PLAN.md §6, Phase 4; §3.1–§3.3, §5).

- **Palette** (PLAN.md §3.1): the 7 degrees of the palette's key and mode × the complexity
  rows (power and sus, triads, 6ths and 7ths, colour, extended, altered), as Night Studio orbs:
  teal major, violet minor, slate other; filled in the home key, a ring when not. Numerals
  and roots head the columns; about four rows show, the triads first; the wheel scrolls. Click to
  hear a chord, drag it onto the timeline, double-click (or right-click) to add it at the
  insertion marker. Pointing at one shows its notes and which are out of key in the Info View;
  the chord the timeline plays glows with the beat.
- **Key navigator** (PLAN.md §3.2), in the footer: the home key (Key, Scale), ⌂ Home, ◀ ▶ a
  fifth down or up, the parallel modes, and a circle-of-fifths dial (home in amber, the palette's
  key lit, click a key to go there). The palette position is saved with the plug-in.
- **Timeline** (PLAN.md §3.3): sections side by side as named, coloured lanes of chord blocks
  (width = duration), with the playhead, the loop region and the insertion marker.
  - Drag a chord or a section's tab to move it; **Alt-drag to copy**, also between sections; drop
    a palette chord into a section, between two, or on empty space (a new section).
  - Drag a chord's right edge to change its length, or a section's to scale its chords, on the
    snap grid (Off, 1/16 … Bar; default 1/8).
  - Click selects, Shift/Cmd-click adds; the selection is the loop region. Delete, Cmd-C / X / V
    (pasting at the insertion marker), Cmd-D (duplicate in place), ← →, Cmd +/- (zoom),
    Alt+Shift+wheel zoom, the wheel scrolls.
  - Right-click: inversion, octave, bass note, duplicate, copy, cut, paste, delete; a section's
    rename (or double-click its tab) and colour.
  - **Undo / redo** (Cmd-Z, Shift-Cmd-Z, and buttons): every edit, 100 steps. A restore or a
    preset with a progression starts the history again.
- **Transport bar** (PLAN.md §3.3): ⏮ rewind, Play (Space), Loop (L), Sync mode, Start bar,
  Snap, undo and redo, and the chord now with its numeral and the bar.
- **Performance popover** (PLAN.md §3.6), from the footer: Strum, Velocity, Voicing (with
  Octave), and Keys in (Chord Group, Progression, Hold, Key octave, Heard, Detect).
- **Changed:** ChordMonkey's chord pads, workspace panel (patterns A–D, the pattern drag-out) and
  effects cards are gone from the editor; the workspace is still read from and saved in the
  state. **Detect**'s *Use result* now puts the chords heard on the end of the timeline as a
  section "Detected" (one undo step) instead of into a workspace pattern. The **Pattern**
  parameter has no control any more (kept for older sets).
- Tests: `test_timeline` (scripted drags on the model); the editor snapshot test is back
  (`Tests/run_snapshot.sh`: reference images, every parameter reachable, the Info View, the
  timeline's and palette's mouse gestures, undo, state, Detect, no allocation while playing).

## Phase 3, playback (in 1.0.0)

Engine and processor only (PLAN.md §6, Phase 3); the timeline UI is Phase 4.

- **Timeline playback** (PLAN.md §3.3, `core/engine/ProgressionPlayer.h`, replacing ChordMonkey's
  `PatternPlayer`): **Play** now plays the progression, chord by chord, through the effect chain
  (Voicing, Bass, Voice leading, Chord Octave, Strum, Velocity, PLAN.md §3.6).
  - **Sync mode → Sync** follows Live: locked to the song from **Start bar**; with **Loop** the
    loop region repeats (before the start bar too), without it the progression plays once.
    Host loops, locates and tempo changes land where the timeline would be.
  - **Sync mode → Preview** runs on its own clock at Live's tempo, with Live stopped too: loops
    the region, or plays once and stops; Play off pauses, ⏮ (`rewind`) goes back. With Live
    stopped, the instrument track hears it when armed or set to Monitor In (checked in Live
    12.4.16).
  - The **loop region** is the selection (chords or sections), else everything.
  - Every chord change is restruck on its beat; an edit to the sounding chord retunes it; an
    edit that moves the chord lines restrikes; all notes end on stop, Play off, Enable off and
    when the progression empties.
- **Previews** (PLAN.md §3.1): the processor's `previewChord` / `endPreview` audition a chord
  through the same effects, held or for a number of beats, over the timeline if it plays.
- The timeline and previews play at **Velocity peak** when the Velocity curve is Off.
- New parameters (appended): **Sync mode**, **Loop**, **Start bar** (26 in all); not in presets.
- **Changed:** the workspace's pattern no longer plays (Play is the timeline's); the pattern
  drag-out now renders the pattern as a one-section progression through the same player.
- Test rig: with Test workspace on, `Progression.txt` (one section per line, `Name | numerals`)
  loads the progression, for checks in Live.
- Tests: `test_player` rewritten for the timeline; `test_render` renders through it.

## Phase 2, progression model (in 1.0.0)

Core and state only (PLAN.md §6, Phase 2); the timeline UI is Phase 4 and playback Phase 3.

- **Progression** (PLAN.md §3.3, `core/model/Progression.h`): `ChordProgression`, a list of named,
  coloured sections (8 hues) of chords. A chord is a `WorkspaceChord` (root + voiced tones) with
  bass, inversion, octave and a duration in ticks (96 to a beat; default a bar). Palette cells
  become chords with the same notes (`progressionChordFromCell`).
- **Edits:** insert a palette chord on empty space, into a section at a point, or between two
  sections; resize a chord or a whole section (its chords scale) with snap (off, 1/16 … 1 bar,
  default 1/8); move; duplicate anywhere, including Alt-duplicate in place between sections;
  multi-select delete; copy and paste at the insertion marker; inversion, octave, bass, replace;
  rename, recolour and delete sections. Queries: length, the chord at a beat, the range of a
  selection (the whole progression when nothing is selected).
- **Undo** (`core/model/UndoList.h`): every edit undoable and redoable, 100 steps.
- **Saved** with the plug-in state (so with the Live set) and in presets, as a versioned one-line
  text (`czp1 …`) in a `PROGRESSION` element; damaged or unknown text loads as an empty
  progression. States and presets from before have none and load empty.
- Tests: `test_progression`.

## Phase 1, palette theory (in 1.0.0)

Core only (PLAN.md §6, Phase 1); the editor doesn't use it yet (Phase 4).

- **Scale families** (PLAN.md §3.2): the 7 major modes, the 7 harmonic-minor modes and the 7
  melodic-minor modes; Harmonic major, Hungarian minor and Double harmonic stay single-mode
  families. Each scale knows its family, its mode number and its parallel modes.
- **11 new scales**, appended after the 13 inherited ones (the Scale parameter saves the index, so
  existing sets and presets are unchanged): Locrian Natural 6, Ionian #5, Dorian #4, Lydian #2,
  Altered bb7, Dorian b2, Lydian Augmented, Lydian Dominant, Mixolydian b6, Locrian Natural 2,
  Altered. The Scale menu now lists 24.
- **Palette** (PLAN.md §3.1): `PaletteTiers.h` holds the 17 rows of the six complexity tiers as
  data; `PaletteBuilder.h` builds the 7-column grid for a palette key and mode against a home
  key and scale: notes, root, name, Roman numeral relative to home, colour family (from the 3rd
  and 5th) and filled/hollow (every note in the home scale).
- **Circle of fifths** (PLAN.md §3.2): `CircleOfFifths.h` steps the palette key a fifth either
  way, reports the distance from home (±1 … ±6) and goes home.
- Tests: `test_palette` (hand-written grids for C major, A minor, A harmonic minor and D Dorian),
  `test_navigator`; the music21 fixture covers the new modes.

## 0.0.1 (2026-11-24): Phase 0, fork and identity

Forked from ChordMonkey 1.1.0 (PLAN.md §6, Phase 0).

### Identity

- Renamed throughout: namespace `chordzimmer`, `ChordZimmerProcessor`, `ChordZimmerEditor`,
  `ChordZimmer.jucer` (project id `CzimPj`), bundle ID `com.alistairrutherford.chordzimmer`,
  plug-in code `Czim` (manufacturer `ARut`), presets in `~/Music/ChordZimmer/Presets/`, the test
  fixture variable `CHORDZIMMER_FIXTURES`. Comments from ChordMonkey cite *ChordMonkey's PLAN.md*.

### Removed (PLAN.md §2)

- Bind and Keys-Lock (`KeyRouter`, `KeysLock`); the All-keys keyboard stays, in `KeyMap.h`.
- Styles (with Swing and Humanize), Arp, Repeat and Step seq, from the engine, the parameters
  (40 → 23), the editor and the tests.
- The chord-set browser and the 41 factory chord sets (`ChordSetLibrary`, `ChordSetManager`), and
  the factory presets that used them or the effects above (Init and 10 factory presets remain). The
  numeral parser (`ChordSets.h`) stays.
- The snapshot test rig and CPU benchmark (`Tests/Snapshot`, `run_snapshot.sh`, `run_bench.sh`)
  and the Chordism preset dump tool; the snapshot tests come back with the new UI in Phase 4.

### Night Studio look (PLAN.md §5.1)

- `ui/Theme` holds the tokens: the navy gradient background with a 4 % grain, glass cards
  (14 px radius, top highlight), family gradients (major teal → sky, minor violet → magenta,
  other slate), the amber accent, radii and glows, with helpers for each.
- The chord pads are orbs in their family's colour, filled in key and hollow out of key, glowing
  brighter on hover and while they play; workspace slots are family-coloured pills.
- Space Grotesk (headings, chord names) and Inter (UI text), SIL OFL, embedded via BinaryData.
- The editor opens at 1000 × 640.

### Fixed (in code inherited from ChordMonkey)

- A strum that crossed a loop wrap or a locate lost or bunched its later notes: they were placed
  from the strum's start in the old song position.
- Velocity curves read the bar position a sample on (was half a sample), so a strummed note on a
  sixteenth line gets the same velocity whatever the block size and sample rate.
