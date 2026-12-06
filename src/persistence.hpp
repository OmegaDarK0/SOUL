#ifndef SOUL_PERSISTENCE_HPP
#define SOUL_PERSISTENCE_HPP

#include "void.h"
#include "soul.hpp"

namespace soul {

    struct persistence {
        static bool save_binary(const char* filepath, const void* data, uint64 size,
                                uint32 version, VoidArena* scratch_arena);
        static bool load_binary(const char* filepath, void* out_data, uint64 expected_size,
                                uint32 expected_version, VoidArena* scratch_arena);

        static bool save_config(const char* filepath, const config_store& store, VoidArena* scratch_arena);
        static bool load_config(const char* filepath, config_store& out_store, VoidArena* scratch_arena);

        static bool save_state_file(const char* filepath, const registry& world,
                                    const timeline_log& timeline, uint64 tick, VoidArena* scratch_arena);
        static bool load_state_file(const char* filepath, registry& world,
                                    timeline_log& timeline, uint64& out_tick, VoidArena* scratch_arena);
        static bool load_config_boot(const char* filepath, config_store& out_store);
    };

}

#endif //SOUL_PERSISTENCE_HPP