#include <algorithm>
#include "render.hpp"
#include "components.hpp"
#include "memory.hpp"
#include "scene.hpp"
#include "input.hpp"
#include "utils.hpp"

namespace soul {

    namespace {
        enum class render_kind : uint8 {
            sprite = 0,
            text = 1
        };

        struct render_command {
            render_kind kind = render_kind::sprite;
            float x = 0.0f, y = 0.0f, z = 0.0f;
            float w = 0.0f, h = 0.0f;
            float pivot_x = 0.5f, pivot_y = 0.5f;
            double angle = 0.0;
            vec4i src_rect = {};
            color_u8 tint = {};
            asset texture = {};
            VoidFlipMode flip = VOID_FLIP_NONE;
            VoidBlendMode blend = VOID_BLEND_BLEND;
            VoidFilterMode filter = VOID_FILTER_NEAREST;
            const text* text_ptr = nullptr;
        };

        render_state get_render_state(const registry& world, const entity e) {
            return world.has_component<render_state>(e)
                ? world.get_component<render_state>(e)
                : render_state{};
        }

        vec4i get_sprite_region(const registry& world, const entity e) {
            return world.has_component<sprite_region>(e)
                ? world.get_component<sprite_region>(e).rect
                : vec4i{};
        }

        vec2f get_parallax(const registry& world, const entity e) {
            return world.has_component<parallax>(e)
                ? world.get_component<parallax>(e).factor
                : vec2f{.x = 1.0f, .y = 1.0f};
        }

        void draw_sprite_command(const VoidWindow* window, const asset_manager& assets, const render_command& cmd) {
            if (const VoidTexture* texture = assets.get_texture(cmd.texture)) {
                const bool has_region = cmd.src_rect.z > 0 && cmd.src_rect.w > 0;
                const int src_x = has_region ? cmd.src_rect.x : 0;
                const int src_y = has_region ? cmd.src_rect.y : 0;
                const int src_w = has_region ? cmd.src_rect.z : void_texture_get_width(texture);
                const int src_h = has_region ? cmd.src_rect.w : void_texture_get_height(texture);
                const VoidPoint pivot = {.x = cmd.w * cmd.pivot_x, .y = cmd.h * cmd.pivot_y};

                void_texture_set_blend_mode(texture, cmd.blend);
                void_texture_set_filter(texture, cmd.filter);
                void_texture_set_color(texture, cmd.tint.r, cmd.tint.g, cmd.tint.b);
                void_texture_set_alpha(texture, cmd.tint.a);
                void_texture_draw_ex(window, texture,
                                     src_x, src_y, src_w, src_h,
                                     cmd.x, cmd.y, cmd.w, cmd.h,
                                     cmd.angle, &pivot, cmd.flip);
            } else {
                void_render_rect(window, cmd.x, cmd.y, cmd.w, cmd.h,
                                 cmd.tint.r, cmd.tint.g, cmd.tint.b, cmd.tint.a, true);
            }
        }

        float measure_line_width(const char* line_start, const text& txt, const float scale_x) {
            uint32 count = 0;
            while (line_start[count] != '\0' && line_start[count] != '\n') {
                ++count;
            }
            if (count == 0) return 0.0f;
            const float glyph_w = static_cast<float>(txt.font.glyph_width) * scale_x;
            const float spacing = txt.letter_spacing * scale_x;
            return static_cast<float>(count) * glyph_w + static_cast<float>(count - 1) * spacing;
        }

        void draw_text_command(const VoidWindow* window, const asset_manager& assets, const render_command& cmd) {
            const text* txt = cmd.text_ptr;
            if (txt == nullptr || txt->content[0] == '\0' || txt->font.columns == 0) return;

            const VoidTexture* texture = assets.get_texture(txt->font.texture);
            if (texture == nullptr) return;

            const float scale_x = cmd.w;
            const float scale_y = cmd.h;
            const float glyph_w = static_cast<float>(txt->font.glyph_width) * scale_x;
            const float glyph_h = static_cast<float>(txt->font.glyph_height) * scale_y;
            const float step_x  = glyph_w + txt->letter_spacing * scale_x;
            const float step_y  = glyph_h + txt->line_spacing * scale_y;

            auto compute_line_x = [&](const char* line_ptr) -> float {
                if (txt->align == text_align::left) return cmd.x;
                const float line_w = measure_line_width(line_ptr, *txt, scale_x);
                return txt->align == text_align::center ? cmd.x - line_w * 0.5f : cmd.x - line_w;
            };

            void_texture_set_blend_mode(texture, cmd.blend);
            void_texture_set_filter(texture, cmd.filter);
            void_texture_set_color(texture, cmd.tint.r, cmd.tint.g, cmd.tint.b);
            void_texture_set_alpha(texture, cmd.tint.a);

            float cursor_x = compute_line_x(txt->content);
            float cursor_y = cmd.y;

            for (uint32 i = 0; i < text::MAX_LENGTH && txt->content[i] != '\0'; ++i) {
                const auto ch = static_cast<uint8>(txt->content[i]);

                if (ch == '\n') {
                    cursor_y += step_y;
                    cursor_x = compute_line_x(&txt->content[i + 1]);
                    continue;
                }

                if (ch >= txt->font.first_char && ch <= txt->font.last_char) {
                    const auto idx = static_cast<uint32>(ch - txt->font.first_char);
                    const int src_x = static_cast<int>(idx % txt->font.columns * txt->font.glyph_width);
                    const int src_y = static_cast<int>(idx / txt->font.columns * txt->font.glyph_height);

                    void_texture_draw_ex(window, texture,
                                         src_x, src_y,
                                         static_cast<int>(txt->font.glyph_width),
                                         static_cast<int>(txt->font.glyph_height),
                                         cursor_x, cursor_y, glyph_w, glyph_h,
                                         0.0, nullptr, VOID_FLIP_NONE);
                }

                cursor_x += step_x;
            }
        }

        void flush_render_queue(const VoidWindow* window, const asset_manager& assets,
                                render_command* queue, const uint32 count) {
            if (count == 0) return;

            std::stable_sort(queue, queue + count,
                             [](const render_command& a, const render_command& b) {
                                 return a.z < b.z;
                             });

            for (uint32 i = 0; i < count; ++i) {
                if (queue[i].kind == render_kind::text) {
                    draw_text_command(window, assets, queue[i]);
                } else {
                    draw_sprite_command(window, assets, queue[i]);
                }
            }
        }

        constexpr uint32 MAX_RENDER_TARGETS = 16;

        struct target_config {
            asset texture = {};
            color_u8 clear_color = {.r = 0, .g = 0, .b = 0, .a = 0};
            bool auto_clear = true;
        };

        target_config s_target_configs[MAX_RENDER_TARGETS] = {};
        uint32 s_target_config_count = 0;

        asset get_entity_target(const registry& world, const entity e) {
            return world.has_component<render_target>(e)
                ? world.get_component<render_target>(e).texture
                : asset{};
        }

        const target_config* find_target_config(const asset target) {
            for (uint32 i = 0; i < s_target_config_count; ++i) {
                if (s_target_configs[i].texture == target) return &s_target_configs[i];
            }
            return nullptr;
        }

        void push_unique_target(asset* list, uint32& count, const asset target) {
            if (!target.is_valid() || count >= MAX_RENDER_TARGETS) return;
            for (uint32 i = 0; i < count; ++i) {
                if (list[i] == target) return;
            }
            list[count++] = target;
        }

    }

    static render_command* s_render_queue = nullptr;
    static uint32 s_max_render_commands = 0;

    void render::init(const uint32 max_commands, VoidArena* arena) {
        s_max_render_commands = max_commands;
        s_render_queue = arena_make_array<render_command>(max_commands, arena);
        SOUL_ASSERT(s_render_queue != nullptr);
    }

    void render::configure_target(const asset target, const color clear_color, const bool auto_clear) {
        if (!target.is_valid()) return;
        const color_u8 c = utils::to_u8(clear_color);
        for (uint32 i = 0; i < s_target_config_count; ++i) {
            if (s_target_configs[i].texture == target) {
                s_target_configs[i].clear_color = c;
                s_target_configs[i].auto_clear = auto_clear;
                return;
            }
        }
        if (s_target_config_count < MAX_RENDER_TARGETS) {
            s_target_configs[s_target_config_count++] = {
                .texture = target,
                .clear_color = c,
                .auto_clear = auto_clear
            };
        }
    }

    void render::clear_target(VoidWindow* window, asset_manager& assets, const asset target, const color clear_color) {
        VoidTexture* tex = assets.get_texture_mut(target);
        if (window == nullptr || tex == nullptr) return;
        if (void_window_set_render_target(window, tex)) {
            const color_u8 c = utils::to_u8(clear_color);
            void_render_clear(window, c.r, c.g, c.b, c.a);
            void_window_set_render_target(window, nullptr);
        }
    }

    void render::reset_targets() {
        s_target_config_count = 0;
    }

    void render::draw_entities(registry& world, const VoidWindow* window, const asset_manager& assets,
                               const float view_x, const float view_y, const float view_ppu,
                               const float center_x, const float center_y, asset filter_target) {
        uint32 cmd_count = 0;

        for (const entity e : world.get_view<sprite, transform>()) {
            if (cmd_count >= s_max_render_commands) break;
            if (world.has_component<hidden>(e) || world.has_component<screen_space>(e)) continue;
            if (get_entity_target(world, e) != filter_target) continue;

            const auto&[texture, tint, dimension, offset, pivot, flip] = world.get_component<sprite>(e);
            const auto&[position, rotation, scale] = world.get_component<transform>(e);
            const auto [blend, filter] = get_render_state(world, e);
            const vec2f scroll = get_parallax(world, e);

            const float size_w = dimension.x * scale.x * view_ppu;
            const float size_h = dimension.y * scale.y * view_ppu;
            const float world_x = position.x + offset.x;
            const float world_y = position.y + offset.y;
            const float screen_x = (world_x - view_x * scroll.x) * view_ppu + center_x - size_w * pivot.x;
            const float screen_y = (world_y - view_y * scroll.y) * view_ppu + center_y - size_h * pivot.y;

            s_render_queue[cmd_count++] = {
                .kind = render_kind::sprite,
                .x = screen_x, .y = screen_y, .z = position.z,
                .w = size_w, .h = size_h,
                .pivot_x = pivot.x, .pivot_y = pivot.y,
                .angle = static_cast<double>(rotation.z),
                .src_rect = get_sprite_region(world, e),
                .tint = utils::to_u8(tint),
                .texture = texture,
                .flip = static_cast<VoidFlipMode>(flip),
                .blend = static_cast<VoidBlendMode>(blend),
                .filter = static_cast<VoidFilterMode>(filter)
            };
        }

        for (const entity e : world.get_view<text, transform>()) {
            if (cmd_count >= s_max_render_commands) break;
            if (world.has_component<hidden>(e) || world.has_component<screen_space>(e)) continue;
            if (get_entity_target(world, e) != filter_target) continue;

            const auto& txt = world.get_component<text>(e);
            if (txt.content[0] == '\0') continue;

            const auto&[position, rotation, scale] = world.get_component<transform>(e);
            const auto [blend, filter] = get_render_state(world, e);

            const vec2f scroll = get_parallax(world, e);
            const float screen_x = (position.x + txt.offset.x - view_x * scroll.x) * view_ppu + center_x;
            const float screen_y = (position.y + txt.offset.y - view_y * scroll.y) * view_ppu + center_y;

            s_render_queue[cmd_count++] = {
                .kind = render_kind::text,
                .x = screen_x, .y = screen_y, .z = position.z,
                .w = txt.scale * scale.x, .h = txt.scale * scale.y,
                .tint = utils::to_u8(txt.tint),
                .blend = static_cast<VoidBlendMode>(blend),
                .filter = static_cast<VoidFilterMode>(filter),
                .text_ptr = &txt
            };
        }

        flush_render_queue(window, assets, s_render_queue, cmd_count);
    }

    void render::draw_ui(registry& world, const VoidWindow* window, const asset_manager& assets, asset filter_target) {
        uint32 cmd_count = 0;

        for (const entity e : world.get_view<sprite, transform, screen_space>()) {
            if (cmd_count >= s_max_render_commands) break;
            if (world.has_component<hidden>(e)) continue;
            if (get_entity_target(world, e) != filter_target) continue;

            const auto&[texture, tint, dimension, offset, pivot, flip] = world.get_component<sprite>(e);
            const auto&[position, rotation, scale] = world.get_component<transform>(e);
            const auto [blend, filter] = get_render_state(world, e);

            const float size_w = dimension.x * scale.x;
            const float size_h = dimension.y * scale.y;
            const float screen_x = position.x + offset.x - size_w * pivot.x;
            const float screen_y = position.y + offset.y - size_h * pivot.y;

            s_render_queue[cmd_count++] = {
                .kind = render_kind::sprite,
                .x = screen_x, .y = screen_y, .z = position.z,
                .w = size_w, .h = size_h,
                .pivot_x = pivot.x, .pivot_y = pivot.y,
                .angle = static_cast<double>(rotation.z),
                .src_rect = get_sprite_region(world, e),
                .tint = utils::to_u8(tint),
                .texture = texture,
                .flip = static_cast<VoidFlipMode>(flip),
                .blend = static_cast<VoidBlendMode>(blend),
                .filter = static_cast<VoidFilterMode>(filter)
            };
        }

        for (const entity e : world.get_view<text, transform, screen_space>()) {
            if (cmd_count >= s_max_render_commands) break;
            if (world.has_component<hidden>(e)) continue;
            if (get_entity_target(world, e) != filter_target) continue;

            const auto& txt = world.get_component<text>(e);
            if (txt.content[0] == '\0') continue;

            const auto&[position, rotation, scale] = world.get_component<transform>(e);
            const auto [blend, filter] = get_render_state(world, e);

            s_render_queue[cmd_count++] = {
                .kind = render_kind::text,
                .x = position.x + txt.offset.x,
                .y = position.y + txt.offset.y,
                .z = position.z,
                .w = txt.scale * scale.x,
                .h = txt.scale * scale.y,
                .tint = utils::to_u8(txt.tint),
                .blend = static_cast<VoidBlendMode>(blend),
                .filter = static_cast<VoidFilterMode>(filter),
                .text_ptr = &txt
            };
        }

        flush_render_queue(window, assets, s_render_queue, cmd_count);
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
            if (world.has_component<hidden>(e) || world.has_component<screen_space>(e)) continue;

            const auto& t = world.get_component<transform>(e);
            const auto& s = world.get_component<sprite>(e);
            const vec2f scroll = get_parallax(world, e);
            const float w = s.dimension.x * t.scale.x * view_ppu;
            const float h = s.dimension.y * t.scale.y * view_ppu;
            const float x = (t.position.x + s.offset.x - view_x * scroll.x) * view_ppu + center_x - w * s.pivot.x;
            const float y = (t.position.y + s.offset.y - view_y * scroll.y) * view_ppu + center_y - h * s.pivot.y;
            void_render_rect(window, x, y, w, h, 0, 255, 0, 255, false);
        }

        for (const entity e : world.get_view<transform, collider>()) {
            const auto& t = world.get_component<transform>(e);
            const auto&[dimension] = world.get_component<collider>(e);
            const bool is_trig = world.has_component<trigger>(e);
            const float w = dimension.x * t.scale.x * view_ppu;
            const float h = dimension.y * t.scale.y * view_ppu;
            const float x = (t.position.x - view_x) * view_ppu + center_x - w * 0.5f;
            const float y = (t.position.y - view_y) * view_ppu + center_y - h * 0.5f;
            void_render_rect(window, x, y, w, h, 255, is_trig ? 220 : 0, 0, 255, false);
        }
    }

    void render::update(registry& world, VoidWindow* window, asset_manager& assets) {
        const auto [logic_width, logic_height] = world.get_context<cfg::window>();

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

        asset frame_targets[MAX_RENDER_TARGETS] = {};
        uint32 frame_target_count = 0;
        for (uint32 i = 0; i < s_target_config_count; ++i) {
            if (assets.is_valid(s_target_configs[i].texture)) {
                push_unique_target(frame_targets, frame_target_count, s_target_configs[i].texture);
            }
        }
        for (const entity e : world.get_view<render_target>()) {
            if (world.has_component<hidden>(e)) continue;
            push_unique_target(frame_targets, frame_target_count, world.get_component<render_target>(e).texture);
        }

        for (uint32 i = 0; i < frame_target_count; ++i) {
            const asset target = frame_targets[i];
            VoidTexture* tex = assets.get_texture_mut(target);
            if (tex == nullptr) continue;

            if (!void_window_set_render_target(window, tex)) continue;

            if (const target_config* cfg = find_target_config(target); cfg == nullptr) {
                void_render_clear(window, 0, 0, 0, 0);
            } else if (cfg->auto_clear) {
                void_render_clear(window, cfg->clear_color.r, cfg->clear_color.g, cfg->clear_color.b, cfg->clear_color.a);
            }

            const float fbo_cx = static_cast<float>(void_texture_get_width(tex)) * 0.5f;
            const float fbo_cy = static_cast<float>(void_texture_get_height(tex)) * 0.5f;
            draw_entities(world, window, assets, view_x, view_y, view_ppu, fbo_cx, fbo_cy, target);
            draw_ui(world, window, assets, target);
        }

        if (frame_target_count > 0) {
            void_window_set_render_target(window, nullptr);
        }

        void_render_clear(window, 0, 0, 0, 255);

        const float center_x = static_cast<float>(logic_width) * 0.5f;
        const float center_y = static_cast<float>(logic_height) * 0.5f;

        draw_entities(world, window, assets, view_x, view_y, view_ppu, center_x, center_y);

#ifndef NDEBUG
        if (input::is_debug_enabled()) {
            draw_debug(world, window, view_x, view_y, view_ppu, center_x, center_y);
        }
#endif

        draw_ui(world, window, assets);

        void_render_present(window);
    }

}