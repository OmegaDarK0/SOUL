#include "physics.hpp"
#include "components.hpp"

namespace soul {

    void physics::update(registry& world, const float dt) {
        for (const entity e : world.get_view<transform, velocity>()) {
            const auto&[direction, speed] = world.get_component<velocity>(e);
            const vec3f delta = direction * (speed * dt);
            if (world.has_component<local_transform>(e)) {
                world.get_component<local_transform>(e).position += delta;
            } else {
                world.get_component<transform>(e).position += delta;
            }
        }
    }

}