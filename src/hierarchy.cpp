#include <cmath>
#include "hierarchy.hpp"
#include "components.hpp"

namespace soul {

    namespace {
        constexpr float DEG_TO_RAD = 0.01745329251994329577f;
        constexpr uint32 MAX_HIERARCHY_DEPTH = 32;

        // Composes T_world = T_parent * T_local (2D clockwise rotation matching SDL2 + relative Z depth)
        transform compose_transform(const transform& parent, const local_transform& local, const hierarchy_flags flags) {
            const bool inh_pos = has_flag(flags, hierarchy_flags::inherit_pos);
            const bool inh_rot = has_flag(flags, hierarchy_flags::inherit_rot);
            const bool inh_scale = has_flag(flags, hierarchy_flags::inherit_scale);

            transform out{};

            out.scale = inh_scale
                ? vec3f{.x = parent.scale.x * local.scale.x,
                        .y = parent.scale.y * local.scale.y,
                        .z = parent.scale.z * local.scale.z}
                : local.scale;

            out.rotation = inh_rot ? parent.rotation + local.rotation : local.rotation;

            if (inh_pos) {
                const float ox = inh_scale ? local.position.x * parent.scale.x : local.position.x;
                const float oy = inh_scale ? local.position.y * parent.scale.y : local.position.y;

                float rx = ox;
                float ry = oy;
                if (inh_rot && parent.rotation.z != 0.0f) {
                    const float rad = parent.rotation.z * DEG_TO_RAD;
                    const float c = std::cos(rad);
                    const float s = std::sin(rad);
                    rx = ox * c - oy * s;
                    ry = ox * s + oy * c;
                }

                out.position = {
                    .x = parent.position.x + rx,
                    .y = parent.position.y + ry,
                    .z = parent.position.z + local.position.z
                };
            } else {
                out.position = local.position;
            }

            return out;
        }

        // Computes T_local = T_parent^-1 * T_world so the child keeps its exact world pose on attach
        local_transform compute_inverse_local(const transform& parent, const transform& world_tr, const hierarchy_flags flags) {
            const bool inh_pos = has_flag(flags, hierarchy_flags::inherit_pos);
            const bool inh_rot = has_flag(flags, hierarchy_flags::inherit_rot);
            const bool inh_scale = has_flag(flags, hierarchy_flags::inherit_scale);

            local_transform out{};

            if (inh_scale) {
                out.scale = {
                    .x = parent.scale.x != 0.0f ? world_tr.scale.x / parent.scale.x : world_tr.scale.x,
                    .y = parent.scale.y != 0.0f ? world_tr.scale.y / parent.scale.y : world_tr.scale.y,
                    .z = parent.scale.z != 0.0f ? world_tr.scale.z / parent.scale.z : world_tr.scale.z
                };
            } else {
                out.scale = world_tr.scale;
            }

            out.rotation = inh_rot ? world_tr.rotation - parent.rotation : world_tr.rotation;

            if (inh_pos) {
                const float dx = world_tr.position.x - parent.position.x;
                const float dy = world_tr.position.y - parent.position.y;
                const float dz = world_tr.position.z - parent.position.z;

                float rx = dx;
                float ry = dy;
                if (inh_rot && parent.rotation.z != 0.0f) {
                    const float rad = -parent.rotation.z * DEG_TO_RAD;
                    const float c = std::cos(rad);
                    const float s = std::sin(rad);
                    rx = dx * c - dy * s;
                    ry = dx * s + dy * c;
                }

                out.position = {
                    .x = inh_scale && parent.scale.x != 0.0f ? rx / parent.scale.x : rx,
                    .y = inh_scale && parent.scale.y != 0.0f ? ry / parent.scale.y : ry,
                    .z = dz
                };
            } else {
                out.position = world_tr.position;
            }

            return out;
        }

        bool is_ancestor(const registry& world, const entity candidate_ancestor, entity node) {
            uint32 guard = 0;
            while (node != NULL_ENTITY && guard < MAX_HIERARCHY_DEPTH) {
                if (node == candidate_ancestor) return true;
                if (!world.is_alive(node) || !world.has_component<relationship>(node)) return false;
                node = world.get_component<relationship>(node).parent;
                guard++;
            }
            return false;
        }

        void unlink_from_parent(registry& world, const entity child) {
            if (!world.is_alive(child) || !world.has_component<relationship>(child)) return;

            auto& rel = world.get_component<relationship>(child);
            const entity parent = rel.parent;
            if (parent == NULL_ENTITY) return;

            if (rel.prev_sibling != NULL_ENTITY && world.is_alive(rel.prev_sibling) &&
                world.has_component<relationship>(rel.prev_sibling)) {
                world.get_component<relationship>(rel.prev_sibling).next_sibling = rel.next_sibling;
            } else if (world.is_alive(parent) && world.has_component<relationship>(parent)) {
                if (auto& parent_rel = world.get_component<relationship>(parent); parent_rel.first_child == child) {
                    parent_rel.first_child = rel.next_sibling;
                }
            }

            if (rel.next_sibling != NULL_ENTITY && world.is_alive(rel.next_sibling) &&
                world.has_component<relationship>(rel.next_sibling)) {
                world.get_component<relationship>(rel.next_sibling).prev_sibling = rel.prev_sibling;
            }

            rel.parent = NULL_ENTITY;
            rel.prev_sibling = NULL_ENTITY;
            rel.next_sibling = NULL_ENTITY;
        }

        // Zero-allocation iterative top-down propagation over a subtree rooted at `root`
        void propagate_subtree(registry& world, const entity root) {
            if (!world.is_alive(root) || !world.has_component<relationship>(root) || !world.has_component<transform>(root)) {
                return;
            }

            entity current = world.get_component<relationship>(root).first_child;
            uint32 depth = 1;

            while (current != NULL_ENTITY) {
                if (!world.is_alive(current) || !world.has_component<relationship>(current)) {
                    break;
                }

                const auto& cur_rel = world.get_component<relationship>(current);
                if (cur_rel.parent != NULL_ENTITY &&
                    world.has_component<transform>(cur_rel.parent) &&
                    world.has_component<transform>(current) &&
                    world.has_component<local_transform>(current)) {
                    const auto& parent_tr = world.get_component<transform>(cur_rel.parent);
                    const auto& local_tr  = world.get_component<local_transform>(current);
                    world.get_component<transform>(current) = compose_transform(parent_tr, local_tr, cur_rel.flags);
                }

                // 1. Descend to first child
                if (cur_rel.first_child != NULL_ENTITY && depth < MAX_HIERARCHY_DEPTH) {
                    current = cur_rel.first_child;
                    depth++;
                    continue;
                }

                // 2. Move to next sibling, or climb back up until a sibling is found (or root is reached)
                while (current != NULL_ENTITY) {
                    const auto& rel = world.get_component<relationship>(current);
                    if (rel.next_sibling != NULL_ENTITY) {
                        current = rel.next_sibling;
                        break;
                    }
                    if (rel.parent == root || rel.parent == NULL_ENTITY || depth <= 1) {
                        current = NULL_ENTITY;
                        break;
                    }
                    current = rel.parent;
                    depth--;
                }
            }
        }
    }

    bool hierarchy::attach(registry& world, const entity child, const entity parent,
                           const hierarchy_flags flags, const bool keep_world_transform) {
        if (child == NULL_ENTITY || parent == NULL_ENTITY || child == parent) return false;
        if (!world.is_alive(child) || !world.is_alive(parent)) return false;

        if (is_ancestor(world, child, parent)) {
            SOUL_LOG_WARN("[HIERARCHY] Cycle detected while attaching entity %" PRIu32 " to %" PRIu32 ".", child, parent);
            return false;
        }

        if (!world.has_component<transform>(parent)) {
            world.add_component(parent, transform{});
        }
        if (!world.has_component<transform>(child)) {
            world.add_component(child, transform{});
        }

        // Preserve existing local_transform if already attached unless keep_world_transform is requested
        const bool had_local = world.has_component<local_transform>(child);
        if (world.has_component<relationship>(child) && world.get_component<relationship>(child).parent != NULL_ENTITY) {
            unlink_from_parent(world, child);
        }

        if (!world.has_component<relationship>(parent)) {
            world.add_component(parent, relationship{});
        }
        if (!world.has_component<relationship>(child)) {
            world.add_component(child, relationship{});
        }

        if (keep_world_transform) {
            const auto& parent_tr = world.get_component<transform>(parent);
            const auto& child_tr  = world.get_component<transform>(child);
            const local_transform local = compute_inverse_local(parent_tr, child_tr, flags);
            if (had_local) {
                world.get_component<local_transform>(child) = local;
            } else {
                world.add_component(child, local);
            }
        } else if (!had_local) {
            const auto&[position, rotation, scale] = world.get_component<transform>(child);
            world.add_component(child, local_transform{
                .position = position,
                .rotation = rotation,
                .scale = scale
            });
        }

        auto& parent_rel = world.get_component<relationship>(parent);
        auto& child_rel  = world.get_component<relationship>(child);

        child_rel.parent = parent;
        child_rel.flags = flags;
        child_rel.prev_sibling = NULL_ENTITY;
        child_rel.next_sibling = parent_rel.first_child;

        if (parent_rel.first_child != NULL_ENTITY && world.is_alive(parent_rel.first_child) &&
            world.has_component<relationship>(parent_rel.first_child)) {
            world.get_component<relationship>(parent_rel.first_child).prev_sibling = child;
        }
        parent_rel.first_child = child;

        // Immediately sync world transform for child and its subtree
        world.get_component<transform>(child) = compose_transform(
            world.get_component<transform>(parent),
            world.get_component<local_transform>(child),
            flags
        );
        propagate_subtree(world, child);
        return true;
    }

    void hierarchy::detach(registry& world, const entity child) {
        unlink_from_parent(world, child);
        if (world.is_alive(child) && world.has_component<local_transform>(child)) {
            world.remove_component<local_transform>(child);
        }
    }

    entity hierarchy::get_parent(const registry& world, const entity child) {
        if (!world.is_alive(child) || !world.has_component<relationship>(child)) {
            return NULL_ENTITY;
        }
        return world.get_component<relationship>(child).parent;
    }

    void hierarchy::process_destroyed(registry& world) {
        // Pass 1: Cascade destroy to children flagged with cascade_destroy
        bool propagated = true;
        while (propagated) {
            propagated = false;
            for (const entity e : world.get_view<relationship>()) {
                if (world.is_pending_destroy(e)) continue;
                if (const auto& rel = world.get_component<relationship>(e); rel.parent != NULL_ENTITY &&
                                                                            world.is_pending_destroy(rel.parent) &&
                                                                            has_flag(rel.flags, hierarchy_flags::cascade_destroy)) {
                    world.queue_destroy(e);
                    propagated = true;
                }
            }
        }

        // Pass 2: Unlink surviving children and dying children from surviving parents
        for (const entity e : world.get_view<relationship>()) {
            if (!world.is_pending_destroy(e)) continue;

            entity child = world.get_component<relationship>(e).first_child;
            while (child != NULL_ENTITY) {
                const entity next = (world.is_alive(child) && world.has_component<relationship>(child))
                    ? world.get_component<relationship>(child).next_sibling
                    : NULL_ENTITY;
                if (world.is_alive(child) && !world.is_pending_destroy(child)) {
                    detach(world, child);
                }
                child = next;
            }

            if (const entity parent = world.get_component<relationship>(e).parent;
                parent != NULL_ENTITY && world.is_alive(parent) && !world.is_pending_destroy(parent)) {
                unlink_from_parent(world, e);
            }
        }
    }

    void hierarchy::update(registry& world) {
        for (const entity e : world.get_view<relationship, transform>()) {
            if (const auto& rel = world.get_component<relationship>(e); rel.parent == NULL_ENTITY && rel.first_child != NULL_ENTITY) {
                propagate_subtree(world, e);
            }
        }
    }

}