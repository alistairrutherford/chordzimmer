// The link's shared memory (1.8, LinkHub.h): one POSIX shared-memory object per machine user,
// mapped by every ChordZimmer and ChordZimmer Track instance (message thread, once a binary).
// Plain C++ (POSIX), no JUCE.
//
// The name carries the layout's size, so a build with another layout maps another object and
// the two never misread each other. The object is never unlinked: a stale one holds no leader
// (its heartbeats are old) and is reused. If shared memory can't be had (a sandboxed host), the
// link falls back to memory inside this binary: ChordZimmer instances still lead, and Tracks
// built into the same binary (the tests) still follow.
#pragma once

#include "LinkHub.h"
#include <chrono>
#include <cstdio>
#include <fcntl.h>
#include <memory>
#include <string>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace chordzimmer
{
    class SharedLink
    {
    public:
        // Maps (creating if need be) the object `name` (a leading "/", at most 31 characters
        // on macOS). nullptr if it can't.
        static LinkMemory* map (const std::string& name) noexcept
        {
            const int fd = shm_open (name.c_str(), O_RDWR | O_CREAT, 0600);
            if (fd < 0)
                return nullptr;
            struct stat st {};
            if (fstat (fd, &st) != 0 || (st.st_size < (off_t) sizeof (LinkMemory) && ftruncate (fd, (off_t) sizeof (LinkMemory)) != 0))
            {
                // macOS lets an object be sized once: one sized by someone else is fine if it's
                // big enough.
                if (fstat (fd, &st) != 0 || st.st_size < (off_t) sizeof (LinkMemory))
                {
                    close (fd);
                    return nullptr;
                }
            }
            void* p = mmap (nullptr, sizeof (LinkMemory), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
            close (fd);
            if (p == MAP_FAILED)
                return nullptr;
            auto* mem = static_cast<LinkMemory*> (p);   // zero-filled when new: valid atomics
            if (! mem->ready())
            {
                munmap (p, sizeof (LinkMemory));
                return nullptr;
            }
            return mem;
        }

        static std::string defaultName()
        {
#ifdef CHORDZIMMER_LINK_NAME
            return CHORDZIMMER_LINK_NAME;   // the snapshot test's own link, apart from a running host's
#endif
            char name[32];
            std::snprintf (name, sizeof (name), "/czlink.%u.%zu", (unsigned) getuid() % 100000u, sizeof (LinkMemory) % 1000000u);
            return name;
        }

        // The link every instance in this binary uses (mapped once).
        static LinkMemory* process() noexcept
        {
            static LinkMemory* const mem = []
            {
                if (auto* shared = map (defaultName()))
                    return shared;
                static auto local = std::make_unique<LinkMemory>();
                local->ready();
                return local.get();
            }();
            return mem;
        }

        // Milliseconds on the machine's steady clock (the same for every process).
        static int64_t nowMs() noexcept
        {
            using namespace std::chrono;
            return (int64_t) duration_cast<milliseconds> (steady_clock::now().time_since_epoch()).count();
        }
    };
}
