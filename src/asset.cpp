#include <cstdlib>
#include <cstring>
#include "asset.hpp"
#include "memory.hpp"

namespace soul {

    void asset_manager::init(const uint32 max_assets, VoidArena* arena) {
        VOID_ASSERT(max_assets > 1);
        m_max_assets  = max_assets;
        m_assets = arena_make_array<texture_asset>(max_assets, arena);
        m_free_indices = arena_make_array<uint32>(max_assets, arena);
        VOID_ASSERT(m_assets != nullptr && m_free_indices != nullptr);

        m_assets[0] = {};
        for (uint32 i = 1; i < m_max_assets; ++i) {
            m_free_indices[m_max_assets - 1 - i] = i;
            m_assets[i].generation = 1;
            m_assets[i].ref_count = 0;
            m_assets[i].texture = nullptr;
            m_assets[i].name[0] = '\0';
        }
        m_free_count = m_max_assets - 1;
    }

    void asset_manager::exit() {
        if (m_assets == nullptr) return;
        for (uint32 i = 1; i < m_max_assets; ++i) {
            if (m_assets[i].ref_count > 0 && m_assets[i].texture != nullptr) {
                void_texture_destroy(m_assets[i].texture);
            }
            m_assets[i].ref_count = 0;
            m_assets[i].texture = nullptr;
            m_assets[i].name[0] = '\0';
            m_assets[i].generation++;
        }
        m_free_count = 0;
    }

    asset asset_manager::load_texture(const VoidWindow* window, const char* name) {
        if (window == nullptr || name == nullptr || name[0] == '\0') {
            return {};
        }

        for (uint32 i = 1; i < m_max_assets; ++i) {
            if (m_assets[i].ref_count > 0 && std::strncmp(m_assets[i].name, name, sizeof(m_assets[i].name)) == 0) {
                m_assets[i].ref_count++;
                return {.id = i, .generation = m_assets[i].generation};
            }
        }

        if (m_free_count == 0) {
            VOID_LOG_ERROR("[ASSET] Max texture capacity reached (%u).", m_max_assets - 1);
            return {};
        }

        VoidTexture* loaded = void_texture_load(window, name);
        if (loaded == nullptr) {
            VOID_LOG_WARN("[ASSET] Failed to load texture: %s", name);
            return {};
        }

        const uint32 id = m_free_indices[--m_free_count];
        std::strncpy(m_assets[id].name, name, sizeof(m_assets[id].name) - 1);
        m_assets[id].name[sizeof(m_assets[id].name) - 1] = '\0';
        m_assets[id].ref_count = 1;
        m_assets[id].texture   = loaded;
        return {.id = id, .generation = m_assets[id].generation};
    }

    void asset_manager::release_texture(const asset handle) {
        if (!is_valid(handle)) return;
        const uint32 id = handle.id;
        m_assets[id].ref_count--;
        if (m_assets[id].ref_count == 0) {
            if (m_assets[id].texture != nullptr) {
                void_texture_destroy(m_assets[id].texture);
                m_assets[id].texture = nullptr;
            }
            m_assets[id].name[0] = '\0';
            m_assets[id].generation++;
            m_free_indices[m_free_count++] = id;
        }
    }

    bool asset_manager::is_valid(const asset handle) const {
        if (m_assets == nullptr || handle.id == 0 || handle.id >= m_max_assets) return false;
        return m_assets[handle.id].generation == handle.generation && m_assets[handle.id].ref_count > 0;
    }

    const VoidTexture* asset_manager::get_texture(const asset handle) const {
        if (!is_valid(handle)) return nullptr;
        return m_assets[handle.id].texture;
    }

}