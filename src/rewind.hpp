#ifndef SOUL_REWIND_HPP
#define SOUL_REWIND_HPP

#include "void.h"
#include "soul.hpp"

namespace soul {

    struct rewind {
        // Ring buffer (Time Rewind)
        static void init(uint64 buffer_bytes, VoidArena* arena);
        static void clear();
        static bool push_snapshot(const registry& world, uint64 tick);
        static bool pop_snapshot(registry& world, uint64& out_tick);
        [[nodiscard]] static bool is_enabled();
        [[nodiscard]] static uint32 get_count();

        // RAM Save State Slots
        static void init_save_slots(uint32 slot_count, uint64 bytes_per_slot, VoidArena* arena);
        static void clear_save_slots();
        [[nodiscard]] static bool has_save_slot(uint32 slot);
        static bool save_state_slot(uint32 slot, const registry& world,
                                    const timeline_log& timeline, uint64 tick);
        static bool load_state_slot(uint32 slot, registry& world,
                                    timeline_log& timeline, uint64& out_tick);

        // State pack/unpack (shared by RAM slots and persistence disk I/O)
        [[nodiscard]] static uint64 get_state_size(const registry& world, const timeline_log& timeline);
        static void pack_state(void* dst, const registry& world, const timeline_log& timeline, uint64 tick);
        static bool unpack_state(const void* src, uint64 total_bytes, registry& world,
                                 timeline_log& timeline, uint64& out_tick, const char* label);
    };

}

#endif //SOUL_REWIND_HPP