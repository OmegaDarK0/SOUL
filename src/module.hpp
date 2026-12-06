#ifndef SOUL_MODULE_HPP
#define SOUL_MODULE_HPP

#include "void.h"
#include "soul.hpp"

namespace soul {

    struct modules {
        static void init();
        static void exit(registry& world, event_bus& events);

        static module_handle load(const char* filepath, registry& world, event_bus& events);
        static void unload(module_handle handle, registry& world, event_bus& events);
        static void set_paused(module_handle handle, bool paused);
        [[nodiscard]] static bool is_paused(module_handle handle);
        [[nodiscard]] static uint32 get_active_count();

        static void poll_hot_reload(float unscaled_dt, registry& world, event_bus& events);
        static void fixed_update(registry& world, float fixed_dt);
        static void frame_update(registry& world, float dt);
    };

}

#endif //SOUL_MODULE_HPP