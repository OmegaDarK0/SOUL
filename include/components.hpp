#ifndef SOUL_COMPONENTS_HPP
#define SOUL_COMPONENTS_HPP

#include "souldef.hpp"
#include "math.hpp"

namespace soul {

    namespace config {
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

}

#endif //SOUL_COMPONENTS_HPP