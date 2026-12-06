#include "collision.hpp"
#include "components.hpp"
#include "memory.hpp"
#include "scene.hpp"
#include "job.hpp"
#include "utils.hpp"

namespace soul {

    namespace {
        struct collision_job_data {
            registry* world;
            event_bus* events;
            const entity* active_entities;
            const vec3f* snapshot_positions;
            uint32 start_idx;
            uint32 end_idx;
        };
    }

    static entity* s_active_entities = nullptr;
    static uint32 s_max_entities = 0;

    void collision::init(const uint32 max_entities, VoidArena* arena) {
        s_max_entities = max_entities;
        s_active_entities = arena_make_array<entity>(max_entities, arena);
        SOUL_ASSERT(s_active_entities != nullptr);
    }

    static void collision_worker_task(const void* user_data) {
        const auto* data = static_cast<const collision_job_data*>(user_data);
        registry& world = *data->world;
        event_bus& events = *data->events;

        for (uint32 idx = data->start_idx; idx < data->end_idx; ++idx) {
            const entity p_entity = data->active_entities[idx];
            const bool p_is_trigger = world.has_component<trigger>(p_entity);
            const bool p_has_body = !p_is_trigger && world.has_component<body>(p_entity);

            float p_imass = 0.0f;
            float p_bounciness = 0.0f;
            if (p_has_body) {
                const auto& p_body = world.get_component<body>(p_entity);
                p_imass = p_body.imass;
                p_bounciness = p_body.bounciness;
            }

            auto& p_trans = world.get_component<transform>(p_entity);
            const auto& p_col = world.get_component<collider>(p_entity);
            auto&[direction, speed] = world.get_component<velocity>(p_entity);

            vec3f pos = data->snapshot_positions[p_entity];

            int32 min_x = 0, min_y = 0, max_x = 0, max_y = 0;
            scene::get_cell_range(pos, p_trans.scale, p_col, min_x, min_y, max_x, max_y);

            entity visited[64];
            uint32 visited_count = 0;

            for (int32 ny = min_y; ny <= max_y; ++ny) {
                for (int32 nx = min_x; nx <= max_x; ++nx) {
                    const spatial_entry* entries = nullptr;
                    uint32 count = 0;
                    scene::get_cell_entities(static_cast<uint32>(nx), static_cast<uint32>(ny), entries, count);

                    for (uint32 i = 0; i < count; ++i) {
                        const entity obstacle = entries[i].e;
                        if (obstacle == p_entity) continue;

                        bool already_checked = false;
                        for (uint32 v = 0; v < visited_count; ++v) {
                            if (visited[v] == obstacle) {
                                already_checked = true;
                                break;
                            }
                        }
                        if (already_checked) continue;
                        if (visited_count < 64) {
                            visited[visited_count++] = obstacle;
                        }

                        const bool o_is_trigger = world.has_component<trigger>(obstacle);
                        const bool o_has_body = !o_is_trigger && world.has_component<body>(obstacle);
                        if (!o_is_trigger && !o_has_body) continue;

                        const auto& o_trans = world.get_component<transform>(obstacle);
                        const auto& o_col = world.get_component<collider>(obstacle);

                        float overlap_x = 0.0f, overlap_y = 0.0f, dx = 0.0f, dy = 0.0f;
                        if (utils::check_aabb(pos, p_trans.scale, p_col,
                                              data->snapshot_positions[obstacle], o_trans.scale, o_col,
                                              overlap_x, overlap_y, dx, dy)) {
                            const bool is_trigger = p_is_trigger || o_is_trigger;

                            vec2f normal = {.x = 0.0f, .y = 0.0f};
                            float penetration = 0.0f;

                            if (overlap_x < overlap_y) {
                                normal.x = dx >= 0.0f ? 1.0f : -1.0f;
                                penetration = overlap_x;
                            } else {
                                normal.y = dy >= 0.0f ? 1.0f : -1.0f;
                                penetration = overlap_y;
                            }

                            const bool obstacle_is_dynamic = world.has_component<velocity>(obstacle);
                            if (!obstacle_is_dynamic || p_entity < obstacle) {
                                events.publish(event::collision{
                                    .a = p_entity,
                                    .b = obstacle,
                                    .normal = normal,
                                    .penetration = penetration,
                                    .is_trigger = is_trigger
                                });
                            }

                            if (!is_trigger) {
                                const auto& o_body = world.get_component<body>(obstacle);
                                const float sum_imass = p_imass + o_body.imass;
                                if (const float push_ratio = sum_imass == 0.0f ? 0.5f : p_imass / sum_imass; push_ratio > 0.0f) {
                                    if (overlap_x < overlap_y) {
                                        const float move_x = normal.x * overlap_x;
                                        pos.x += move_x * push_ratio;
                                        if (direction.x * move_x < 0.0f) {
                                            direction.x = p_bounciness == 0.0f ? 0.0f : -direction.x * p_bounciness;
                                        }
                                    } else {
                                        const float move_y = normal.y * overlap_y;
                                        pos.y += move_y * push_ratio;
                                        if (direction.y * move_y < 0.0f) {
                                            direction.y = p_bounciness == 0.0f ? 0.0f : -direction.y * p_bounciness;
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            if (p_has_body) {
                p_trans.position = pos;
            }
        }
    }

    void collision::resolve_world_bounds(registry& world) {
        const auto [world_width, world_height] = world.get_context<cfg::physics>();
        const float half_world_w = world_width * 0.5f;
        const float half_world_h = world_height * 0.5f;
        const float world_min_x  = -half_world_w;
        const float world_max_x  = half_world_w;
        const float world_min_y  = -half_world_h;
        const float world_max_y  = half_world_h;

        for (const entity e : world.get_view<transform, collider, velocity, body>()) {
            if (world.has_component<trigger>(e)) continue;

            auto& trans = world.get_component<transform>(e);
            auto&[direction, speed] = world.get_component<velocity>(e);
            const auto&[dimension] = world.get_component<collider>(e);
            const auto& b = world.get_component<body>(e);

            const float half_ent_w = dimension.x * trans.scale.x * 0.5f;
            const float half_ent_h = dimension.y * trans.scale.y * 0.5f;

            if (trans.position.x - half_ent_w < world_min_x) {
                trans.position.x = world_min_x + half_ent_w;
                if (direction.x < 0.0f) direction.x = -direction.x * b.bounciness;
            } else if (trans.position.x + half_ent_w > world_max_x) {
                trans.position.x = world_max_x - half_ent_w;
                if (direction.x > 0.0f) direction.x = -direction.x * b.bounciness;
            }

            if (trans.position.y - half_ent_h < world_min_y) {
                trans.position.y = world_min_y + half_ent_h;
                if (direction.y < 0.0f) direction.y = -direction.y * b.bounciness;
            } else if (trans.position.y + half_ent_h > world_max_y) {
                trans.position.y = world_max_y - half_ent_h;
                if (direction.y > 0.0f) direction.y = -direction.y * b.bounciness;
            }
        }
    }

    void collision::resolve_solids(registry& world, event_bus& events, VoidArena* frame_arena) {
        uint32 active_count = 0;
        for (const entity e : world.get_view<transform, collider, velocity>()) {
            if (!world.has_component<body>(e) && !world.has_component<trigger>(e)) continue;
            if (active_count < s_max_entities) {
                s_active_entities[active_count++] = e;
            }
        }
        if (active_count == 0) return;

        SOUL_ASSERT(frame_arena != nullptr);
        const arena_scope scratch(frame_arena);

        auto* snapshot_positions = arena_make_array<vec3f>(s_max_entities, frame_arena);
        SOUL_ASSERT(snapshot_positions != nullptr);
        for (const entity e : world.get_view<transform, collider>()) {
            SOUL_ASSERT(e < s_max_entities);
            snapshot_positions[e] = world.get_component<transform>(e).position;
        }

        if (constexpr uint32 MULTITHREAD_THRESHOLD = 32; active_count < MULTITHREAD_THRESHOLD) {
            const collision_job_data single_job = {
                .world = &world,
                .events = &events,
                .active_entities = s_active_entities,
                .snapshot_positions = snapshot_positions,
                .start_idx = 0,
                .end_idx = active_count
            };
            collision_worker_task(&single_job);
            return;
        }

        const uint32 max_threads = job::get_worker_count() + 1;
        const uint32 num_jobs = std::min(active_count, max_threads);
        const uint32 chunk_size = (active_count + num_jobs - 1) / num_jobs;

        auto* jobs = arena_make_array<collision_job_data>(num_jobs, frame_arena);
        SOUL_ASSERT(jobs != nullptr);

        uint32 jobs_dispatched = 0;
        for (uint32 i = 0; i < active_count; i += chunk_size) {
            const uint32 end = std::min(i + chunk_size, active_count);
            jobs[jobs_dispatched] = {
                .world = &world,
                .events = &events,
                .active_entities = s_active_entities,
                .snapshot_positions = snapshot_positions,
                .start_idx = i,
                .end_idx = end
            };
            job::dispatch(reinterpret_cast<job_function>(collision_worker_task), &jobs[jobs_dispatched]);
            jobs_dispatched++;
        }
        job::wait();
    }

    void collision::update(registry& world, event_bus& events, VoidArena* frame_arena) {
        resolve_solids(world, events, frame_arena);
        resolve_world_bounds(world);
    }

}