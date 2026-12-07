#include <cstdio>
#include <cstring>
#include "shard.hpp"
#include "console.hpp"

namespace soul {

    namespace {
        struct shard_slot {
            uint32 id = 0;
            uint32 reload_gen = 0;
            uint64 last_mtime = 0;
            uint64 pending_mtime = 0;
            void* lib_handle = nullptr;
            const shard_api* api = nullptr;
            char source_path[256] = {};
            char stem[128] = {};
            char live_path[256] = {};
            bool active = false;
            bool paused = false;
        };

        shard_slot s_slots[MAX_SHARDS] = {};
        uint32 s_next_id = 1;
        float s_poll_accum = 0.0f;

        void copy_str(char* dst, const size_t cap, const char* src) {
            if (cap == 0) return;
            size_t len = src != nullptr ? std::strlen(src) : 0;
            if (len >= cap) len = cap - 1;
            if (len > 0) std::memcpy(dst, src, len);
            dst[len] = '\0';
        }

        void extract_shard_stem(const char* path, char* out, const size_t cap) {
            if (cap == 0) return;
            const char* base = path != nullptr ? path : "";
            for (const char* p = base; *p != '\0'; ++p) {
                if (*p == '/' || *p == '\\') base = p + 1;
            }

            size_t len = std::strlen(base);
            if (len > 3 && std::strcmp(base + len - 3, ".so") == 0) {
                len -= 3;
            } else if (len > 4 && (std::strcmp(base + len - 4, ".dll") == 0 ||
                                   std::strcmp(base + len - 4, ".DLL") == 0)) {
                len -= 4;
            }

            if (len > 3 && std::strncmp(base, "lib", 3) == 0) {
                base += 3;
                len -= 3;
            }

            if (len == 0) {
                copy_str(out, cap, "shard");
                return;
            }
            if (len >= cap) len = cap - 1;
            std::memcpy(out, base, len);
            out[len] = '\0';
        }

        void remove_live_copy(shard_slot& slot) {
            if (slot.live_path[0] != '\0' && std::strcmp(slot.live_path, slot.source_path) != 0) {
                std::remove(slot.live_path);
                slot.live_path[0] = '\0';
            }
        }

        void remove_all_staged_copies(const shard_slot& slot) {
#if SOUL_DEVTOOLS
            if (slot.stem[0] == '\0') return;
            char path[256];
            std::snprintf(path, sizeof(path), "./%s.prime.shard", slot.stem);
            std::remove(path);
            std::snprintf(path, sizeof(path), "./%s.echo.shard", slot.stem);
            std::remove(path);
#else
            (void)slot;
#endif
        }

        bool open_library(shard_slot& slot) {
#if SOUL_DEVTOOLS
            if (slot.api == nullptr || has_flag(slot.api->flags, shard_flags::hot_reload)) {
                slot.reload_gen++;
                const char* phase = (slot.reload_gen % 2 == 1) ? "prime" : "echo";
                std::snprintf(slot.live_path, sizeof(slot.live_path),
                              "./%s.%s.shard", slot.stem, phase);
                if (!void_file_copy(slot.source_path, slot.live_path)) {
                    SOUL_LOG_ERROR("[SHARD] Failed to stage live copy of '%s' -> '%s'.",
                                   slot.source_path, slot.live_path);
                    slot.live_path[0] = '\0';
                    return false;
                }
            } else {
                copy_str(slot.live_path, sizeof(slot.live_path), slot.source_path);
            }
#else
            copy_str(slot.live_path, sizeof(slot.live_path), slot.source_path);
#endif
            void* handle = void_library_load(slot.live_path);
            if (handle == nullptr) {
                SOUL_LOG_ERROR("[SHARD] Failed to load library '%s'.", slot.live_path);
                remove_live_copy(slot);
                return false;
            }

            const auto manifest = reinterpret_cast<shard_manifest_fn>(
                void_library_get_symbol(handle, "soul_shard_manifest")
            );
            if (manifest == nullptr) {
                SOUL_LOG_ERROR("[SHARD] Missing 'soul_shard_manifest' symbol in '%s'.", slot.source_path);
                void_library_free(handle);
                remove_live_copy(slot);
                return false;
            }

            const shard_api* api = manifest();
            if (api == nullptr || api->api_version != SHARD_API_VERSION) {
                SOUL_LOG_ERROR("[SHARD] Incompatible API version in '%s' (expected %" PRIu32 ").",
                               slot.source_path, SHARD_API_VERSION);
                void_library_free(handle);
                remove_live_copy(slot);
                return false;
            }

            slot.lib_handle = handle;
            slot.api = api;
            slot.last_mtime = void_file_get_mtime(slot.source_path);
            slot.pending_mtime = 0;
            return true;
        }

        shard_slot* find_slot(const shard handle) {
            if (!handle.is_valid()) return nullptr;
            for (auto& slot : s_slots) {
                if (slot.active && slot.id == handle.id) return &slot;
            }
            return nullptr;
        }
    }

    void shards::init() {
        for (auto& slot : s_slots) slot = {};
        s_next_id = 1;
        s_poll_accum = 0.0f;
    }

    void shards::exit(registry& world, event_bus& events) {
        for (int32 i = static_cast<int32>(MAX_SHARDS) - 1; i >= 0; --i) {
            if (s_slots[i].active) {
                unbind({ .id = s_slots[i].id }, world, events);
            }
        }
    }

    shard shards::bind(const char* filepath, registry& world, event_bus& events) {
        if (filepath == nullptr || filepath[0] == '\0') return {};
        if (!void_file_exists(filepath)) {
            SOUL_LOG_ERROR("[SHARD] Library not found: %s", filepath);
            return {};
        }

        shard_slot* free_slot = nullptr;
        for (auto& slot : s_slots) {
            if (!slot.active) {
                free_slot = &slot;
                break;
            }
        }
        if (free_slot == nullptr) {
            SOUL_LOG_ERROR("[SHARD] Max shard slots reached (%" PRIu32 ").", MAX_SHARDS);
            return {};
        }

        *free_slot = {};
        free_slot->id = s_next_id++;
        copy_str(free_slot->source_path, sizeof(free_slot->source_path), filepath);
        extract_shard_stem(filepath, free_slot->stem, sizeof(free_slot->stem));

        if (!open_library(*free_slot)) {
            *free_slot = {};
            return {};
        }

        free_slot->active = true;
        events.set_subscriber_owner(free_slot->id);
        console::set_command_owner(free_slot->id);

        if (free_slot->api->on_init != nullptr) {
            free_slot->api->on_init(world);
        }
        if (free_slot->api->on_reload != nullptr) {
            free_slot->api->on_reload(world);
        }

        events.set_subscriber_owner(0);
        console::set_command_owner(0);

        SOUL_LOG_OK("[SHARD] binded '%s' (id=%" PRIu32 ", file='%s').",
                    free_slot->api->name ? free_slot->api->name : "unnamed",
                    free_slot->id, free_slot->source_path);
        return { .id = free_slot->id };
    }

    void shards::unbind(const shard handle, registry& world, event_bus& events) {
        shard_slot* slot = find_slot(handle);
        if (slot == nullptr) return;

        if (slot->api != nullptr) {
            if (slot->api->on_unload != nullptr)   slot->api->on_unload(world);
            if (slot->api->on_shutdown != nullptr) slot->api->on_shutdown(world);
        }

        events.unsubscribe_owner(slot->id);
        console::unregister_owner(slot->id);

        if (slot->lib_handle != nullptr) {
            void_library_free(slot->lib_handle);
        }
        remove_live_copy(*slot);
        remove_all_staged_copies(*slot);

        SOUL_LOG_INFO("[SHARD] Unbinded shard id=%" PRIu32 " ('%s').", slot->id, slot->source_path);
        *slot = {};
    }

    void shards::set_dormant(const shard handle, const bool paused) {
        if (shard_slot* slot = find_slot(handle)) slot->paused = paused;
    }

    bool shards::is_dormant(const shard handle) {
        const shard_slot* slot = find_slot(handle);
        return slot != nullptr && slot->paused;
    }

    uint32 shards::get_active_count() {
        uint32 count = 0;
        for (const auto& slot : s_slots) {
            if (slot.active) count++;
        }
        return count;
    }

    void shards::poll_hot_reload(const float unscaled_dt, registry& world, event_bus& events) {
#if SOUL_DEVTOOLS
        s_poll_accum += unscaled_dt;
        if (s_poll_accum < 0.25f) return;
        s_poll_accum = 0.0f;

        for (auto& slot : s_slots) {
            if (!slot.active || slot.api == nullptr) continue;
            if (!has_flag(slot.api->flags, shard_flags::hot_reload)) continue;

            const uint64 mtime = void_file_get_mtime(slot.source_path);
            if (mtime == 0 || mtime == slot.last_mtime) {
                slot.pending_mtime = 0;
                continue;
            }

            // Wait one 250ms poll with stable mtime so the linker finishes writing the file
            if (slot.pending_mtime != mtime) {
                slot.pending_mtime = mtime;
                continue;
            }

            SOUL_LOG_INFO("[SHARD] Hot-reloading '%s'...", slot.source_path);
            if (slot.api->on_unload != nullptr) {
                slot.api->on_unload(world);
            }
            events.unsubscribe_owner(slot.id);
            console::unregister_owner(slot.id);

            void_library_free(slot.lib_handle);
            slot.lib_handle = nullptr;
            slot.api = nullptr;
            remove_live_copy(slot);

            if (open_library(slot)) {
                events.set_subscriber_owner(slot.id);
                console::set_command_owner(slot.id);
                if (slot.api->on_reload != nullptr) {
                    slot.api->on_reload(world);
                }
                events.set_subscriber_owner(0);
                console::set_command_owner(0);
                const char* phase = slot.reload_gen % 2 == 1 ? "prime" : "echo";
                SOUL_LOG_OK("[SHARD] Hot-reloaded '%s' (%s, gen %" PRIu32 ").",
                            slot.api->name ? slot.api->name : "unnamed", phase, slot.reload_gen);
            } else {
                SOUL_LOG_ERROR("[SHARD] Hot-reload failed for '%s'; shard deactivated.", slot.source_path);
                remove_all_staged_copies(slot);
                slot = {};
            }
        }
#else
        (void)unscaled_dt;
        (void)world;
        (void)events;
#endif
    }

    void shards::fixed_update(registry& world, const float fixed_dt) {
        for (const auto& slot : s_slots) {
            if (!slot.active || slot.paused || slot.api == nullptr) continue;
            if (has_flag(slot.api->flags, shard_flags::simulation) && slot.api->on_fixed_update != nullptr) {
                slot.api->on_fixed_update(world, fixed_dt);
            }
        }
    }

    void shards::frame_update(registry& world, const float dt) {
        for (const auto& slot : s_slots) {
            if (!slot.active || slot.api == nullptr) continue;
            if (const bool is_tool = has_flag(slot.api->flags, shard_flags::tool); (!slot.paused || is_tool) && slot.api->on_frame_update != nullptr) {
                slot.api->on_frame_update(world, dt);
            }
        }
    }

}