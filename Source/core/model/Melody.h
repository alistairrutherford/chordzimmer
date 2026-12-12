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
// Notes past the progression's end are kept but don't play (the timeline ends there).
#pragma once

#include "../midiio/MidiImport.h"
#include "../theory/Guide.h"
#include "Progression.h"
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace chordzimmer
{
    constexpr int melodyChannel = 1;          // MIDI channel 2, counted from 0
    constexpr int minMelodyPitch = 0, maxMelodyPitch = 127;

    namespace melody_detail
    {
        inline bool overlaps (const MelodyNote& a, const MelodyNote& b) noexcept
        {
            return a.pitch == b.pitch && a.start < b.end() && b.start < a.end();
        }

        inline MelodyNote clamped (MelodyNote n) noexcept
        {
            n.start = std::clamp (n.start, 0, maxMelodyTick);
            n.ticks = std::clamp (n.ticks, 1, maxChordTicks);
            n.velocity = (uint8_t) std::clamp ((int) n.velocity, 1, 127);
            n.pitch = (uint8_t) std::clamp ((int) n.pitch, minMelodyPitch, maxMelodyPitch);
            return n;
        }

        inline void sort (std::vector<MelodyNote>& notes)
        {
            std::stable_sort (notes.begin(), notes.end(), [] (const MelodyNote& a, const MelodyNote& b) { return a.before (b); });
        }

        // Puts `n` into `notes` (sorted, no same-pitch overlaps): an earlier note of its pitch
        // that it overlaps ends where it starts; one starting inside it goes. The index it lands
        // at, or -1 when the list is full.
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
            if ((int) kept.size() >= limit)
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

    inline bool clearMelody (ChordProgression& p)
    {
        if (p.melody.empty())
            return false;
        p.melody.clear();
        return true;
    }

    inline bool clearGhosts (ChordProgression& p)
    {
        if (p.ghosts.empty())
            return false;
        p.ghosts.clear();
        return true;
    }

    // The ghost notes become melody notes (over any melody notes they overlap), up to the
    // melody's limit; the ghosts go.
    inline bool keepGhosts (ChordProgression& p)
    {
        if (p.ghosts.empty())
            return false;
        for (const auto& g : p.ghosts)
            melody_detail::place (p.melody, g, maxMelodyNotes);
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

    // The melody as a clip (its drag-out): one track of the notes at `ppq` 960, with the tempo
    // and meter, named `name`. Empty notes for an empty melody.
    inline MidiSong renderMelody (const ChordProgression& p, double bpm, int numerator = 4, int denominator = 4,
                                  const std::string& name = "Melody")
    {
        MidiSong song;
        song.ppq = 960;
        song.bpm = bpm > 0.0 ? bpm : 120.0;
        song.numerator = numerator;
        song.denominator = denominator;
        song.name = name;
        const int64_t scale = song.ppq / ticksPerBeat;
        for (const auto& n : p.melody)
            song.notes.push_back ({ n.start * scale, n.end() * scale, n.pitch, n.velocity, 0, 0 });
        return song;
    }
}
