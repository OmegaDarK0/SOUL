#ifndef SOUL_ASSET_HPP
#define SOUL_ASSET_HPP

#include "void.h"
#include "souldef.hpp"

namespace soul {

    struct texture_asset {
        char name[64] = {};
        VoidTexture* texture = nullptr;
        uint32 ref_count = 0;
        uint32 generation = 0;
    };

    class asset_manager {
        uint32 m_max_assets = 0;
        texture_asset* m_assets = nullptr;
        uint32* m_free_indices = nullptr;
        uint32 m_free_count = 0;

    public:
        void init(uint32 max_assets, VoidArena* arena = nullptr);
        void exit();

        asset load_texture(const VoidWindow* window, const char* name);
        void release_texture(asset handle);

        [[nodiscard]] bool is_valid(asset handle) const;
        [[nodiscard]] const VoidTexture* get_texture(asset handle) const;
    };

}

#endif //SOUL_ASSET_HPP