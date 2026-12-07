#ifndef SOUL_SHARD_HPP
#define SOUL_SHARD_HPP

#include "void.h"
#include "soul.hpp"

namespace soul {

    struct shards {
        static void init();
        static void exit(registry& world, event_bus& events);

        static shard bind(const char* filepath, registry& world, event_bus& events);
        static void unbind(shard handle, registry& world, event_bus& events);
        static void set_dormant(shard handle, bool paused);
        [[nodiscard]] static bool is_dormant(shard handle);
        [[nodiscard]] static uint32 get_active_count();

        static void poll_hot_reload(float unscaled_dt, registry& world, event_bus& events);
        static void fixed_update(registry& world, float fixed_dt);
        static void frame_update(registry& world, float dt);
    };

}

#endif //SOUL_SHARD_HPP