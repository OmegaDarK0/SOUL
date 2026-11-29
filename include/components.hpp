#ifndef SOUL_COMPONENTS_HPP
#define SOUL_COMPONENTS_HPP

#include <cstdio>
#include <cstdarg>
#include <cstring>
#include "math.hpp"

namespace soul {

    namespace cfg {
        struct window {
            uint32 logic_width  = 0;
            uint32 logic_height = 0;
        };

        struct physics {
            float world_width  = 0.0f;
            float world_height = 0.0f;
        };
    }

    namespace controller {
        struct player {};
    }

    struct viewport {
        float ppu = 1.0f;
        bool  is_tracking = false;
    };

    struct transform {
        vec3f position = {.x = 0.0f, .y = 0.0f, .z = 0.0f};
        vec3f rotation = {.x = 0.0f, .y = 0.0f, .z = 0.0f};
        vec3f scale = {.x = 1.0f, .y = 1.0f, .z = 1.0f};
    };

    struct velocity {
        vec3f direction = {.x = 0.0f, .y = 0.0f, .z = 0.0f};
        float speed = 0.0f;
    };

    struct body {
        float imass = 1.0f;
        float bounciness = 0.0f;
        bool  is_ghost = false;
    };

    struct size {
        vec2f dimension = {.x = 1.0f, .y = 1.0f};
    };

    struct sprite {
        asset texture = {};
        color tint = {.r = 1.0f, .g = 1.0f, .b = 1.0f, .a = 1.0f};
        vec2f dimension = {.x = 1.0f, .y = 1.0f};
        vec2f offset = {.x = 0.0f, .y = 0.0f};
        vec2f pivot = {.x = 0.5f, .y = 0.5f};
        vec2f scroll = {.x = 1.0f, .y = 1.0f};
        flip_mode flip = flip_mode::none;
    };

    enum class text_align : uint8 {
        left = 0,
        center = 1,
        right = 2
    };

    struct bitmap_font {
        asset texture = {};
        uint32 glyph_width = 8;
        uint32 glyph_height = 8;
        uint32 columns = 16;
        uint8 first_char = 32; // ' '
        uint8 last_char = 126; // '~'
    };

    struct text {
        static constexpr uint32 MAX_LENGTH = 128;

        char content[MAX_LENGTH] = {};
        bitmap_font font = {};
        color tint = {.r = 1.0f, .g = 1.0f, .b = 1.0f, .a = 1.0f};
        vec2f offset = {.x = 0.0f, .y = 0.0f};
        float scale = 1.0f;
        float letter_spacing = 0.0f;
        float line_spacing = 2.0f;
        text_align align = text_align::left;
        bool screen_space = true;
        bool visible = true;

        void set(const char* str) {
            if (str == nullptr) {
                content[0] = '\0';
                return;
            }
            std::strncpy(content, str, MAX_LENGTH - 1);
            content[MAX_LENGTH - 1] = '\0';
        }

        void format(const char* fmt, ...) {
            va_list args;
            va_start(args, fmt);
            std::vsnprintf(content, MAX_LENGTH, fmt, args);
            va_end(args);
        }
    };

    struct collision_event {
        entity a = NULL_ENTITY;
        entity b = NULL_ENTITY;
        vec2f normal = {.x = 0.0f, .y = 0.0f};
        float penetration = 0.0f;
        bool is_trigger = false;
    };

    struct sound_listener {
        float max_distance = 25.0f;
        float speed_of_sound = 0.0f;
        int32 priority = 0;
        bool active = true;
    };

    struct sound_params {
        asset sound = {};
        float volume = 1.0f;
        float max_distance = 0.0f;
        float cooldown = 0.0f;
        bool spatial = true;
    };

    struct sound_emitter {
        sound_params params = {};
        float timer = 0.0f;
        int32 channel = -1;
        bool loop = false;
        bool play = false;
    };

    struct sound_event {
        sound_params params = {};
        vec3f position = {.x = 0.0f, .y = 0.0f, .z = 0.0f};
    };

}

#endif //SOUL_COMPONENTS_HPP