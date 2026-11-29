#ifndef SOUL_ANIMATION_HPP
#define SOUL_ANIMATION_HPP

#include "soul.hpp"

namespace soul {

    struct animation {
        static void update(registry& world, float dt);
    };

}

#endif //SOUL_ANIMATION_HPP