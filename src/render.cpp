#include "render.hpp"
#include "scene.hpp"
#include "input.hpp"
#include "memory.hpp"
#include "utils.hpp"

namespace soul {

    namespace {
        struct render_command {
            float x = 0.0f, y = 0.0f, z = 0.0f;
            float w = 0.0f, h = 0.0f;
            float pivot_x = 0.5f, pivot_y = 0.5f;
            double angle = 0.0;
            color_u8 tint = {};
            asset texture = {};
            VoidFlipMode flip = VOID_FLIP_NONE;
        };
    }

    static render_command* s_render_queue = nullptr;
    static uint32 s_max_render_commands = 0;

    void render::init(const uint32 max_commands, VoidArena* arena) {
        s_max_render_commands = max_commands;
        s_render_queue = arena_make_array<render_command>(max_commands, arena);
        SOUL_ASSERT(s_render_queue != nullptr);
    }

    void render::draw_entities(registry& world, const VoidWindow* window, const asset_manager& assets,
                               const float view_x, const float view_y, const float view_ppu,
                               const float center_x, const float center_y) {
        uint32 cmd_count = 0;

        for (const entity e : world.get_view<sprite, transform>()) {
            if (cmd_count >= s_max_render_commands) break;

            const auto&[texture, tint, dimension, offset, pivot, scroll, flip] = world.get_component<sprite>(e);
            const auto&[position, rotation, scale]  = world.get_component<transform>(e);

            const float size_w = dimension.x * scale.x * view_ppu;
            const float size_h = dimension.y * scale.y * view_ppu;
            const float world_x = position.x + offset.x;
            const float world_y = position.y + offset.y;
            const float screen_x = (world_x - view_x * scroll.x) * view_ppu + center_x - size_w * pivot.x;
            const float screen_y = (world_y - view_y * scroll.y) * view_ppu + center_y - size_h * pivot.y;

            s_render_queue[cmd_count++] = {
                .x = screen_x, .y = screen_y, .z = position.z,
                .w = size_w, .h = size_h,
                .pivot_x = pivot.x, .pivot_y = pivot.y,
                .angle = static_cast<double>(rotation.z),
                .tint = utils::to_u8(tint),
                .texture = texture,
                .flip = static_cast<VoidFlipMode>(flip)
            };
        }

        std::stable_sort(s_render_queue, s_render_queue + cmd_count,
                         [](const render_command& a, const render_command& b) {
                             return a.z < b.z;
                         });

        for (uint32 i = 0; i < cmd_count; ++i) {
            const auto& cmd = s_render_queue[i];
            if (const VoidTexture* texture = assets.get_texture(cmd.texture)) {
                const int tex_w = void_texture_get_width(texture);
                const int tex_h = void_texture_get_height(texture);
                const VoidPoint pivot = {.x = cmd.w * cmd.pivot_x, .y = cmd.h * cmd.pivot_y};

                void_texture_set_color(texture, cmd.tint.r, cmd.tint.g, cmd.tint.b);
                void_texture_set_alpha(texture, cmd.tint.a);
                void_texture_draw_ex(window, texture,
                                     0, 0, tex_w, tex_h,
                                     cmd.x, cmd.y, cmd.w, cmd.h,
                                     cmd.angle, &pivot, cmd.flip);
            } else {
                void_render_rect(window, cmd.x, cmd.y, cmd.w, cmd.h,
                                 cmd.tint.r, cmd.tint.g, cmd.tint.b, cmd.tint.a, true);
            }
        }
    }

    void render::draw_debug(registry& world, const VoidWindow* window,
                            const float view_x, const float view_y, const float view_ppu,
                            const float center_x, const float center_y) {
        const float half_grid_w = static_cast<float>(scene::grid_width) * scene::cell_size * 0.5f;
        const float half_grid_h = static_cast<float>(scene::grid_height) * scene::cell_size * 0.5f;
        const float start_x = -half_grid_w;
        const float start_y = -half_grid_h;

        for (uint32 i = 0; i <= scene::grid_width; ++i) {
            const float world_x = start_x + static_cast<float>(i) * scene::cell_size;
            const float screen_x = (world_x - view_x) * view_ppu + center_x;
            const float screen_y_start = (start_y - view_y) * view_ppu + center_y;
            const float screen_y_end = (start_y + static_cast<float>(scene::grid_height) * scene::cell_size - view_y) * view_ppu + center_y;
            void_render_line(window, screen_x, screen_y_start, screen_x, screen_y_end, 50, 50, 50, 255);
        }
        for (uint32 i = 0; i <= scene::grid_height; ++i) {
            const float world_y = start_y + static_cast<float>(i) * scene::cell_size;
            const float screen_y = (world_y - view_y) * view_ppu + center_y;
            const float screen_x_start = (start_x - view_x) * view_ppu + center_x;
            const float screen_x_end = (start_x + static_cast<float>(scene::grid_width) * scene::cell_size - view_x) * view_ppu + center_x;
            void_render_line(window, screen_x_start, screen_y, screen_x_end, screen_y, 50, 50, 50, 255);
        }

        for (const entity e : world.get_view<transform, sprite>()) {
            const auto& t = world.get_component<transform>(e);
            const auto& s = world.get_component<sprite>(e);
            const float w = s.dimension.x * t.scale.x * view_ppu;
            const float h = s.dimension.y * t.scale.y * view_ppu;
            const float x = (t.position.x + s.offset.x - view_x * s.scroll.x) * view_ppu + center_x - w * s.pivot.x;
            const float y = (t.position.y + s.offset.y - view_y * s.scroll.y) * view_ppu + center_y - h * s.pivot.y;
            void_render_rect(window, x, y, w, h, 0, 255, 0, 255, false);
        }

        for (const entity e : world.get_view<transform, size>()) {
            const auto& t = world.get_component<transform>(e);
            const auto&[dimension] = world.get_component<size>(e);
            const float w = dimension.x * t.scale.x * view_ppu;
            const float h = dimension.y * t.scale.y * view_ppu;
            const float x = (t.position.x - view_x) * view_ppu + center_x - w * 0.5f;
            const float y = (t.position.y - view_y) * view_ppu + center_y - h * 0.5f;
            void_render_rect(window, x, y, w, h, 255, 0, 0, 255, false);
        }
    }

    void render::update(registry& world, const VoidWindow* window, const asset_manager& assets) {
        const auto [logic_width, logic_height] = world.get_context<config::window>();
        void_render_clear(window, 0, 0, 0, 255);

        float view_x = 0.0f;
        float view_y = 0.0f;
        float view_ppu = 1.0f;
        for (const entity e : world.get_view<viewport, transform>()) {
            const auto& c_trans = world.get_component<transform>(e);
            const auto&[ppu, is_tracking] = world.get_component<viewport>(e);
            view_x = c_trans.position.x;
            view_y = c_trans.position.y;
            view_ppu = ppu;
            break;
        }

        const float center_x = static_cast<float>(logic_width) * 0.5f;
        const float center_y = static_cast<float>(logic_height) * 0.5f;

        draw_entities(world, window, assets, view_x, view_y, view_ppu, center_x, center_y);

#ifndef NDEBUG
        if (input::is_debug_enabled()) {
            draw_debug(world, window, view_x, view_y, view_ppu, center_x, center_y);
        }
#endif

        void_render_present(window);
    }

}