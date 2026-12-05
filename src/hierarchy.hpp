#ifndef SOUL_HIERARCHY_HPP
#define SOUL_HIERARCHY_HPP

#include "soul.hpp"

namespace soul {

    struct hierarchy {
        static bool attach(registry& world, entity child, entity parent,
                           hierarchy_flags flags = hierarchy_flags::all,
                           bool keep_world_transform = false);
        static void detach(registry& world, entity child);
        [[nodiscard]] static entity get_parent(const registry& world, entity child);

        static void process_destroyed(registry& world);
        static void update(registry& world);
    };

}

#endif //SOUL_HIERARCHY_HPP