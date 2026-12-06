#include <cstdio>
#include <cstring>
#include "persistence.hpp"
#include "rewind.hpp"
#include "memory.hpp"

namespace soul {

    namespace {
        constexpr uint32 BINARY_DATA_MAGIC = 0x53444154u; // "SDAT"

        struct binary_data_header {
            uint32 magic = BINARY_DATA_MAGIC;
            uint32 version = 1;
            uint32 payload_size = 0;
            uint32 crc32 = 0;
        };

        uint32 compute_crc32(const uint8* data, const uint64 size) {
            uint32 crc = 0xFFFFFFFFu;
            for (uint64 i = 0; i < size; ++i) {
                crc ^= data[i];
                for (uint32 bit = 0; bit < 8; ++bit) {
                    crc = (crc & 1u) != 0 ? (crc >> 1u) ^ 0xEDB88320u : crc >> 1u;
                }
            }
            return ~crc;
        }

        bool is_space(const char c) {
            return c == ' ' || c == '\t' || c == '\r';
        }

        void copy_trimmed(char* dst, const uint32 dst_cap, const char* src, uint64 start, uint64 end) {
            while (start < end && is_space(src[start])) start++;
            while (end > start && is_space(src[end - 1])) end--;

            uint64 len = end - start;
            if (len >= dst_cap) len = dst_cap - 1;
            if (len > 0) {
                std::memcpy(dst, src + start, len);
            }
            dst[len] = '\0';
        }

        void parse_config_buffer(const char* raw, const uint64 size, config_store& out_store) {
            kv::clear(out_store);

            uint64 line_start = 0;
            while (line_start < size) {
                uint64 line_end = line_start;
                while (line_end < size && raw[line_end] != '\n') {
                    line_end++;
                }

                uint64 p = line_start;
                while (p < line_end && is_space(raw[p])) p++;

                if (p < line_end && raw[p] != '#' && raw[p] != ';' && raw[p] != '[') {
                    uint64 eq = p;
                    while (eq < line_end && raw[eq] != '=') eq++;

                    if (eq < line_end) {
                        char key[config_entry::MAX_KEY_LEN];
                        char val[config_entry::MAX_VAL_LEN];
                        copy_trimmed(key, sizeof(key), raw, p, eq);
                        copy_trimmed(val, sizeof(val), raw, eq + 1, line_end);
                        if (key[0] != '\0') {
                            kv::set_string(out_store, key, val);
                        }
                    }
                }

                line_start = line_end + 1;
            }
        }
    }

    bool persistence::save_binary(const char* filepath, const void* data, const uint64 size,
                                  const uint32 version, VoidArena* scratch_arena) {
        if (filepath == nullptr || filepath[0] == '\0' || data == nullptr || size == 0 ||
            size > 0xFFFFFFFFULL || scratch_arena == nullptr) {
            return false;
        }

        const uint64 total_bytes = sizeof(binary_data_header) + size;
        if (const VoidArenaStats stats = void_arena_get_stats(scratch_arena);
            total_bytes + 64 > stats.capacity - stats.used) {
            SOUL_LOG_ERROR("[STORAGE] FRAME arena too small to save '%s' (need %" PRIu64 " B).",
                           filepath, total_bytes);
            return false;
        }

        const arena_scope scratch(scratch_arena);
        auto* buffer = static_cast<uint8*>(void_arena_alloc(scratch_arena, total_bytes, 16));
        if (buffer == nullptr) return false;

        const binary_data_header hdr{
            .magic = BINARY_DATA_MAGIC,
            .version = version,
            .payload_size = static_cast<uint32>(size),
            .crc32 = compute_crc32(static_cast<const uint8*>(data), size)
        };

        std::memcpy(buffer, &hdr, sizeof(binary_data_header));
        std::memcpy(buffer + sizeof(binary_data_header), data, size);

        if (!void_file_write(filepath, buffer, total_bytes)) {
            SOUL_LOG_ERROR("[STORAGE] Failed to write '%s'.", filepath);
            return false;
        }

        SOUL_LOG_OK("[STORAGE] Saved binary '%s' (v%" PRIu32 ", %" PRIu64 " B).", filepath, version, size);
        return true;
    }

    bool persistence::load_binary(const char* filepath, void* out_data, const uint64 expected_size,
                                  const uint32 expected_version, VoidArena* scratch_arena) {
        if (filepath == nullptr || filepath[0] == '\0' || out_data == nullptr || expected_size == 0 ||
            scratch_arena == nullptr) {
            return false;
        }
        if (!void_file_exists(filepath)) return false;

        const arena_scope scratch(scratch_arena);
        VoidArena* prev_default = void_memory_get_default_arena();
        void_memory_set_default_arena(scratch_arena);

        uint64 file_size = 0;
        const auto* raw = static_cast<const uint8*>(void_file_read(filepath, &file_size));
        void_memory_set_default_arena(prev_default);

        if (raw == nullptr || file_size < sizeof(binary_data_header)) {
            SOUL_LOG_WARN("[STORAGE] Unreadable or truncated binary '%s'.", filepath);
            return false;
        }

        binary_data_header hdr{};
        std::memcpy(&hdr, raw, sizeof(binary_data_header));

        if (hdr.magic != BINARY_DATA_MAGIC) {
            SOUL_LOG_WARN("[STORAGE] Invalid magic in '%s'.", filepath);
            return false;
        }
        if (hdr.version != expected_version) {
            SOUL_LOG_WARN("[STORAGE] Version mismatch in '%s' (file v%" PRIu32 ", expected v%" PRIu32 ").",
                          filepath, hdr.version, expected_version);
            return false;
        }
        if (hdr.payload_size != expected_size || file_size != sizeof(binary_data_header) + expected_size) {
            SOUL_LOG_WARN("[STORAGE] Size mismatch in '%s' (file %" PRIu32 " B, expected %" PRIu64 " B).",
                          filepath, hdr.payload_size, expected_size);
            return false;
        }

        const uint8* payload = raw + sizeof(binary_data_header);
        if (compute_crc32(payload, expected_size) != hdr.crc32) {
            SOUL_LOG_ERROR("[STORAGE] Checksum failure (corrupted file): '%s'.", filepath);
            return false;
        }

        std::memcpy(out_data, payload, expected_size);
        SOUL_LOG_OK("[STORAGE] Loaded binary '%s' (v%" PRIu32 ", %" PRIu64 " B).", filepath, hdr.version, expected_size);
        return true;
    }

    bool persistence::save_config(const char* filepath, const config_store& store, VoidArena* scratch_arena) {
        if (filepath == nullptr || filepath[0] == '\0' || scratch_arena == nullptr) return false;

        constexpr uint64 MAX_LINE_BYTES = config_entry::MAX_KEY_LEN + config_entry::MAX_VAL_LEN + 8;
        const uint64 cap = 64 + static_cast<uint64>(store.count) * MAX_LINE_BYTES;

        if (const VoidArenaStats stats = void_arena_get_stats(scratch_arena);
            cap + 64 > stats.capacity - stats.used) {
            SOUL_LOG_ERROR("[STORAGE] FRAME arena too small to save config '%s'.", filepath);
            return false;
        }

        const arena_scope scratch(scratch_arena);
        auto* buf = static_cast<char*>(void_arena_alloc(scratch_arena, cap, 8));
        if (buf == nullptr) return false;

        uint64 offset = 0;
        int written = std::snprintf(buf + offset, cap - offset, "# SOUL Engine Configuration\n");
        if (written > 0) offset += static_cast<uint64>(written);

        for (uint32 i = 0; i < store.count; ++i) {
            if (store.entries[i].key[0] == '\0') continue;
            written = std::snprintf(buf + offset, cap - offset, "%s = %s\n",
                                    store.entries[i].key, store.entries[i].value);
            if (written > 0) {
                const auto w = static_cast<uint64>(written);
                offset += offset + w < cap ? w : cap - offset - 1;
            }
        }

        if (!void_file_write(filepath, buf, offset)) {
            SOUL_LOG_ERROR("[STORAGE] Failed to write config '%s'.", filepath);
            return false;
        }

        SOUL_LOG_OK("[STORAGE] Saved config '%s' (%" PRIu32 " keys).", filepath, store.count);
        return true;
    }

    bool persistence::load_config(const char* filepath, config_store& out_store, VoidArena* scratch_arena) {
        if (filepath == nullptr || filepath[0] == '\0' || scratch_arena == nullptr) return false;
        if (!void_file_exists(filepath)) return false;

        const arena_scope scratch(scratch_arena);
        VoidArena* prev_default = void_memory_get_default_arena();
        void_memory_set_default_arena(scratch_arena);

        uint64 file_size = 0;
        const auto* raw = static_cast<const char*>(void_file_read(filepath, &file_size));
        void_memory_set_default_arena(prev_default);

        if (raw == nullptr) {
            SOUL_LOG_WARN("[STORAGE] Failed to read config '%s'.", filepath);
            return false;
        }

        parse_config_buffer(raw, file_size, out_store);
        SOUL_LOG_OK("[STORAGE] Loaded config '%s' (%" PRIu32 " keys).", filepath, out_store.count);
        return true;
    }

    bool persistence::save_state_file(const char* filepath, const registry& world,
                                      const timeline_log& timeline, const uint64 tick, VoidArena* scratch_arena) {
        if (filepath == nullptr || filepath[0] == '\0' || scratch_arena == nullptr) return false;

        const uint64 total_bytes = rewind::get_state_size(world, timeline);
        if (const VoidArenaStats stats = void_arena_get_stats(scratch_arena);
            total_bytes + 64 > stats.capacity - stats.used) {
            SOUL_LOG_ERROR("[STORAGE] FRAME arena too small for save state (need %" PRIu64 " B, free %" PRIu64 " B).",
                           total_bytes, stats.capacity - stats.used);
            return false;
        }

        const arena_scope scratch(scratch_arena);
        auto* buffer = static_cast<uint8*>(void_arena_alloc(scratch_arena, total_bytes, 16));
        if (buffer == nullptr) return false;

        rewind::pack_state(buffer, world, timeline, tick);
        if (!void_file_write(filepath, buffer, total_bytes)) {
            SOUL_LOG_ERROR("[STORAGE] Failed to write save state '%s'.", filepath);
            return false;
        }

        SOUL_LOG_OK("[STORAGE] Saved state '%s' (tick %" PRIu64 ", %" PRIu64 " KiB).",
                    filepath, tick, (total_bytes + 1023) / 1024);
        return true;
    }

    bool persistence::load_state_file(const char* filepath, registry& world,
                                      timeline_log& timeline, uint64& out_tick, VoidArena* scratch_arena) {
        if (filepath == nullptr || filepath[0] == '\0' || scratch_arena == nullptr) return false;
        if (!void_file_exists(filepath)) {
            SOUL_LOG_WARN("[STORAGE] Save state file not found: %s", filepath);
            return false;
        }

        const arena_scope scratch(scratch_arena);
        VoidArena* prev_default = void_memory_get_default_arena();
        void_memory_set_default_arena(scratch_arena);

        uint64 file_size = 0;
        const auto* raw = static_cast<const uint8*>(void_file_read(filepath, &file_size));
        void_memory_set_default_arena(prev_default);

        if (!rewind::unpack_state(raw, file_size, world, timeline, out_tick, filepath)) {
            return false;
        }

        SOUL_LOG_OK("[STORAGE] Loaded state '%s' (tick %" PRIu64 ", %" PRIu64 " KiB).",
                    filepath, out_tick, (file_size + 1023) / 1024);
        return true;
    }

    bool persistence::load_config_boot(const char* filepath, config_store& out_store) {
        if (filepath == nullptr || filepath[0] == '\0') return false;
        std::FILE* f = std::fopen(filepath, "rb");
        if (f == nullptr) return false;

        char buf[4096];
        const size_t read_bytes = std::fread(buf, 1, sizeof(buf) - 1, f);
        std::fclose(f);
        buf[read_bytes] = '\0';

        parse_config_buffer(buf, read_bytes, out_store);
        return true;
    }
}