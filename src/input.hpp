#ifndef SOUL_INPUT_HPP
#define SOUL_INPUT_HPP

#include "void.h"
#include "soul.hpp"

namespace soul {

    struct input {
        static void init(float gamepad_deadzone);
        static void set_deadzone(float deadzone);

        static void poll_devices(registry& world, const VoidWindow* window);
        static void sync_world_cursor(registry& world);

        static void process_player_movement(registry& world);
        static void process_global_controls(registry& world);
        static void update(registry& world);
        static bool is_debug_enabled();
    };

}

#endif //SOUL_INPUT_HPP