#ifndef SOUL_DEBUG_HPP
#define SOUL_DEBUG_HPP

#include "void.h"
#include "soul.hpp"
#include "memory.hpp"

namespace soul {

    struct debug {
#if SOUL_DEVTOOLS
        static void set_enabled(bool enabled);
        [[nodiscard]] static bool is_enabled();
        static void draw_world(registry& world, const VoidWindow* window,
                               float view_x, float view_y, float view_ppu,
                               float center_x, float center_y);
        static void draw_status_bar(const registry& world, const VoidWindow* window,
                                    const memory_arenas& arenas);
        static void exit();
#else
        static constexpr void set_enabled(bool) {}
        [[nodiscard]] static constexpr bool is_enabled() { return false; }
        static constexpr void draw_world(registry&, const VoidWindow*, float, float, float, float, float) {}
        static constexpr void draw_status_bar(const registry&, const VoidWindow*, const memory_arenas&) {}
        static constexpr void exit() {}
#endif
    };

}

#endif //SOUL_DEBUG_HPP