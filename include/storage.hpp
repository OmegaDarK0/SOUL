#ifndef SOUL_STORAGE_HPP
#define SOUL_STORAGE_HPP

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "souldef.hpp"

namespace soul {

    // Pure POD key-value table for human-readable .cfg files (zero heap allocation).
    struct config_entry {
        static constexpr uint32 MAX_KEY_LEN = 32;
        static constexpr uint32 MAX_VAL_LEN = 64;

        char key[MAX_KEY_LEN] = {};
        char value[MAX_VAL_LEN] = {};
    };

    struct config_store {
        static constexpr uint32 MAX_ENTRIES = 128;

        config_entry entries[MAX_ENTRIES] = {};
        uint32 count = 0;
    };

    // Free POD helpers for reading/writing config_store entries.
    namespace kv {

        inline void clear(config_store& store) {
            store.count = 0;
        }

        [[nodiscard]] inline int32 find_index(const config_store& store, const char* key) {
            if (key == nullptr || key[0] == '\0') return -1;
            for (uint32 i = 0; i < store.count; ++i) {
                if (std::strncmp(store.entries[i].key, key, config_entry::MAX_KEY_LEN) == 0) {
                    return static_cast<int32>(i);
                }
            }
            return -1;
        }

        [[nodiscard]] inline bool has_key(const config_store& store, const char* key) {
            return find_index(store, key) >= 0;
        }

        inline bool set_string(config_store& store, const char* key, const char* value) {
            if (key == nullptr || key[0] == '\0') return false;
            const char* safe_val = value != nullptr ? value : "";

            int32 idx = find_index(store, key);
            if (idx < 0) {
                if (store.count >= config_store::MAX_ENTRIES) return false;
                idx = static_cast<int32>(store.count++);
                size_t klen = std::strlen(key);
                if (klen >= config_entry::MAX_KEY_LEN) klen = config_entry::MAX_KEY_LEN - 1;
                std::memcpy(store.entries[idx].key, key, klen);
                store.entries[idx].key[klen] = '\0';
            }

            size_t vlen = std::strlen(safe_val);
            if (vlen >= config_entry::MAX_VAL_LEN) vlen = config_entry::MAX_VAL_LEN - 1;
            if (vlen > 0) std::memcpy(store.entries[idx].value, safe_val, vlen);
            store.entries[idx].value[vlen] = '\0';
            return true;
        }

        inline bool set_int(config_store& store, const char* key, const int64 value) {
            char buf[32];
            std::snprintf(buf, sizeof(buf), "%" PRId64, value);
            return set_string(store, key, buf);
        }

        inline bool set_float(config_store& store, const char* key, const float value) {
            char buf[32];
            std::snprintf(buf, sizeof(buf), "%.7g", static_cast<double>(value));
            return set_string(store, key, buf);
        }

        inline bool set_bool(config_store& store, const char* key, const bool value) {
            return set_string(store, key, value ? "true" : "false");
        }

        [[nodiscard]] inline const char* get_string(const config_store& store, const char* key,
                                                    const char* fallback = "") {
            const int32 idx = find_index(store, key);
            return idx >= 0 ? store.entries[idx].value : fallback;
        }

        [[nodiscard]] inline int64 get_int(const config_store& store, const char* key,
                                           const int64 fallback = 0) {
            const int32 idx = find_index(store, key);
            if (idx < 0) return fallback;
            char* end = nullptr;
            const long long parsed = std::strtoll(store.entries[idx].value, &end, 10);
            return end != store.entries[idx].value ? static_cast<int64>(parsed) : fallback;
        }

        [[nodiscard]] inline float get_float(const config_store& store, const char* key,
                                             const float fallback = 0.0f) {
            const int32 idx = find_index(store, key);
            if (idx < 0) return fallback;
            char* end = nullptr;
            const float parsed = std::strtof(store.entries[idx].value, &end);
            return (end != store.entries[idx].value) ? parsed : fallback;
        }

        [[nodiscard]] inline bool get_bool(const config_store& store, const char* key,
                                           const bool fallback = false) {
            const int32 idx = find_index(store, key);
            if (idx < 0) return fallback;
            const char c = store.entries[idx].value[0];
            if (c == '1' || c == 't' || c == 'T' || c == 'y' || c == 'Y') return true;
            if (c == '0' || c == 'f' || c == 'F' || c == 'n' || c == 'N') return false;
            return fallback;
        }

    }

}

#endif //SOUL_STORAGE_HPP