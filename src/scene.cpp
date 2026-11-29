#include <algorithm>
#include "scene.hpp"
#include "memory.hpp"

namespace soul {

    uint32 scene::grid_width = 0;
    uint32 scene::grid_height = 0;
    float scene::cell_size = 0.0f;
    uint32 scene::max_cells = 0;

    static spatial_entry* s_entries = nullptr;
    static uint32* s_cell_starts = nullptr;
    static uint32* s_cell_counts = nullptr;
    static uint32 s_entry_count = 0;
    static uint32 s_max_entries = 0;

    void scene::init(const uint32 max_entities, const uint32 grid_w, const uint32 grid_h,
                     const float cell_s, VoidArena* arena) {
        grid_width = grid_w;
        grid_height = grid_h;
        cell_size = cell_s;
        max_cells = grid_width * grid_height;
        s_max_entries = max_entities * 4;

        s_entries = arena_make_array<spatial_entry>(s_max_entries, arena);
        s_cell_starts = arena_make_array<uint32>(max_cells, arena);
        s_cell_counts = arena_make_array<uint32>(max_cells, arena);
        SOUL_ASSERT(s_entries != nullptr && s_cell_starts != nullptr && s_cell_counts != nullptr);
    }

    void scene::get_cell_range(const vec3f& pos, const vec3f& scale, const collider& c,
                               int32& out_min_x, int32& out_min_y,
                               int32& out_max_x, int32& out_max_y) {
        const float half_grid_w = static_cast<float>(grid_width) * cell_size * 0.5f;
        const float half_grid_h = static_cast<float>(grid_height) * cell_size * 0.5f;
        const float half_w = c.dimension.x * scale.x * 0.5f;
        const float half_h = c.dimension.y * scale.y * 0.5f;

        const int32 max_cx = static_cast<int32>(grid_width) - 1;
        const int32 max_cy = static_cast<int32>(grid_height) - 1;

        out_min_x = static_cast<int32>(std::floor((pos.x - half_w + half_grid_w) / cell_size));
        out_max_x = static_cast<int32>(std::floor((pos.x + half_w + half_grid_w) / cell_size));
        out_min_y = static_cast<int32>(std::floor((pos.y - half_h + half_grid_h) / cell_size));
        out_max_y = static_cast<int32>(std::floor((pos.y + half_h + half_grid_h) / cell_size));

        out_min_x = std::clamp(out_min_x, 0, max_cx);
        out_max_x = std::clamp(out_max_x, 0, max_cx);
        out_min_y = std::clamp(out_min_y, 0, max_cy);
        out_max_y = std::clamp(out_max_y, 0, max_cy);
    }

    void scene::build_spatial_grid(registry& world) {
        s_entry_count = 0;
        for (uint32 i = 0; i < max_cells; ++i) {
            s_cell_starts[i] = 0;
            s_cell_counts[i] = 0;
        }

        for (const entity e : world.get_view<transform, collider>()) {
            const auto& t = world.get_component<transform>(e);
            const auto& c = world.get_component<collider>(e);

            int32 min_x = 0, min_y = 0, max_x = 0, max_y = 0;
            get_cell_range(t.position, t.scale, c, min_x, min_y, max_x, max_y);

            for (int32 cy = min_y; cy <= max_y; ++cy) {
                for (int32 cx = min_x; cx <= max_x; ++cx) {
                    if (s_entry_count >= s_max_entries) goto sort_entries;
                    const uint32 cell_index = static_cast<uint32>(cx) + static_cast<uint32>(cy) * grid_width;
                    s_entries[s_entry_count++] = {cell_index, e};
                    s_cell_counts[cell_index]++;
                }
            }
        }

    sort_entries:
        std::sort(s_entries, s_entries + s_entry_count, [](const spatial_entry& a, const spatial_entry& b) {
            return a.cell_index < b.cell_index;
        });

        uint32 current_start = 0;
        for (uint32 i = 0; i < max_cells; ++i) {
            s_cell_starts[i] = current_start;
            current_start += s_cell_counts[i];
        }
    }

    void scene::get_cell_entities(const uint32 cell_x, const uint32 cell_y,
                                  const spatial_entry*& out_entries, uint32& out_count) {
        if (cell_x >= grid_width || cell_y >= grid_height) {
            out_entries = nullptr;
            out_count = 0;
            return;
        }
        const uint32 cell_index = cell_x + cell_y * grid_width;
        out_entries = &s_entries[s_cell_starts[cell_index]];
        out_count = s_cell_counts[cell_index];
    }

    void scene::update(registry& world) {
        build_spatial_grid(world);
    }

}
