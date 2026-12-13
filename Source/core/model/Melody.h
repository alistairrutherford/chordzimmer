// The melody lane (1.7; our own design). Plain C++, no JUCE; std::vector, for the message thread.
//
// The progression (Progression.h) holds two lists of MelodyNotes on the timeline:
//
//   melody   the lane's notes: drawn in the lane, played with the timeline on MIDI channel 2
//            (MelodyPlayer.h), dragged out as a clip of their own (renderMelody)
//   ghosts   notes to follow, drawn faint behind the melody and never played or exported: a .mid
//            brought in (ghostsFromSong: every part but the drums, from the file's start), so a
//            tune from another track can be traced over, or kept as the melody (keepGhosts)
//
// Both stay sorted by start, then pitch. Two notes of one pitch never overlap (a MIDI note-off
// couldn't tell them apart): a note added, moved or lengthened over another of its pitch cuts
// the earlier one short where it starts, and replaces any that start inside it.
//
// Each note is coloured by its role over the chord beneath its start (melodyRole: Guide.h's root,
// chord tone, extension, in key or out of key), so a line that fits the harmony shows at a glance.
// Notes past the progression's end don't play (the timeline ends there): since 1.11 a note the
// roll puts there holds the last chord on to cover it (holdForMelody).
#pragma once

#include "../midiio/MidiImport.h"
#include "../theory/Guide.h"
#include "ChordFromNotes.h"
#include "Progression.h"
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace chordzimmer
{
    constexpr int melodyChannel = 1;          // MIDI channel 2, counted from 0

    // The channel ChordZimmer plays melody lane `lane` on (1.12): the first on 2, the second on
    // 3, and so on (counted from 0).
    constexpr int melodyLaneChannel (int lane) noexcept { return melodyChannel + lane; }
    constexpr int minMelodyPitch = 0, maxMelodyPitch = 127;

    namespace melody_detail
    {
        inline bool overlaps (const MelodyNote& a, const MelodyNote& b) noexcept
        {
            return a.pitch == b.pitch && a.lane == b.lane && a.start < b.end() && b.start < a.end();
        }

        inline MelodyNote clamped (MelodyNote n) noexcept
        {
            n.start = std::clamp (n.start, 0, maxMelodyTick);
            n.ticks = std::clamp (n.ticks, 1, maxChordTicks);
            n.velocity = (uint8_t) std::clamp ((int) n.velocity, 1, 127);
            n.pitch = (uint8_t) std::clamp ((int) n.pitch, minMelodyPitch, maxMelodyPitch);
            n.lane = (uint8_t) std::clamp ((int) n.lane, 0, maxMelodyLanes - 1);
            return n;
        }

        inline void sort (std::vector<MelodyNote>& notes)
        {
            std::stable_sort (notes.begin(), notes.end(), [] (const MelodyNote& a, const MelodyNote& b) { return a.before (b); });
        }

        // Puts `n` into `notes` (sorted, no same-pitch overlaps in a lane): an earlier note of its
        // pitch and lane that it overlaps ends where it starts; one starting inside it goes. The
        // index it lands at, or -1 when its lane is full (`limit` notes).
        inline int place (std::vector<MelodyNote>& notes, MelodyNote n, int limit)
        {
            n = clamped (n);
            std::vector<MelodyNote> kept;
            kept.reserve (notes.size() + 1);
            for (auto m : notes)
            {
                if (! overlaps (m, n))
                    kept.push_back (m);
                else if (m.start < n.start)
                {
                    m.ticks = n.start - m.start;   // cut short where the new one starts
                    kept.push_back (m);
                }
            }
            if (std::count_if (kept.begin(), kept.end(), [&n] (const MelodyNote& m) { return m.lane == n.lane; }) >= limit)
                return -1;
            kept.push_back (n);
            sort (kept);
            notes = std::move (kept);
            for (int i = 0; i < (int) notes.size(); ++i)
                if (notes[(size_t) i] == n)
                    return i;
            return -1;
        }
    }

    //==========================================================================
    // Edits (each true, or an index, when it changed the melody; the processor's undo history
    // records them as for the chords).

    // A note drawn in the lane; the index it lands at, or -1 (the lane is full).
    inline int addMelodyNote (ChordProgression& p, const MelodyNote& n)
    {
        return melody_detail::place (p.melody, n, maxMelodyNotes);
    }

    inline bool removeMelodyNote (ChordProgression& p, int index)
    {
        if (index < 0 || index >= (int) p.melody.size())
            return false;
        p.melody.erase (p.melody.begin() + index);
        return true;
    }

    // Note `index` moved to `start` and `pitch` (a drag); the index it lands at, or -1.
    inline int moveMelodyNote (ChordProgression& p, int index, int start, int pitch)
    {
        if (index < 0 || index >= (int) p.melody.size())
            return -1;
        auto n = p.melody[(size_t) index];
        n.start = start;
        n.pitch = (uint8_t) std::clamp (pitch, minMelodyPitch, maxMelodyPitch);
        n = melody_detail::clamped (n);
        if (n == p.melody[(size_t) index])
            return index;
        p.melody.erase (p.melody.begin() + index);
        return melody_detail::place (p.melody, n, maxMelodyNotes);
    }

    // Note `index` given `ticks` (its right edge dragged); the index it lands at, or -1.
    inline int resizeMelodyNote (ChordProgression& p, int index, int ticks)
    {
        if (index < 0 || index >= (int) p.melody.size())
            return -1;
        auto n = p.melody[(size_t) index];
        n.ticks = std::clamp (ticks, 1, maxChordTicks);
        if (n == p.melody[(size_t) index])
            return index;
        p.melody.erase (p.melody.begin() + index);
        return melody_detail::place (p.melody, n, maxMelodyNotes);
    }

    // Lane `lane`'s notes go (-1: every lane's).
    inline bool clearMelody (ChordProgression& p, int lane = -1)
    {
        const auto before = p.melody.size();
        p.melody.erase (std::remove_if (p.melody.begin(), p.melody.end(), [lane] (const MelodyNote& n) { return lane < 0 || n.lane == lane; }),
                        p.melody.end());
        return p.melody.size() != before;
    }

    // How many notes lane `lane` holds; which lanes hold any (bit 0 the first).
    inline int melodyLaneCount (const ChordProgression& p, int lane) noexcept
    {
        return (int) std::count_if (p.melody.begin(), p.melody.end(), [lane] (const MelodyNote& n) { return n.lane == lane; });
    }
    inline unsigned melodyLanesUsed (const ChordProgression& p) noexcept
    {
        unsigned m = 0;
        for (const auto& n : p.melody)
            m |= 1u << n.lane;
        return m;
    }

    inline bool clearGhosts (ChordProgression& p)
    {
        if (p.ghosts.empty())
            return false;
        p.ghosts.clear();
        return true;
    }

    // The ghost notes become notes of lane `lane` (over any of its notes they overlap), up to the
    // lane's limit; the ghosts go.
    inline bool keepGhosts (ChordProgression& p, int lane = 0)
    {
        if (p.ghosts.empty())
            return false;
        for (auto g : p.ghosts)
        {
            g.lane = (uint8_t) std::clamp (lane, 0, maxMelodyLanes - 1);
            melody_detail::place (p.melody, g, maxMelodyNotes);
        }
        p.ghosts.clear();
        return true;
    }

    inline bool setGhosts (ChordProgression& p, std::vector<MelodyNote> ghosts)
    {
        melody_detail::sort (ghosts);
        if (ghosts == p.ghosts)
            return false;
        p.ghosts = std::move (ghosts);
        return true;
    }

    //==========================================================================
    // The piano roll (1.9): edits on several notes at once. A note is named by its value (start,
    // pitch and lane pick out one: two notes of a pitch in a lane never overlap), so a selection survives the
    // re-sorting an edit does. Each returns the notes as they landed (the new selection), empty
    // when nothing changed. A group moves, copies and resizes as a whole: its shift is held back
    // where one of its notes would leave the timeline or the MIDI range, so its shape stays.

    // Where `n` is in the melody (start, pitch and lane), or -1.
    inline int findMelodyNote (const ChordProgression& p, const MelodyNote& n) noexcept
    {
        for (int i = 0; i < (int) p.melody.size(); ++i)
            if (p.melody[(size_t) i].same (n))
                return i;
        return -1;
    }

    // The ones of `which` still in the melody, as they are there now.
    inline std::vector<MelodyNote> presentMelodyNotes (const ChordProgression& p, const std::vector<MelodyNote>& which)
    {
        std::vector<MelodyNote> out;
        for (const auto& n : which)
            if (const int i = findMelodyNote (p, n); i >= 0)
                if (std::find (out.begin(), out.end(), p.melody[(size_t) i]) == out.end())
                    out.push_back (p.melody[(size_t) i]);
        melody_detail::sort (out);
        return out;
    }

    namespace melody_detail
    {
        // Takes `which` out (unless `keep`), then puts `change (n)` of each in, in order.
        template <class Change>
        std::vector<MelodyNote> transform (ChordProgression& p, const std::vector<MelodyNote>& which, bool keep, Change change)
        {
            const auto present = presentMelodyNotes (p, which);
            if (present.empty())
                return {};
            auto melody = p.melody;
            if (! keep)
                for (const auto& n : present)
                    melody.erase (std::find (melody.begin(), melody.end(), n));
            std::vector<MelodyNote> placed;
            for (const auto& n : present)
            {
                const auto m = clamped (change (n));
                if (place (melody, m, maxMelodyNotes) >= 0)
                    placed.push_back (m);
            }
            // Later notes may have cut earlier ones of the group short: report them as they are.
            std::vector<MelodyNote> landed;
            for (const auto& m : placed)
                for (const auto& x : melody)
                    if (x.same (m))
                    {
                        landed.push_back (x);
                        break;
                    }
            if (melody == p.melody)
                return {};
            p.melody = std::move (melody);
            sort (landed);
            return landed;
        }

        // `dt` and `dp` held back so every note of `notes` stays on the timeline and in range.
        inline void limitShift (const std::vector<MelodyNote>& notes, int& dt, int& dp) noexcept
        {
            int first = maxMelodyTick, low = 127, high = 0;
            for (const auto& n : notes)
            {
                first = std::min (first, n.start);
                low = std::min (low, (int) n.pitch);
                high = std::max (high, (int) n.pitch);
            }
            dt = std::max (dt, -first);
            dp = std::clamp (dp, minMelodyPitch - low, maxMelodyPitch - high);
        }
    }

    inline std::vector<MelodyNote> moveMelodyNotes (ChordProgression& p, const std::vector<MelodyNote>& which, int dt, int dp)
    {
        const auto present = presentMelodyNotes (p, which);
        melody_detail::limitShift (present, dt, dp);
        if (dt == 0 && dp == 0)
            return {};
        return melody_detail::transform (p, present, false, [=] (MelodyNote n)
        {
            n.start += dt;
            n.pitch = (uint8_t) ((int) n.pitch + dp);
            return n;
        });
    }

    // Copies of `which`, `dt` later and `dp` higher (an Alt-drag); the copies are returned.
    inline std::vector<MelodyNote> duplicateMelodyNotes (ChordProgression& p, const std::vector<MelodyNote>& which, int dt, int dp)
    {
        const auto present = presentMelodyNotes (p, which);
        melody_detail::limitShift (present, dt, dp);
        if (dt == 0 && dp == 0)
            return {};
        return melody_detail::transform (p, present, true, [=] (MelodyNote n)
        {
            n.start += dt;
            n.pitch = (uint8_t) ((int) n.pitch + dp);
            return n;
        });
    }

    // Each note's start (`fromStart`, its end staying put) or end moved by `delta` ticks, none
    // shorter than `minTicks`, none starting before the timeline.
    inline std::vector<MelodyNote> resizeMelodyNotes (ChordProgression& p, const std::vector<MelodyNote>& which, bool fromStart, int delta,
                                                      int minTicks = 1)
    {
        minTicks = std::max (1, minTicks);
        return melody_detail::transform (p, which, false, [=] (MelodyNote n)
        {
            if (fromStart)
            {
                const int end = n.end();
                n.start = std::clamp (n.start + delta, 0, std::max (0, end - std::min (minTicks, n.ticks)));
                n.ticks = end - n.start;
            }
            else
                n.ticks = std::max (std::min (minTicks, n.ticks), n.ticks + delta);
            return n;
        });
    }

    // Each note's velocity moved by `delta` (1 … 127).
    inline std::vector<MelodyNote> changeMelodyVelocity (ChordProgression& p, const std::vector<MelodyNote>& which, int delta)
    {
        return melody_detail::transform (p, which, false, [=] (MelodyNote n)
        {
            n.velocity = (uint8_t) std::clamp ((int) n.velocity + delta, 1, 127);
            return n;
        });
    }

    inline bool removeMelodyNotes (ChordProgression& p, const std::vector<MelodyNote>& which)
    {
        const auto present = presentMelodyNotes (p, which);
        for (const auto& n : present)
            p.melody.erase (std::find (p.melody.begin(), p.melody.end(), n));
        return ! present.empty();
    }

    // Lane `lane`'s notes touching ticks [from, to) with pitches low … high (a selection box).
    inline std::vector<MelodyNote> melodyNotesIn (const ChordProgression& p, int from, int to, int low, int high, int lane = 0)
    {
        if (to < from) std::swap (from, to);
        if (high < low) std::swap (low, high);
        std::vector<MelodyNote> out;
        for (const auto& n : p.melody)
            if (n.lane == lane && n.start < std::max (to, from + 1) && n.end() > from && n.pitch >= low && n.pitch <= high)
                out.push_back (n);
        return out;
    }

    // Copied notes: their starts from the earliest's, pitches as they were.
    struct MelodyClip
    {
        std::vector<MelodyNote> notes;
        int length = 0;                   // to the last end

        bool empty() const noexcept { return notes.empty(); }
    };

    inline MelodyClip copyMelodyNotes (const ChordProgression& p, const std::vector<MelodyNote>& which)
    {
        MelodyClip clip;
        clip.notes = presentMelodyNotes (p, which);
        if (clip.notes.empty())
            return clip;
        const int first = clip.notes.front().start;
        for (auto& n : clip.notes)
        {
            n.start -= first;
            clip.length = std::max (clip.length, n.end());
        }
        return clip;
    }

    // `clip` with its first note at `at`, in lane `lane` (-1: the lanes they came from), over
    // what's there; the pasted notes.
    inline std::vector<MelodyNote> pasteMelodyNotes (ChordProgression& p, const MelodyClip& clip, int at, int lane = -1)
    {
        if (clip.empty())
            return {};
        auto melody = p.melody;
        std::vector<MelodyNote> placed;
        for (auto n : clip.notes)
        {
            n.start += std::max (0, at);
            if (lane >= 0)
                n.lane = (uint8_t) lane;
            n = melody_detail::clamped (n);
            if (melody_detail::place (melody, n, maxMelodyNotes) < 0)
                break;
            placed.push_back (n);
        }
        if (melody == p.melody)
            return {};
        p.melody = std::move (melody);
        return presentMelodyNotes (p, placed);
    }

    // The chord of `notes`' pitch classes with `rootPitch`'s as its root and the lowest note as
    // its bass (Chord-from-notes' rules), `ticks` long; an empty chord for no notes.
    inline ProgressionChord chordFromMelodyNotes (const std::vector<MelodyNote>& notes, int rootPitch, int ticks = defaultChordTicks)
    {
        unsigned mask = 0;
        int lowest = 128;
        for (const auto& n : notes)
        {
            mask |= 1u << (n.pitch % 12);
            lowest = std::min (lowest, (int) n.pitch);
        }
        if (mask == 0 || rootPitch < 0)
            return {};
        return chordFromNotes (mask, rootPitch % 12, lowest % 12, ticks);
    }

    //==========================================================================

    struct GhostImport
    {
        std::vector<MelodyNote> notes;
        int dropped = 0;                  // past the limit or the timeline's reach
        int drumNotes = 0;                // left out
    };


    // A file's notes as ghost notes, from tick `at`: every part but the drums (MidiImport.h's
    // rule: channel 10, a track named drum… or perc…, or a kit's pattern), at most maxGhostNotes
    // (the earliest). Notes of one pitch that overlap are made to follow each other.
    inline GhostImport ghostsFromSong (const MidiSong& song, int at = 0)
    {
        using namespace midi_import_detail;
        GhostImport out;
        const auto drums = drumParts (song);
        const double perTick = (double) ticksPerBeat / (song.ppq > 0 ? song.ppq : 960);
        std::vector<MelodyNote> notes;
        for (const auto& n : song.notes)
        {
            if (drums[(size_t) partOf (n)])
            {
                ++out.drumNotes;
                continue;
            }
            const long long start = at + (long long) std::llround ((double) n.start * perTick);
            const long long end = at + (long long) std::llround ((double) n.end * perTick);
            if (start > maxMelodyTick || start < 0)
            {
                ++out.dropped;
                continue;
            }
            MelodyNote m;
            m.start = (int32_t) start;
            m.ticks = (int32_t) std::clamp<long long> (end - start, 1, maxChordTicks);
            m.pitch = n.pitch;
            m.velocity = (uint8_t) std::clamp ((int) n.velocity, 1, 127);
            notes.push_back (m);
        }
        melody_detail::sort (notes);
        // One pitch's notes one after another (a repeated note held over the next), the same
        // start and pitch once.
        for (const auto& n : notes)
        {
            if ((int) out.notes.size() == maxGhostNotes)
            {
                ++out.dropped;
                continue;
            }
            bool same = false;
            for (auto it = out.notes.rbegin(); it != out.notes.rend(); ++it)
            {
                if (it->pitch != n.pitch)
                    continue;
                if (it->start == n.start)
                    same = true;
                else if (it->end() > n.start)
                    it->ticks = n.start - it->start;
                break;
            }
            if (same)
                ++out.dropped;
            else
                out.notes.push_back (n);
        }
        return out;
    }

    //==========================================================================

    // The role of a note over the chord beneath its start (Guide.h), in the home key; with no
    // chord there, InKey or None.
    inline GuideRole melodyRole (const ChordProgression& p, const MelodyNote& n, int homeKey, Scale homeScale)
    {
        const auto* c = p.chord (p.chordAt (n.start));
        const unsigned scale = scalePitchClasses (homeKey, homeScale);
        const auto roles = c != nullptr ? guideRoles (c->pitchClasses(), c->root(), scale) : guideRoles (0, -1, scale);
        return roles[(size_t) (n.pitch % 12)];
    }

    //==========================================================================
    // Notes past the end (1.11): a note the roll puts down past the last chord would never play
    // (the timeline ends there), so the last chord holds on to the end of the bar where the
    // latest of them ends (as far as a chord can: maxChordTicks). Only the notes an edit put
    // down count: older notes past the end, and ghost notes kept as melody, leave it alone.

    // The last chord (nullptr: none).
    inline const ProgressionChord* lastChord (const ChordProgression& p) noexcept
    {
        for (auto s = p.sections.rbegin(); s != p.sections.rend(); ++s)
            if (! s->chords.empty())
                return &s->chords.back();
        return nullptr;
    }
    inline ProgressionChord* lastChord (ChordProgression& p) noexcept
    {
        for (auto s = p.sections.rbegin(); s != p.sections.rend(); ++s)
            if (! s->chords.empty())
                return &s->chords.back();
        return nullptr;
    }

    // Holds the last chord on for `notes` (bars of `beatsPerBar`); true when it grew.
    inline bool holdForMelody (ChordProgression& p, const std::vector<MelodyNote>& notes, int beatsPerBar)
    {
        if (lastChord (p) == nullptr || notes.empty())
            return false;
        int end = 0;
        for (const auto& n : notes)
            end = std::max (end, n.end());
        const int total = p.totalTicks();
        if (end <= total)
            return false;
        const int bar = std::max (1, beatsPerBar) * ticksPerBeat;
        const int target = (end + bar - 1) / bar * bar;
        auto& last = *lastChord (p);
        const int ticks = std::min (maxChordTicks, last.ticks + (target - total));
        if (ticks <= last.ticks)
            return false;
        last.ticks = ticks;
        return true;
    }

    // A note's role as it will play (the outline under the mouse): over the chord beneath its
    // start, or past the end over the last chord, which holds on to it.
    inline GuideRole melodyRoleHeld (const ChordProgression& p, const MelodyNote& n, int homeKey, Scale homeScale)
    {
        const auto* c = p.chord (p.chordAt (n.start));
        if (c == nullptr && n.start >= p.totalTicks())
            c = lastChord (p);
        const unsigned scale = scalePitchClasses (homeKey, homeScale);
        const auto roles = c != nullptr ? guideRoles (c->pitchClasses(), c->root(), scale) : guideRoles (0, -1, scale);
        return roles[(size_t) (n.pitch % 12)];
    }

    // Lane `lane` as a clip (its drag-out; -1: every lane): one track of the notes at `ppq` 960,
    // with the tempo and meter, named `name`. Empty notes for an empty lane.
    inline MidiSong renderMelody (const ChordProgression& p, double bpm, int numerator = 4, int denominator = 4,
                                  const std::string& name = "Melody", int lane = -1)
    {
        MidiSong song;
        song.ppq = 960;
        song.bpm = bpm > 0.0 ? bpm : 120.0;
        song.numerator = numerator;
        song.denominator = denominator;
        song.name = name;
        const int64_t scale = song.ppq / ticksPerBeat;
        for (const auto& n : p.melody)
            if (lane < 0 || n.lane == lane)
                song.notes.push_back ({ n.start * scale, n.end() * scale, n.pitch, n.velocity, 0, 0 });
        return song;
    }
}
