#include <cmath>
#include <cstring>
#include "input.hpp"
#include "components.hpp"

namespace soul {

    static_assert(static_cast<int>(key_code::f12) == static_cast<int>(VOID_KEY_F12),
                  "soul::key_code is out of sync with VoidKeyCode.");
    static_assert(static_cast<int>(mouse_button::x2) == static_cast<int>(VOID_MOUSE_X2),
                  "soul::mouse_button is out of sync with VoidMouseButton.");
    static_assert(static_cast<int>(gamepad_axis::trigger_right) == static_cast<int>(VOID_GAMEPAD_AXIS_TRIGGERRIGHT),
                  "soul::gamepad_axis is out of sync with VoidGamepadAxis.");
    static_assert(static_cast<int>(gamepad_button::dpad_right) == static_cast<int>(VOID_GAMEPAD_BUTTON_DPAD_RIGHT),
                  "soul::gamepad_button is out of sync with VoidGamepadButton.");

    namespace {
        constexpr uint32 MOUSE_BUTTON_COUNT = 5;
        constexpr uint32 GAMEPAD_BUTTON_COUNT = 15;

        float s_deadzone = 0.15f;
        bool s_has_prev_mouse = false;
        vec2f s_prev_mouse = {.x = 0.0f, .y = 0.0f};

#ifndef NDEBUG
        bool s_debug_enabled = false;
#endif

        float clamp_deadzone(const float dz) {
            if (dz < 0.0f) return 0.0f;
            if (dz > 0.9f) return 0.9f;
            return dz;
        }

        // Smooth scaled radial deadzone (avoids axial snapping on Steam Deck / analog sticks)
        vec2f normalize_stick(const float raw_x, const float raw_y, const float deadzone) {
            const float mag = std::sqrt(raw_x * raw_x + raw_y * raw_y);
            if (mag <= deadzone) return {.x = 0.0f, .y = 0.0f};

            const float clamped = mag > 1.0f ? 1.0f : mag;
            const float scaled = (clamped - deadzone) / (1.0f - deadzone);
            const float factor = scaled / mag;
            return {.x = raw_x * factor, .y = raw_y * factor};
        }

        float normalize_trigger(const float raw, const float threshold = 0.05f) {
            if (raw <= threshold) return 0.0f;
            const float clamped = raw > 1.0f ? 1.0f : raw;
            return (clamped - threshold) / (1.0f - threshold);
        }

        vec2f screen_to_world(const registry& world, const vec2f screen_pos) {
            const auto [logic_w, logic_h] = world.get_context<cfg::window>();
            const float center_x = static_cast<float>(logic_w) * 0.5f;
            const float center_y = static_cast<float>(logic_h) * 0.5f;

            float view_x = 0.0f;
            float view_y = 0.0f;
            float view_ppu = 1.0f;
            for (const entity e : world.get_view<viewport, transform>()) {
                const auto& tr = world.get_component<transform>(e);
                view_x = tr.position.x;
                view_y = tr.position.y;
                view_ppu = world.get_component<viewport>(e).ppu;
                break;
            }

            if (view_ppu <= 0.0f) view_ppu = 1.0f;
            return {
                .x = (screen_pos.x - center_x) / view_ppu + view_x,
                .y = (screen_pos.y - center_y) / view_ppu + view_y
            };
        }

        void snap_cursors(registry& world, const mouse_state& mouse, const bool update_screen, const bool update_world) {
            for (const entity e : world.get_view<software_cursor, transform>()) {
                const bool is_ui = world.has_component<screen_space>(e);
                if (is_ui && !update_screen) continue;
                if (!is_ui && !update_world) continue;

                auto& pos = world.get_component<transform>(e).position;
                if (is_ui) {
                    pos.x = mouse.screen_pos.x;
                    pos.y = mouse.screen_pos.y;
                } else {
                    pos.x = mouse.world_pos.x;
                    pos.y = mouse.world_pos.y;
                }
            }
        }
    }

    void input::init(const float gamepad_deadzone) {
        s_deadzone = clamp_deadzone(gamepad_deadzone);
        s_has_prev_mouse = false;
        s_prev_mouse = {.x = 0.0f, .y = 0.0f};
        // Keep VOID raw so SOUL computes a smooth scaled radial deadzone
        void_input_set_gamepad_deadzone(0.0f);
    }

    void input::set_deadzone(const float deadzone) {
        s_deadzone = clamp_deadzone(deadzone);
    }

    void input::poll_devices(registry& world, const VoidWindow* window) {
        // 1. Mouse (logical pixels + world units + buttons + wheel)
        auto& mouse = world.get_context<mouse_state>();
        float mx = 0.0f;
        float my = 0.0f;
        void_input_get_mouse_pos(window, &mx, &my);

        const vec2f new_screen = {.x = mx, .y = my};
        mouse.delta = s_has_prev_mouse ? new_screen - s_prev_mouse : vec2f{};
        mouse.screen_pos = new_screen;
        s_prev_mouse = new_screen;
        s_has_prev_mouse = true;

        mouse.world_pos = screen_to_world(world, new_screen);

        float wx = 0.0f;
        float wy = 0.0f;
        void_input_get_mouse_wheel(&wx, &wy);
        mouse.wheel = {.x = wx, .y = wy};

        mouse.buttons_down = 0;
        mouse.buttons_pressed = 0;
        mouse.buttons_released = 0;
        for (uint32 i = 0; i < MOUSE_BUTTON_COUNT; ++i) {
            const auto btn = static_cast<VoidMouseButton>(i + 1u);
            const auto mask = static_cast<uint8>(1u << i);
            if (void_input_is_mouse_pressed(btn)) mouse.buttons_down |= mask;
            if (void_input_is_mouse_just_pressed(btn)) mouse.buttons_pressed |= mask;
            if (void_input_is_mouse_just_released(btn)) mouse.buttons_released |= mask;
        }

        snap_cursors(world, mouse, true, true);

        // 2. Gamepads / Steam Deck (4 slots, radial deadzone, active slot tracking)
        auto& pads = world.get_context<gamepads_state>();
        int32 first_connected = -1;

        for (uint32 idx = 0; idx < MAX_GAMEPADS; ++idx) {
            gamepad_state& slot = pads.slots[idx];
            slot = gamepad_state{};

            const int pad_id = static_cast<int>(idx);
            if (!void_input_is_gamepad_connected(pad_id)) continue;

            slot.connected = true;
            if (first_connected < 0) first_connected = pad_id;

            slot.left_stick = normalize_stick(
                void_input_get_gamepad_axis(pad_id, VOID_GAMEPAD_AXIS_LEFTX),
                void_input_get_gamepad_axis(pad_id, VOID_GAMEPAD_AXIS_LEFTY),
                s_deadzone
            );
            slot.right_stick = normalize_stick(
                void_input_get_gamepad_axis(pad_id, VOID_GAMEPAD_AXIS_RIGHTX),
                void_input_get_gamepad_axis(pad_id, VOID_GAMEPAD_AXIS_RIGHTY),
                s_deadzone
            );
            slot.left_trigger  = normalize_trigger(void_input_get_gamepad_axis(pad_id, VOID_GAMEPAD_AXIS_TRIGGERLEFT));
            slot.right_trigger = normalize_trigger(void_input_get_gamepad_axis(pad_id, VOID_GAMEPAD_AXIS_TRIGGERRIGHT));

            for (uint32 b = 0; b < GAMEPAD_BUTTON_COUNT; ++b) {
                const auto btn = static_cast<VoidGamepadButton>(b);
                const auto mask = static_cast<uint16>(1u << b);
                if (void_input_is_gamepad_pressed(pad_id, btn)) slot.buttons_down |= mask;
                if (void_input_is_gamepad_just_pressed(pad_id, btn))  slot.buttons_pressed  |= mask;
                if (void_input_is_gamepad_just_released(pad_id, btn)) slot.buttons_released |= mask;
            }

            const bool has_activity = slot.buttons_down != 0
                                   || slot.left_stick.norm_sq() > 0.0f
                                   || slot.right_stick.norm_sq() > 0.0f
                                   || slot.left_trigger > 0.0f
                                   || slot.right_trigger > 0.0f;
            if (has_activity) {
                pads.active_index = pad_id;
            }
        }

        if (pads.active_index < 0 || pads.active_index >= static_cast<int32>(MAX_GAMEPADS) ||
            !pads.slots[pads.active_index].connected) {
            pads.active_index = first_connected;
        }

        // 3. UTF-8 Text Input (buffer cleared each frame by VOID)
        auto& ti = world.get_context<text_input_state>();
        ti.active = void_input_is_text_active();
        ti.backspace = ti.active && void_input_is_key_just_pressed(VOID_KEY_BACKSPACE);
        ti.submit = ti.active && void_input_is_key_just_pressed(VOID_KEY_ENTER);
        ti.length = 0;
        ti.buffer[0] = '\0';

        if (ti.active) {
            if (const char* utf8 = void_input_get_text(); utf8 != nullptr && utf8[0] != '\0') {
                auto len = static_cast<uint32>(std::strlen(utf8));
                if (len >= text_input_state::MAX_FRAME_BYTES) {
                    len = text_input_state::MAX_FRAME_BYTES - 1;
                    while (len > 0 && (static_cast<uint8>(utf8[len]) & 0xC0u) == 0x80u) {
                        len--;
                    }
                }
                std::memcpy(ti.buffer, utf8, len);
                ti.buffer[len] = '\0';
                ti.length = static_cast<uint8>(len);
            }
        }
    }

    void input::sync_world_cursor(registry& world) {
        auto& mouse = world.get_context<mouse_state>();
        mouse.world_pos = screen_to_world(world, mouse.screen_pos);
        snap_cursors(world, mouse, false, true);
    }

    void input::process_player_movement(registry& world) {
        const bool text_active = world.get_context<text_input_state>().active;
        const auto&[slots, active_index] = world.get_context<gamepads_state>();

        for (const entity e : world.get_view<controller::player, velocity>()) {
            auto&[direction, speed] = world.get_component<velocity>(e);
            direction = {.x = 0.0f, .y = 0.0f, .z = 0.0f};

            if (!text_active) {
                if (void_input_is_key_pressed(VOID_KEY_W) || void_input_is_key_pressed(VOID_KEY_UP))    direction.y -= 1.0f;
                if (void_input_is_key_pressed(VOID_KEY_S) || void_input_is_key_pressed(VOID_KEY_DOWN))  direction.y += 1.0f;
                if (void_input_is_key_pressed(VOID_KEY_A) || void_input_is_key_pressed(VOID_KEY_LEFT))  direction.x -= 1.0f;
                if (void_input_is_key_pressed(VOID_KEY_D) || void_input_is_key_pressed(VOID_KEY_RIGHT)) direction.x += 1.0f;
            }

            if (active_index >= 0) {
                const gamepad_state& pad = slots[active_index];
                direction.x += pad.left_stick.x;
                direction.y += pad.left_stick.y;

                if (is_down(pad, gamepad_button::dpad_up))    direction.y -= 1.0f;
                if (is_down(pad, gamepad_button::dpad_down))  direction.y += 1.0f;
                if (is_down(pad, gamepad_button::dpad_left))  direction.x -= 1.0f;
                if (is_down(pad, gamepad_button::dpad_right)) direction.x += 1.0f;
            }

            if (direction.norm_sq() > 1.0f) {
                direction = direction.unit();
            }
        }
    }

    void input::process_global_controls(registry& world) {
#ifndef NDEBUG
        if (void_input_is_text_active()) return;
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
        if (void_input_is_key_just_pressed(VOID_KEY_F1)) {
            vessel::save_state(0);
        }
        if (void_input_is_key_just_pressed(VOID_KEY_F2)) {
            vessel::load_state(0);
        }
        if (void_input_is_key_just_pressed(VOID_KEY_F11)) {
            vessel::save_state_file("quicksave.soul");
        }
        if (void_input_is_key_just_pressed(VOID_KEY_F12)) {
            vessel::load_state_file("quicksave.soul");
        }
        if (void_input_is_key_just_pressed(VOID_KEY_0)) {
            vessel::set_time_scale(vessel::get_time_scale() > 0.0f ? 0.0f : 1.0f);
            SOUL_LOG_DEBUG("Time Scale : %.2fx", vessel::get_time_scale());
        }
        if (void_input_is_key_just_pressed(VOID_KEY_1)) {
            const float cur = vessel::get_time_scale();
            vessel::set_time_scale(cur > 0.25f ? cur * 0.5f : 0.25f);
            SOUL_LOG_DEBUG("Time Scale : %.2fx", vessel::get_time_scale());
        }
        if (void_input_is_key_just_pressed(VOID_KEY_2)) {
            const float cur = vessel::get_time_scale();
            vessel::set_time_scale(cur == 0.0f ? 1.0f : cur < 4.0f ? cur * 2.0f : 4.0f);
            SOUL_LOG_DEBUG("Time Scale : %.2fx", vessel::get_time_scale());
        }
        if (void_input_is_key_just_pressed(VOID_KEY_3)) {
            const float cur = vessel::get_rewind_speed();
            vessel::set_rewind_speed(cur > 0.25f ? cur * 0.5f : 0.25f);
            SOUL_LOG_DEBUG("Rewind Speed : %.2fx", vessel::get_rewind_speed());
        }
        if (void_input_is_key_just_pressed(VOID_KEY_4)) {
            const float cur = vessel::get_rewind_speed();
            vessel::set_rewind_speed(cur < 4.0f ? cur * 2.0f : 4.0f);
            SOUL_LOG_DEBUG("Rewind Speed : %.2fx", vessel::get_rewind_speed());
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