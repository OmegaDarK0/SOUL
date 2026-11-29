#include <cstring>
#include "asset.hpp"
#include "memory.hpp"

namespace soul {

    template <typename T>
    void asset_pool<T>::init(const uint32 capacity, VoidArena* arena) {
        SOUL_ASSERT(capacity > 1);
        max_assets = capacity;
        slots = arena_make_array<asset_slot<T>>(capacity, arena);
        free_indices = arena_make_array<uint32>(capacity, arena);
        SOUL_ASSERT(slots != nullptr && free_indices != nullptr);

        slots[0] = {};
        for (uint32 i = 1; i < max_assets; ++i) {
            free_indices[max_assets - 1 - i] = i;
            slots[i].generation = 1;
            slots[i].ref_count = 0;
            slots[i].resource = nullptr;
            slots[i].name[0] = '\0';
        }
        free_count = max_assets - 1;
    }

    template <typename T>
    void asset_pool<T>::exit(void (*destroy_fn)(T*)) {
        if (slots == nullptr) return;
        for (uint32 i = 1; i < max_assets; ++i) {
            if (slots[i].ref_count > 0 && slots[i].resource != nullptr) {
                destroy_fn(slots[i].resource);
            }
            slots[i].ref_count = 0;
            slots[i].resource = nullptr;
            slots[i].name[0] = '\0';
            ++slots[i].generation;
        }
        free_count = 0;
    }

    template <typename T>
    asset asset_pool<T>::find_existing(const char* name) {
        if (name == nullptr || name[0] == '\0') return {};
        for (uint32 i = 1; i < max_assets; ++i) {
            if (slots[i].ref_count > 0 && slots[i].name[0] != '\0' &&
                std::strncmp(slots[i].name, name, sizeof(slots[i].name)) == 0) {
                ++slots[i].ref_count;
                return {.id = i, .generation = slots[i].generation};
                }
        }
        return {};
    }

    template <typename T>
    asset asset_pool<T>::insert(const char* name, T* resource) {
        const uint32 id = free_indices[--free_count];
        if (name != nullptr && name[0] != '\0') {
            std::strncpy(slots[id].name, name, sizeof(slots[id].name) - 1);
            slots[id].name[sizeof(slots[id].name) - 1] = '\0';
        } else {
            slots[id].name[0] = '\0';
        }
        slots[id].ref_count = 1;
        slots[id].resource = resource;
        return {.id = id, .generation = slots[id].generation};
    }

    template <typename T>
    void asset_pool<T>::release(const asset handle, void (*destroy_fn)(T*)) {
        if (!is_valid(handle)) return;
        const uint32 id = handle.id;
        --slots[id].ref_count;
        if (slots[id].ref_count == 0) {
            if (slots[id].resource != nullptr) {
                destroy_fn(slots[id].resource);
                slots[id].resource = nullptr;
            }
            slots[id].name[0] = '\0';
            ++slots[id].generation;
            free_indices[free_count++] = id;
        }
    }

    template <typename T>
    bool asset_pool<T>::is_valid(const asset handle) const {
        if (slots == nullptr || handle.id == 0 || handle.id >= max_assets) return false;
        return slots[handle.id].generation == handle.generation && slots[handle.id].ref_count > 0;
    }

    template <typename T>
    const T* asset_pool<T>::get(const asset handle) const {
        if (!is_valid(handle)) return nullptr;
        return slots[handle.id].resource;
    }

    template <typename T>
    T* asset_pool<T>::get_mut(const asset handle) {
        if (!is_valid(handle)) return nullptr;
        return slots[handle.id].resource;
    }

    // ========================================================================
    // ASSET MANAGER
    // ========================================================================

    void asset_manager::init(const uint32 max_assets, VoidArena* arena) {
        m_textures.init(max_assets, arena);
        m_sounds.init(max_assets, arena);
        m_musics.init(max_assets > 16 ? max_assets / 4 : max_assets, arena);
    }

    void asset_manager::exit() {
        m_textures.exit(void_texture_destroy);
        m_sounds.exit(void_audio_destroy_sound);
        m_musics.exit(void_audio_destroy_music);
    }

    asset asset_manager::load_texture(const VoidWindow* window, const char* name) {
        if (window == nullptr || name == nullptr || name[0] == '\0') return {};
        if (const asset existing = m_textures.find_existing(name); existing.is_valid()) return existing;
        if (m_textures.free_count == 0) {
            SOUL_LOG_ERROR("[ASSET] Max texture capacity reached (%u).", m_textures.max_assets - 1);
            return {};
        }
        VoidTexture* loaded = void_texture_load(window, name);
        if (loaded == nullptr) {
            SOUL_LOG_WARN("[ASSET] Failed to load texture: %s", name);
            return {};
        }
        return m_textures.insert(name, loaded);
    }

    void asset_manager::release_texture(const asset handle) {
        m_textures.release(handle, void_texture_destroy);
    }

    bool asset_manager::is_valid(const asset handle) const {
        return m_textures.is_valid(handle);
    }

    const VoidTexture* asset_manager::get_texture(const asset handle) const {
        return m_textures.get(handle);
    }

    asset asset_manager::load_sound(const char* name) {
        if (name == nullptr || name[0] == '\0') return {};
        if (const asset existing = m_sounds.find_existing(name); existing.is_valid()) return existing;
        if (m_sounds.free_count == 0) {
            SOUL_LOG_ERROR("[ASSET] Max sound capacity reached (%u).", m_sounds.max_assets - 1);
            return {};
        }
        VoidSound* loaded = void_audio_load_sound(name);
        if (loaded == nullptr) {
            SOUL_LOG_WARN("[ASSET] Failed to load sound: %s", name);
            return {};
        }
        return m_sounds.insert(name, loaded);
    }

    void asset_manager::release_sound(const asset handle) {
        m_sounds.release(handle, void_audio_destroy_sound);
    }

    bool asset_manager::is_sound_valid(const asset handle) const {
        return m_sounds.is_valid(handle);
    }

    const VoidSound* asset_manager::get_sound(const asset handle) const {
        return m_sounds.get(handle);
    }

    asset asset_manager::load_music(const char* name) {
        if (name == nullptr || name[0] == '\0') return {};
        if (const asset existing = m_musics.find_existing(name); existing.is_valid()) return existing;
        if (m_musics.free_count == 0) {
            SOUL_LOG_ERROR("[ASSET] Max music capacity reached (%u).", m_musics.max_assets - 1);
            return {};
        }
        VoidMusic* loaded = void_audio_load_music(name);
        if (loaded == nullptr) {
            SOUL_LOG_WARN("[ASSET] Failed to load music: %s", name);
            return {};
        }
        return m_musics.insert(name, loaded);
    }

    void asset_manager::release_music(const asset handle) {
        m_musics.release(handle, void_audio_destroy_music);
    }

    bool asset_manager::is_music_valid(const asset handle) const {
        return m_musics.is_valid(handle);
    }

    const VoidMusic* asset_manager::get_music(const asset handle) const {
        return m_musics.get(handle);
    }

    asset asset_manager::create_texture(const VoidWindow* window, const int32 width, const int32 height, const void* pixels) {
        if (window == nullptr || width <= 0 || height <= 0 || pixels == nullptr) return {};
        if (m_textures.free_count == 0) {
            SOUL_LOG_ERROR("[ASSET] Max texture capacity reached (%u).", m_textures.max_assets - 1);
            return {};
        }
        VoidTexture* created = void_texture_create_from_pixels(window, width, height, pixels);
        if (created == nullptr) {
            SOUL_LOG_WARN("[ASSET] Failed to create streaming texture (%dx%d).", width, height);
            return {};
        }
        return m_textures.insert(nullptr, created);
    }

    asset asset_manager::create_render_target(const VoidWindow* window, const int32 width, const int32 height) {
        if (window == nullptr || width <= 0 || height <= 0) return {};
        if (m_textures.free_count == 0) {
            SOUL_LOG_ERROR("[ASSET] Max texture capacity reached (%u).", m_textures.max_assets - 1);
            return {};
        }
        VoidTexture* created = void_texture_create_target(window, width, height);
        if (created == nullptr) {
            SOUL_LOG_WARN("[ASSET] Failed to create render target (%dx%d).", width, height);
            return {};
        }
        return m_textures.insert(nullptr, created);
    }

    void asset_manager::update_texture(const asset handle, const void* pixels) const {
        if (pixels == nullptr) return;
        if (const VoidTexture* tex = m_textures.get(handle); tex != nullptr) {
            void_texture_update(tex, pixels);
        }
    }

    void asset_manager::update_texture_rect(const asset handle, const vec4i rect, const void* pixels) const {
        if (pixels == nullptr || rect.z <= 0 || rect.w <= 0) return;
        if (const VoidTexture* tex = m_textures.get(handle); tex != nullptr) {
            void_texture_update_rect(tex, rect.x, rect.y, rect.z, rect.w, pixels);
        }
    }

    vec2i asset_manager::get_texture_size(const asset handle) const {
        const VoidTexture* tex = m_textures.get(handle);
        if (tex == nullptr) return {};
        return {.x = void_texture_get_width(tex), .y = void_texture_get_height(tex)};
    }

    VoidTexture* asset_manager::get_texture_mut(const asset handle) {
        return m_textures.get_mut(handle);
    }

}