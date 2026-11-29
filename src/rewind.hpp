#ifndef SOUL_REWIND_HPP
#define SOUL_REWIND_HPP

#include "void.h"
#include "soul.hpp"

namespace soul {

    struct rewind {
        static void init(uint64 buffer_bytes, VoidArena* arena);
        static void clear();

        static bool push_snapshot(const registry& world, uint64 tick);
        static bool pop_snapshot(registry& world, uint64& out_tick);

        static void init_save_slots(uint32 slot_count, uint64 bytes_per_slot, VoidArena* arena);
        static void clear_save_slots();
        [[nodiscard]] static bool has_save_slot(uint32 slot);

        static bool save_state_slot(uint32 slot, const registry& world,
                                    const timeline_log& timeline, uint64 tick);
        static bool load_state_slot(uint32 slot, registry& world,
                                    timeline_log& timeline, uint64& out_tick);

        static bool save_state_file(const char* filepath, const registry& world,
                                    const timeline_log& timeline, uint64 tick, VoidArena* scratch_arena);
        static bool load_state_file(const char* filepath, registry& world,
                                    timeline_log& timeline, uint64& out_tick, VoidArena* scratch_arena);
        
        [[nodiscard]] static bool is_enabled();
        [[nodiscard]] static uint32 get_count();
    };

}

#endif //SOUL_REWIND_HPP