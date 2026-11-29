#include "animation.hpp"
#include "components.hpp"

namespace soul {

    void animation::update(registry& world, const float dt) {
        for (const entity e : world.get_view<animator, sprite_region>()) {
            auto& anim = world.get_component<animator>(e);
            if (anim.columns == 0 || anim.frame_count == 0 || anim.frame_width == 0 || anim.frame_height == 0) {
                continue;
            }

            const bool is_playing = has_flag(anim.flags, animator_flags::playing);
            const bool is_finished = has_flag(anim.flags, animator_flags::finished);
            const bool is_looping = has_flag(anim.flags, animator_flags::loop);

            if (is_playing && !is_finished && anim.frame_duration > 0.0f) {
                anim.elapsed += dt;
                while (anim.elapsed >= anim.frame_duration) {
                    anim.elapsed -= anim.frame_duration;
                    if (anim.current_frame + 1 < anim.frame_count) {
                        anim.current_frame++;
                    } else if (is_looping) {
                        anim.current_frame = 0;
                    } else {
                        anim.current_frame = anim.frame_count - 1;
                        anim.flags = (anim.flags & ~animator_flags::playing) | animator_flags::finished;
                        anim.elapsed = 0.0f;
                        break;
                    }
                }
            }

            if (anim.current_frame >= anim.frame_count) {
                anim.current_frame = anim.frame_count - 1;
            }

            const uint32 frame_idx = static_cast<uint32>(anim.start_frame) + static_cast<uint32>(anim.current_frame);
            world.get_component<sprite_region>(e).rect = {
                .x = static_cast<int32>((frame_idx % anim.columns) * anim.frame_width),
                .y = static_cast<int32>((frame_idx / anim.columns) * anim.frame_height),
                .z = static_cast<int32>(anim.frame_width),
                .w = static_cast<int32>(anim.frame_height)
            };
        }
    }

}