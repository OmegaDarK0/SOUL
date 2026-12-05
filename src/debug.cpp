#include <cstdio>
#include "debug.hpp"
#include "components.hpp"
#include "scene.hpp"

namespace soul {

#if SOUL_DEVTOOLS
    namespace {
        bool s_enabled = false;
        constexpr int32 GLYPH_W = 5;
        constexpr int32 GLYPH_H = 7;
        constexpr int32 CELL_W  = 6;
        constexpr int32 CELL_H  = 8;
        constexpr int32 ATLAS_COLS = 16;
        constexpr int32 ATLAS_ROWS = 3;
        constexpr int32 ATLAS_W = ATLAS_COLS * CELL_W; // 96
        constexpr int32 ATLAS_H = ATLAS_ROWS * CELL_H; // 24

        // Embedded 5x7 uppercase + digits + punctuation (48 slots: 0..47)
        // 0: space | 1..10: '0'..'9' | 11..36: 'A'..'Z' | 37..47: . : / % ( ) [ ] | - +
        constexpr uint8 FONT_5X7[48][GLYPH_H] = {
            // 0: ' '
            {0b00000, 0b00000, 0b00000, 0b00000, 0b00000, 0b00000, 0b00000},
            // 1..10: '0'..'9'
            {0b01110, 0b10001, 0b10011, 0b10101, 0b11001, 0b10001, 0b01110}, // 0
            {0b00100, 0b01100, 0b00100, 0b00100, 0b00100, 0b00100, 0b01110}, // 1
            {0b01110, 0b10001, 0b00001, 0b00110, 0b01000, 0b10000, 0b11111}, // 2
            {0b11110, 0b00001, 0b00001, 0b01110, 0b00001, 0b00001, 0b11110}, // 3
            {0b00010, 0b00110, 0b01010, 0b10010, 0b11111, 0b00010, 0b00010}, // 4
            {0b11111, 0b10000, 0b11110, 0b00001, 0b00001, 0b10001, 0b01110}, // 5
            {0b01110, 0b10000, 0b10000, 0b11110, 0b10001, 0b10001, 0b01110}, // 6
            {0b11111, 0b00001, 0b00010, 0b00100, 0b01000, 0b01000, 0b01000}, // 7
            {0b01110, 0b10001, 0b10001, 0b01110, 0b10001, 0b10001, 0b01110}, // 8
            {0b01110, 0b10001, 0b10001, 0b01111, 0b00001, 0b00001, 0b01110}, // 9
            // 11..36: 'A'..'Z'
            {0b01110, 0b10001, 0b10001, 0b11111, 0b10001, 0b10001, 0b10001}, // A
            {0b11110, 0b10001, 0b10001, 0b11110, 0b10001, 0b10001, 0b11110}, // B
            {0b01110, 0b10001, 0b10000, 0b10000, 0b10000, 0b10001, 0b01110}, // C
            {0b11110, 0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b11110}, // D
            {0b11111, 0b10000, 0b10000, 0b11110, 0b10000, 0b10000, 0b11111}, // E
            {0b11111, 0b10000, 0b10000, 0b11110, 0b10000, 0b10000, 0b10000}, // F
            {0b01110, 0b10001, 0b10000, 0b10111, 0b10001, 0b10001, 0b01110}, // G
            {0b10001, 0b10001, 0b10001, 0b11111, 0b10001, 0b10001, 0b10001}, // H
            {0b01110, 0b00100, 0b00100, 0b00100, 0b00100, 0b00100, 0b01110}, // I
            {0b00111, 0b00010, 0b00010, 0b00010, 0b00010, 0b10010, 0b01100}, // J
            {0b10001, 0b10010, 0b10100, 0b11000, 0b10100, 0b10010, 0b10001}, // K
            {0b10000, 0b10000, 0b10000, 0b10000, 0b10000, 0b10000, 0b11111}, // L
            {0b10001, 0b11011, 0b10101, 0b10101, 0b10001, 0b10001, 0b10001}, // M
            {0b10001, 0b11001, 0b10101, 0b10011, 0b10001, 0b10001, 0b10001}, // N
            {0b01110, 0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b01110}, // O
            {0b11110, 0b10001, 0b10001, 0b11110, 0b10000, 0b10000, 0b10000}, // P
            {0b01110, 0b10001, 0b10001, 0b10001, 0b10101, 0b10010, 0b01101}, // Q
            {0b11110, 0b10001, 0b10001, 0b11110, 0b10100, 0b10010, 0b10001}, // R
            {0b01111, 0b10000, 0b10000, 0b01110, 0b00001, 0b00001, 0b11110}, // S
            {0b11111, 0b00100, 0b00100, 0b00100, 0b00100, 0b00100, 0b00100}, // T
            {0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b01110}, // U
            {0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b01010, 0b00100}, // V
            {0b10001, 0b10001, 0b10001, 0b10101, 0b10101, 0b11011, 0b10001}, // W
            {0b10001, 0b10001, 0b01010, 0b00100, 0b01010, 0b10001, 0b10001}, // X
            {0b10001, 0b10001, 0b01010, 0b00100, 0b00100, 0b00100, 0b00100}, // Y
            {0b11111, 0b00001, 0b00010, 0b00100, 0b01000, 0b10000, 0b11111}, // Z
            // 37..47: . : / % ( ) [ ] | - +
            {0b00000, 0b00000, 0b00000, 0b00000, 0b00000, 0b01100, 0b01100}, // .
            {0b00000, 0b01100, 0b01100, 0b00000, 0b01100, 0b01100, 0b00000}, // :
            {0b00001, 0b00010, 0b00010, 0b00100, 0b01000, 0b01000, 0b10000}, // /
            {0b11001, 0b11010, 0b00010, 0b00100, 0b01000, 0b01011, 0b10011}, // %
            {0b00010, 0b00100, 0b01000, 0b01000, 0b01000, 0b00100, 0b00010}, // (
            {0b01000, 0b00100, 0b00010, 0b00010, 0b00010, 0b00100, 0b01000}, // )
            {0b01110, 0b01000, 0b01000, 0b01000, 0b01000, 0b01000, 0b01110}, // [
            {0b01110, 0b00010, 0b00010, 0b00010, 0b00010, 0b00010, 0b01110}, // ]
            {0b00100, 0b00100, 0b00100, 0b00100, 0b00100, 0b00100, 0b00100}, // |
            {0b00000, 0b00000, 0b00000, 0b11111, 0b00000, 0b00000, 0b00000}, // -
            {0b00000, 0b00100, 0b00100, 0b11111, 0b00100, 0b00100, 0b00000}  // +
        };

        VoidTexture* s_font_tex = nullptr;

        uint32 char_to_glyph(char c) {
            if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
            if (c >= '0' && c <= '9') return 1u + static_cast<uint32>(c - '0');
            if (c >= 'A' && c <= 'Z') return 11u + static_cast<uint32>(c - 'A');
            switch (c) {
                case '.': return 37u;
                case ':': return 38u;
                case '/': return 39u;
                case '%': return 40u;
                case '(': return 41u;
                case ')': return 42u;
                case '[': return 43u;
                case ']': return 44u;
                case '|': return 45u;
                case '-': return 46u;
                case '+': return 47u;
                default:  return 0u;
            }
        }

        const VoidTexture* ensure_font_texture(const VoidWindow* window) {
            if (s_font_tex != nullptr) return s_font_tex;

            uint32 pixels[ATLAS_W * ATLAS_H] = {};
            for (int32 g = 0; g < 48; ++g) {
                const int32 base_x = (g % ATLAS_COLS) * CELL_W;
                const int32 base_y = (g / ATLAS_COLS) * CELL_H;
                for (int32 row = 0; row < GLYPH_H; ++row) {
                    const uint8 bits = FONT_5X7[g][row];
                    for (int32 col = 0; col < GLYPH_W; ++col) {
                        if ((bits & (1u << (4 - col))) != 0) {
                            pixels[(base_y + row) * ATLAS_W + (base_x + col)] = 0xFFFFFFFFu;
                        }
                    }
                }
            }

            s_font_tex = void_texture_create_from_pixels(window, ATLAS_W, ATLAS_H, pixels);
            if (s_font_tex != nullptr) {
                void_texture_set_blend_mode(s_font_tex, VOID_BLEND_BLEND);
                void_texture_set_filter(s_font_tex, VOID_FILTER_NEAREST);
            }
            return s_font_tex;
        }

        void draw_text(const VoidWindow* window, const float x, const float y,
                       const char* text, const uint8 r, const uint8 g, const uint8 b,
                       const uint8 a = 255, const float scale = 1.0f) {
            const VoidTexture* font = ensure_font_texture(window);
            if (font == nullptr || text == nullptr) return;

            void_texture_set_color(font, r, g, b);
            void_texture_set_alpha(font, a);

            const float gw = static_cast<float>(GLYPH_W) * scale;
            const float gh = static_cast<float>(GLYPH_H) * scale;
            const float step = static_cast<float>(CELL_W) * scale;

            float cx = x;
            for (const char* p = text; *p != '\0'; ++p) {
                if (const uint32 idx = char_to_glyph(*p); idx > 0) {
                    const int src_x = static_cast<int>(idx % ATLAS_COLS) * CELL_W;
                    const int src_y = static_cast<int>(idx / ATLAS_COLS) * CELL_H;
                    void_texture_draw_ex(window, font,
                                         src_x, src_y, GLYPH_W, GLYPH_H,
                                         cx, y, gw, gh,
                                         0.0, nullptr, VOID_FLIP_NONE);
                }
                cx += step;
            }
        }

        void format_bytes(char* dst, const size_t cap, const uint64 bytes) {
            if (bytes >= MiB) {
                std::snprintf(dst, cap, "%.1fM", static_cast<double>(bytes) / static_cast<double>(MiB));
            } else if (bytes >= KiB) {
                std::snprintf(dst, cap, "%" PRIu64 "K", bytes / KiB);
            } else {
                std::snprintf(dst, cap, "%" PRIu64 "B", bytes);
            }
        }

        void draw_arena_gauge(const VoidWindow* window, const VoidArena* arena,
                              const float x, const float y, const float w, const float h) {
            if (arena == nullptr) return;

            const auto [name, used, capacity] = void_arena_get_stats(arena);
            float ratio = capacity > 0
                ? static_cast<float>(used) / static_cast<float>(capacity)
                : 0.0f;
            if (ratio < 0.0f) ratio = 0.0f;
            if (ratio > 1.0f) ratio = 1.0f;

            uint8 fill_r = 45, fill_g = 205, fill_b = 125;
            if (ratio >= 0.90f) {
                fill_r = 235; fill_g = 65; fill_b = 65;
            } else if (ratio >= 0.70f) {
                fill_r = 240; fill_g = 180; fill_b = 40;
            }

            char used_buf[16];
            char cap_buf[16];
            format_bytes(used_buf, sizeof(used_buf), used);
            format_bytes(cap_buf, sizeof(cap_buf), capacity);

            char label[48];
            std::snprintf(label, sizeof(label), "%s %s/%s",
                          name != nullptr ? name : "ARENA",
                          used_buf, cap_buf);

            draw_text(window, x, y, label, 210, 220, 230, 255, 1.0f);

            const float bar_y = y + 10.0f;
            const float bar_h = h - 10.0f;
            void_render_rect(window, x, bar_y, w, bar_h, 28, 32, 42, 235, true);
            if (const float fill_w = w * ratio; fill_w > 0.0f) {
                void_render_rect(window, x, bar_y, fill_w, bar_h, fill_r, fill_g, fill_b, 230, true);
            }
            void_render_rect(window, x, bar_y, w, bar_h, 75, 85, 105, 255, false);
        }

        vec2f get_parallax(const registry& world, const entity e) {
            return world.has_component<parallax>(e)
                ? world.get_component<parallax>(e).factor
                : vec2f{.x = 1.0f, .y = 1.0f};
        }
    }

    void debug::set_enabled(const bool enabled) {
        s_enabled = enabled;
    }

    bool debug::is_enabled() {
        return s_enabled;
    }

    void debug::draw_world(registry& world, const VoidWindow* window,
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
            if (world.has_component<render_target>(e) && world.get_component<render_target>(e).texture.is_valid()) continue;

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

        for (const entity e : world.get_view<transform, relationship>()) {
            const entity parent = world.get_component<relationship>(e).parent;
            if (parent == NULL_ENTITY || !world.is_alive(parent) || !world.has_component<transform>(parent)) continue;

            const auto& cp = world.get_component<transform>(e).position;
            const auto& pp = world.get_component<transform>(parent).position;
            const float x1 = (pp.x - view_x) * view_ppu + center_x;
            const float y1 = (pp.y - view_y) * view_ppu + center_y;
            const float x2 = (cp.x - view_x) * view_ppu + center_x;
            const float y2 = (cp.y - view_y) * view_ppu + center_y;
            void_render_line(window, x1, y1, x2, y2, 0, 220, 255, 255);
        }
    }

    void debug::draw_status_bar(const registry& world, const VoidWindow* window, const memory_arenas& arenas) {
        const auto [logic_w, logic_h] = world.get_context<cfg::window>();
        const auto& tm = world.get_context<time_metrics>();

        const auto w = static_cast<float>(logic_w);
        const auto h = static_cast<float>(logic_h);
        constexpr float BAR_H = 48.0f;
        constexpr float PAD_X = 8.0f;
        const float bar_y = h - BAR_H;

        // Translucent dark background + top separator line
        void_render_rect(window, 0.0f, bar_y, w, BAR_H, 10, 13, 18, 220, true);
        void_render_line(window, 0.0f, bar_y, w, bar_y, 70, 130, 175, 255);

        // Row 1: FPS, frame_ms, entity count, tick, time scale, rewind count
        uint8 fps_r = 65, fps_g = 230, fps_b = 125;
        if (tm.fps < 30.0f) {
            fps_r = 240; fps_g = 75; fps_b = 75;
        } else if (tm.fps < 55.0f) {
            fps_r = 240; fps_g = 195; fps_b = 55;
        }

        char fps_line[48];
        std::snprintf(fps_line, sizeof(fps_line), "FPS:%4.0f (%5.2fMS)", tm.fps, tm.frame_ms);
        draw_text(window, PAD_X, bar_y + 6.0f, fps_line, fps_r, fps_g, fps_b, 255, 1.0f);

        char sim_line[128];
        std::snprintf(sim_line, sizeof(sim_line),
                      "| ENT:%" PRIu32 " | TICK:%" PRIu64 " | SPD:%.2fX | SNAP:%" PRIu32,
                      world.get_alive_count(),
                      tm.tick,
                      tm.time_scale,
                      vessel::get_rewind_count());
        draw_text(window, PAD_X + 114.0f, bar_y + 6.0f, sim_line, 200, 210, 225, 255, 1.0f);

        if (vessel::is_rewinding()) {
            draw_text(window, w - 74.0f, bar_y + 6.0f, "[REWIND]", 255, 140, 50, 255, 1.0f);
        } else if (tm.time_scale == 0.0f) {
            draw_text(window, w - 74.0f, bar_y + 6.0f, "[PAUSED]", 245, 215, 75, 255, 1.0f);
        }

        // Row 2: 5 Arena memory gauges via void_arena_get_stats
        const VoidArena* list[5] = {
            arenas.root,
            arenas.engine,
            arenas.world,
            arenas.stage,
            arenas.frame
        };

        constexpr float GAP = 8.0f;
        const float gauge_w = (w - PAD_X * 2.0f - GAP * 4.0f) / 5.0f;
        const float gauge_y = bar_y + 20.0f;

        for (uint32 i = 0; i < 5; ++i) {
            constexpr float GAUGE_H = 22.0f;
            const float gx = PAD_X + static_cast<float>(i) * (gauge_w + GAP);
            draw_arena_gauge(window, list[i], gx, gauge_y, gauge_w, GAUGE_H);
        }
    }

    void debug::exit() {
        if (s_font_tex != nullptr) {
            void_texture_destroy(s_font_tex);
            s_font_tex = nullptr;
        }
    }
#else
    void debug::draw_status_bar(const registry&, const VoidWindow*, const memory_arenas&) {}
    void debug::exit() {}
#endif

}