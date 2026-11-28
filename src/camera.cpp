#include "components.hpp"
#include "camera.hpp"

namespace soul {

    void camera::update(registry& world) {
        vec3f target_pos = {.x = 0.0f, .y = 0.0f, .z = 0.0f};
        bool has_target = false;

        for (const entity e : world.get_view<controller::player, transform>()) {
            target_pos = world.get_component<transform>(e).position;
            has_target = true;
            break;
        }
        if (!has_target) return;

        for (const entity e : world.get_view<viewport, transform>()) {
            if (const auto&[ppu, is_tracking] = world.get_component<viewport>(e); is_tracking) {
                auto& view_trans = world.get_component<transform>(e);
                view_trans.position.x = target_pos.x;
                view_trans.position.y = target_pos.y;
            }
        }
    }

}