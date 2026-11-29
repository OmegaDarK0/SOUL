#include "input.hpp"
#include "components.hpp"

namespace soul {

#ifndef NDEBUG
    static bool s_debug_enabled = false;
#endif

    void input::process_player_movement(registry& world) {
        for (const entity e : world.get_view<controller::player, velocity>()) {
            auto&[direction, speed] = world.get_component<velocity>(e);
            direction = {.x = 0.0f, .y = 0.0f, .z = 0.0f};

            if (void_input_is_key_pressed(VOID_KEY_W) || void_input_is_key_pressed(VOID_KEY_UP))    direction.y -= 1.0f;
            if (void_input_is_key_pressed(VOID_KEY_S) || void_input_is_key_pressed(VOID_KEY_DOWN))  direction.y += 1.0f;
            if (void_input_is_key_pressed(VOID_KEY_A) || void_input_is_key_pressed(VOID_KEY_LEFT))  direction.x -= 1.0f;
            if (void_input_is_key_pressed(VOID_KEY_D) || void_input_is_key_pressed(VOID_KEY_RIGHT)) direction.x += 1.0f;

            if (void_input_is_gamepad_connected(0)) {
                const float gx = void_input_get_gamepad_axis(0, VOID_GAMEPAD_AXIS_LEFTX);
                const float gy = void_input_get_gamepad_axis(0, VOID_GAMEPAD_AXIS_LEFTY);
                if (gx != 0.0f || gy != 0.0f) {
                    direction.x += gx;
                    direction.y += gy;
                }
            }

            if (direction.norm_sq() > 1.0f) {
                direction = direction.unit();
            }
        }
    }

    void input::process_global_controls(registry& world) {
#ifndef NDEBUG
        if (void_input_is_key_just_pressed(VOID_KEY_T)) {
            for (const entity e : world.get_view<viewport, transform>()) {
                auto&[ppu, is_tracking] = world.get_component<viewport>(e);
                auto& tr = world.get_component<transform>(e);
                is_tracking = !is_tracking;
                if (is_tracking) {
                    SOUL_LOG_DEBUG("Camera Tracking : ENABLED");
                } else {
                    tr.position.x = 0.0f;
                    tr.position.y = 0.0f;
                    SOUL_LOG_DEBUG("Camera Tracking : DISABLED");
                }
            }
        }
        if (void_input_is_key_just_pressed(VOID_KEY_TAB)) {
            s_debug_enabled = !s_debug_enabled;
            SOUL_LOG_DEBUG("Debug Draw : %s", s_debug_enabled ? "ENABLED" : "DISABLED");
        }
        if (void_input_is_key_just_pressed(VOID_KEY_R)) {
            vessel::set_rewinding(true);
            SOUL_LOG_DEBUG("Time Rewind : STARTED");
        }
        if (void_input_is_key_just_released(VOID_KEY_R)) {
            vessel::set_rewinding(false);
            SOUL_LOG_DEBUG("Time Rewind : STOPPED (tick %" PRIu64 ")", vessel::get_current_tick());
        }
        if (void_input_is_key_just_pressed(VOID_KEY_1)) {
            vessel::save_state(0);
        }
        if (void_input_is_key_just_pressed(VOID_KEY_2)) {
            vessel::load_state(0);
        }
        if (void_input_is_key_just_pressed(VOID_KEY_F11)) {
            vessel::save_state_file("quicksave.soul");
        }
        if (void_input_is_key_just_pressed(VOID_KEY_F12)) {
            vessel::load_state_file("quicksave.soul");
        }
#else
        (void)world;
#endif
    }

    void input::update(registry& world) {
        process_player_movement(world);
        process_global_controls(world);
    }

    bool input::is_debug_enabled() {
#ifndef NDEBUG
        return s_debug_enabled;
#else
        return false;
#endif
    }

}
