#ifndef SOUL_ASSET_HPP
#define SOUL_ASSET_HPP

#include "void.h"
#include "soul.hpp"

namespace soul {

    template <typename T>
    struct asset_slot {
        char name[64] = {};
        T* resource = nullptr;
        uint32 ref_count = 0;
        uint32 generation = 0;
    };

    template <typename T>
    struct asset_pool {
        uint32 max_assets = 0;
        asset_slot<T>* slots = nullptr;
        uint32* free_indices = nullptr;
        uint32 free_count = 0;

        void init(uint32 capacity, VoidArena* arena);
        void exit(void (*destroy_fn)(T*));

        asset find_existing(const char* name);
        asset insert(const char* name, T* resource);
        void release(asset handle, void (*destroy_fn)(T*));

        [[nodiscard]] bool is_valid(asset handle) const;
        [[nodiscard]] const T* get(asset handle) const;
        [[nodiscard]] T* get_mut(asset handle);
    };

    class asset_manager {
        asset_pool<VoidTexture> m_textures;
        asset_pool<VoidSound> m_sounds;
        asset_pool<VoidMusic> m_musics;

    public:
        void init(uint32 max_assets, VoidArena* arena = nullptr);
        void exit();

        asset load_texture(const VoidWindow* window, const char* name);
        void release_texture(asset handle);
        [[nodiscard]] bool is_valid(asset handle) const;
        [[nodiscard]] const VoidTexture* get_texture(asset handle) const;

        asset create_texture(const VoidWindow* window, int32 width, int32 height, const void* pixels);
        asset create_render_target(const VoidWindow* window, int32 width, int32 height);
        void update_texture(asset handle, const void* pixels) const;
        void update_texture_rect(asset handle, vec4i rect, const void* pixels) const;
        [[nodiscard]] vec2i get_texture_size(asset handle) const;
        [[nodiscard]] VoidTexture* get_texture_mut(asset handle);

        asset load_sound(const char* name);
        void release_sound(asset handle);
        [[nodiscard]] bool is_sound_valid(asset handle) const;
        [[nodiscard]] const VoidSound* get_sound(asset handle) const;

        asset load_music(const char* name);
        void release_music(asset handle);
        [[nodiscard]] bool is_music_valid(asset handle) const;
        [[nodiscard]] const VoidMusic* get_music(asset handle) const;
    };

}

#endif //SOUL_ASSET_HPP