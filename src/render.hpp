#ifndef SOUL_RENDER_HPP
#define SOUL_RENDER_HPP

#include "void.h"
#include "soul.hpp"
#include "asset.hpp"

namespace soul {

    struct render {
        static void init(uint32 max_commands, VoidArena* arena = nullptr);
        static void configure_target(asset target, color clear_color, bool auto_clear = true);
        static void clear_target(VoidWindow* window, asset_manager& assets, asset target, color clear_color);
        static void reset_targets();

        static void draw_entities(registry& world, const VoidWindow* window, const asset_manager& assets,
                                  float view_x, float view_y, float view_ppu,
                                  float center_x, float center_y, asset filter_target = {});
        static void draw_debug(registry& world, const VoidWindow* window,
                               float view_x, float view_y, float view_ppu,
                               float center_x, float center_y);
        static void draw_ui(registry& world, const VoidWindow* window, const asset_manager& assets,
                            asset filter_target = {});
        static void update(registry& world, VoidWindow* window, asset_manager& assets);
    };

}

#endif //SOUL_RENDER_HPP