#ifndef SOUL_COLLISION_HPP
#define SOUL_COLLISION_HPP

#include "void.h"
#include "soul.hpp"

namespace soul {

    struct collision {
        static void init(uint32 max_entities, VoidArena* arena = nullptr);
        static void resolve_world_bounds(registry& world);
        static void resolve_solids(registry& world, event_bus& events, VoidArena* frame_arena);
        static void update(registry& world, event_bus& events, VoidArena* frame_arena);
    };

}

#endif //SOUL_COLLISION_HPP