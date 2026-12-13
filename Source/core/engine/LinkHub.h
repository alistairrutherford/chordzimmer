// The link between ChordZimmer and ChordZimmer Track (1.8; our own design, after Chordism's
// Instance Sync). Plain C++, fixed size, no locks, no allocation.
//
// A ChordZimmer instance whose Link is A-D leads that link: from its audio thread it publishes
//
//   the score   its timeline (chords, loop region, melody), its Key and Scale, and how the
//               timeline plays (Play, Sync or Preview, Loop, Start bar); only when one of them
//               changed
//   the live    every block: a heartbeat, and the chord it sounds now (its pitch classes, its
//   record      lowest note, the timeline chord when that's what plays)
//
// ChordZimmer Track instances on the link read both. A Track runs its own ProgressionPlayer on
// the score and its own host clock, so while the timeline plays in Sync it follows the chord
// lines on the same samples as the leader, with no block's delay; otherwise (Preview, chords
// played from the keys) it follows the live record a block behind. A Track playing a melody
// lane tells the leader so (melodyClaim, one per lane since 1.12), and the leader stops sending
// that lane on its channel.
//
// The two are separate plug-ins (separate binaries), so the link lives in named shared memory
// (SharedLink.h), not in a static: every instance on the machine maps the same LinkMemory, even
// in hosts that run plug-ins in separate processes. Everything in it is a lock-free atomic.
//
// One leader per link: an instance claims a link when nobody holds it or the holder's heartbeat
// is older than staleMs (deleted, bypassed, crashed). A second ChordZimmer on a taken link
// publishes nothing and says so. Records are seqlocks (odd while written, even when done): a
// reader copies the words and checks the sequence again, so it never takes a torn record; a
// score it couldn't read cleanly is read again at the next block.
#pragma once

#include "ProgressionPlayer.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <type_traits>

namespace chordzimmer
{
    constexpr int numLinkGroups = 4;          // A-D; the Link parameter's 0 is Off

    inline const char* linkName (int link) noexcept
    {
        static constexpr const char* names[numLinkGroups + 1] = { "Off", "A", "B", "C", "D" };
        return names[link >= 0 && link <= numLinkGroups ? link : 0];
    }

    // What the leader plays from: its timeline and settings.
    struct LinkScore
    {
        Timeline timeline;
        int32_t key = 0;
        int32_t scale = 0;                    // Scale
        int32_t startBar = 1;
        uint8_t play = 0, sync = 0, loop = 1; // Play, SyncMode, Loop
        uint8_t pad = 0;

        PlayerSettings player() const noexcept
        {
            return PlayerSettings { play != 0, (SyncMode) sync, loop != 0, startBar };
        }
        bool operator== (const LinkScore& o) const noexcept
        {
            return key == o.key && scale == o.scale && startBar == o.startBar && play == o.play && sync == o.sync && loop == o.loop
                && timeline == o.timeline;
        }
        bool operator!= (const LinkScore& o) const noexcept { return ! (*this == o); }
    };

    // What the leader sounds now.
    struct LinkLive
    {
        uint32_t mask = 0;                    // pitch classes sounding (bit 0 = C), 0 for none
        int16_t timelineChord = -1;           // the timeline chord playing, or -1
        int8_t lowest = -1;                   // the lowest sounding note's pitch class, or -1
        int8_t root = -1;                     // the chord's root when known (a timeline chord), else -1
        uint8_t hostPlaying = 0;
        uint8_t pad[3] {};
        double ppq = 0.0;                     // the leader's song position at its block start
    };

    static_assert (std::is_trivially_copyable_v<LinkScore> && std::is_trivially_copyable_v<LinkLive>);

    namespace link_detail
    {
        constexpr size_t wordsFor (size_t bytes) noexcept { return (bytes + 7) / 8; }
        constexpr size_t scoreWords = wordsFor (sizeof (LinkScore));
        constexpr size_t liveWords = wordsFor (sizeof (LinkLive));

        // A seqlocked record of N words.
        template <size_t N>
        struct Record
        {
            std::atomic<uint64_t> seq { 0 };
            std::array<std::atomic<uint64_t>, N> w {};

            template <class T>
            void write (const T& value) noexcept
            {
                std::array<uint64_t, N> words {};
                std::memcpy (words.data(), &value, sizeof (T));
                const uint64_t s = seq.load (std::memory_order_relaxed);
                const uint64_t odd = (s | 1) + ((s & 1) ? 2 : 0);   // odd: being written
                seq.store (odd, std::memory_order_relaxed);
                std::atomic_thread_fence (std::memory_order_release);
                for (size_t k = 0; k < N; ++k)
                    w[k].store (words[k], std::memory_order_relaxed);
                seq.store (odd + 1, std::memory_order_release);
            }

            // The sequence a clean read would report (even), or odd while it's being written.
            uint64_t sequence() const noexcept { return seq.load (std::memory_order_acquire); }

            // True with `out` set when the copy was clean.
            template <class T>
            bool read (T& out, uint64_t* sequenceRead = nullptr) const noexcept
            {
                const uint64_t before = seq.load (std::memory_order_acquire);
                if ((before & 1) != 0 || before == 0)
                    return false;
                std::array<uint64_t, N> words {};
                for (size_t k = 0; k < N; ++k)
                    words[k] = w[k].load (std::memory_order_relaxed);
                std::atomic_thread_fence (std::memory_order_acquire);
                if (seq.load (std::memory_order_relaxed) != before)
                    return false;
                std::memcpy (&out, words.data(), sizeof (T));
                if (sequenceRead != nullptr)
                    *sequenceRead = before;
                return true;
            }
        };
    }

    // The shared memory itself (SharedLink.h maps it; tests make one).
    struct LinkMemory
    {
        static constexpr uint64_t magicValue = 0x437a4c696e6b3031ull;   // "CzLink01"

        struct Group
        {
            std::atomic<uint64_t> owner { 0 };         // the leader's id, 0 for none
            std::atomic<int64_t> ownerBeat { 0 };      // its heartbeat (ms, steady clock)
            std::array<std::atomic<int64_t>, maxMelodyLanes> melodyClaim {};   // when a Track last played each melody lane (ms; 1.12)
            std::atomic<int64_t> followerBeat { 0 };   // when a Track last followed (ms)
            link_detail::Record<link_detail::liveWords> live;
            link_detail::Record<link_detail::scoreWords> score;
        };

        std::atomic<uint64_t> magic { 0 };
        std::atomic<uint64_t> layout { 0 };
        std::array<Group, numLinkGroups> groups {};

        static constexpr uint64_t layoutValue() noexcept { return (uint64_t) sizeof (LinkMemory) * 1000003ull + link_detail::scoreWords; }

        // A fresh (zeroed) mapping is set up; an existing one is checked. False if it's another
        // layout (another build): don't use it.
        bool ready() noexcept
        {
            uint64_t expected = 0;
            if (magic.compare_exchange_strong (expected, magicValue))
                layout.store (layoutValue(), std::memory_order_release);
            else if (expected != magicValue)
                return false;
            for (int tries = 0; tries < 1000 && layout.load (std::memory_order_acquire) == 0; ++tries) {}
            return layout.load (std::memory_order_acquire) == layoutValue();
        }
    };

    static_assert (std::atomic<uint64_t>::is_always_lock_free && std::atomic<int64_t>::is_always_lock_free,
                   "the link's atomics must be lock-free to live in shared memory");

    //==========================================================================
    // The leader's side (ChordZimmer, audio thread).
    class LinkLeader
    {
    public:
        static constexpr int64_t staleMs = 1500;

        explicit LinkLeader (uint64_t instanceId) noexcept : id (instanceId != 0 ? instanceId : 1) {}

        enum class State { Off, Leading, Taken };

        struct Status
        {
            State state = State::Off;
            unsigned lanesTaken = 0;      // the melody lanes Tracks play (bit 0 the first; 1.12)
            bool followed = false;        // a Track follows
        };

        // One block: claims or keeps link `link` (0 = Off; letting go of a link it held), then
        // publishes the score if `scoreChanged` (or the link was just taken) and the live record.
        // Returns what happened, and whether Tracks follow and one plays the melody.
        Status publish (LinkMemory* mem, int link, int64_t nowMs, const LinkScore& score, bool scoreChanged, const LinkLive& live) noexcept
        {
            Status st;
            if (mem == nullptr || link < 1 || link > numLinkGroups)
            {
                leave (mem);
                return st;
            }
            if (link != held)
                leave (mem);
            auto& g = mem->groups[(size_t) (link - 1)];
            uint64_t owner = g.owner.load (std::memory_order_acquire);
            if (owner != id)
            {
                const bool free = owner == 0 || nowMs - g.ownerBeat.load (std::memory_order_acquire) > staleMs;
                if (! free || ! g.owner.compare_exchange_strong (owner, id, std::memory_order_acq_rel))
                {
                    st.state = State::Taken;
                    return st;
                }
                held = link;
                scoreDirty = true;
            }
            held = link;
            g.ownerBeat.store (nowMs, std::memory_order_release);
            if (scoreDirty || scoreChanged)
            {
                g.score.write (score);
                scoreDirty = false;
            }
            g.live.write (live);
            st.state = State::Leading;
            for (int l = 0; l < maxMelodyLanes; ++l)
                if (nowMs - g.melodyClaim[(size_t) l].load (std::memory_order_acquire) <= staleMs)
                    st.lanesTaken |= 1u << l;
            st.followed = nowMs - g.followerBeat.load (std::memory_order_acquire) <= staleMs;
            return st;
        }

        // Lets go of the link held (Off, another link, the plug-in going away).
        void leave (LinkMemory* mem) noexcept
        {
            if (mem != nullptr && held >= 1 && held <= numLinkGroups)
            {
                uint64_t mine = id;
                auto& g = mem->groups[(size_t) (held - 1)];
                g.owner.compare_exchange_strong (mine, 0, std::memory_order_acq_rel);
            }
            held = 0;
            scoreDirty = true;
        }

        int heldLink() const noexcept { return held; }

    private:
        uint64_t id;
        int held = 0;
        bool scoreDirty = true;
    };

    //==========================================================================
    // A follower's side (ChordZimmer Track, audio thread).
    class LinkFollower
    {
    public:
        static constexpr int64_t staleMs = LinkLeader::staleMs;

        // Reads link `link` at `nowMs`: true when it has a live leader. `scoreChanged` is set
        // when a new score was taken into score().
        bool read (LinkMemory* mem, int link, int64_t nowMs, bool& scoreChanged) noexcept
        {
            scoreChanged = false;
            if (mem == nullptr || link < 1 || link > numLinkGroups)
                return forget (link);
            if (link != lastLink)
            {
                lastLink = link;
                lastSeq = 0;
            }
            auto& g = mem->groups[(size_t) (link - 1)];
            g.followerBeat.store (nowMs, std::memory_order_release);   // the leader sees it's followed
            const uint64_t owner = g.owner.load (std::memory_order_acquire);
            if (owner == 0 || nowMs - g.ownerBeat.load (std::memory_order_acquire) > staleMs)
                return forget (link);
            if (owner != leader)
            {
                leader = owner;
                lastSeq = 0;              // a new leader: take its score whatever its sequence
            }
            const uint64_t seq = g.score.sequence();
            if (seq != lastSeq && (seq & 1) == 0 && seq != 0)
            {
                uint64_t got = 0;
                if (g.score.read (scoreCopy, &got))
                {
                    lastSeq = got;
                    scoreChanged = true;
                    haveScore = true;
                }
            }
            LinkLive l;
            if (g.live.read (l))
                liveCopy = l;
            linked = haveScore;
            return linked;
        }

        // A Track playing melody lane `lane` says so every block.
        static void claimMelody (LinkMemory* mem, int link, int lane, int64_t nowMs) noexcept
        {
            if (mem != nullptr && link >= 1 && link <= numLinkGroups && lane >= 0 && lane < maxMelodyLanes)
                mem->groups[(size_t) (link - 1)].melodyClaim[(size_t) lane].store (nowMs, std::memory_order_release);
        }

        bool isLinked() const noexcept { return linked; }
        const LinkScore& score() const noexcept { return scoreCopy; }
        const LinkLive& live() const noexcept { return liveCopy; }

    private:
        bool forget (int link) noexcept
        {
            lastLink = link;
            leader = 0;
            lastSeq = 0;
            linked = haveScore = false;
            liveCopy = {};
            return false;
        }

        LinkScore scoreCopy;
        LinkLive liveCopy;
        uint64_t leader = 0, lastSeq = 0;
        int lastLink = -1;
        bool linked = false, haveScore = false;
    };
}
