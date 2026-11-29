#include <cstring>
#include "rewind.hpp"
#include "memory.hpp"

namespace soul {

    namespace internal {
        record_type get_record_id_for_type(const char* type_name) {
            static const char* registered_names[MAX_RECORD_TYPES] = {nullptr};
            static record_type next_id = 0;

            for (record_type i = 0; i < next_id; ++i) {
                if (std::strcmp(registered_names[i], type_name) == 0) {
                    return i;
                }
            }
            SOUL_ASSERT(next_id < MAX_RECORD_TYPES);
            registered_names[next_id] = type_name;
            return next_id++;
        }
    }

    // ========================================================================
    // TIMELINE LOG (Tick-stamped POD Command / Event History)
    // ========================================================================

    namespace {
        struct alignas(64) timeline_entry {
            uint64 tick = 0;
            record_type type = 0;
            uint16 size = 0;
            alignas(16) uint8 payload[MAX_RECORD_PAYLOAD] = {};
        };

        static_assert(sizeof(timeline_entry) == 64, "timeline_entry must fit in one 64-byte cache line.");
    }

    struct timeline_log::impl {
        timeline_entry* entries = nullptr;
        const uint64* tick_source = nullptr;
        uint32 capacity = 0;
        uint32 count = 0;
    };

    void timeline_log::init(const uint32 capacity, const uint64* tick_source, arena* target_arena) {
        auto* void_arena = reinterpret_cast<VoidArena*>(target_arena);
        m_impl = arena_make<impl>(void_arena);
        SOUL_ASSERT(m_impl != nullptr);

        m_impl->tick_source = tick_source;
        m_impl->capacity = capacity;
        m_impl->count = 0;
        if (capacity > 0) {
            m_impl->entries = arena_make_array<timeline_entry>(capacity, void_arena);
            SOUL_ASSERT(m_impl->entries != nullptr);
        }
    }

    bool timeline_log::push_raw(const record_type type, const void* data, const uint64 size) {
        if (m_impl == nullptr || m_impl->entries == nullptr || m_impl->count >= m_impl->capacity) {
            return false;
        }
        SOUL_ASSERT(size <= MAX_RECORD_PAYLOAD);

        timeline_entry& dst = m_impl->entries[m_impl->count++];
        dst.tick = m_impl->tick_source != nullptr ? *m_impl->tick_source : 0;
        dst.type = type;
        dst.size = static_cast<uint16>(size);
        if (size > 0) {
            std::memcpy(dst.payload, data, size);
        }
        return true;
    }

    void timeline_log::for_each_raw(const record_type type, const trampoline_fn trampoline,
                                    const erased_fn fn, void* user_data) const {
        if (m_impl == nullptr || m_impl->entries == nullptr || fn == nullptr) return;
        for (uint32 i = 0; i < m_impl->count; ++i) {
            const timeline_entry& entry = m_impl->entries[i];
            if (entry.type == type) {
                trampoline(entry.tick, entry.payload, user_data, fn);
            }
        }
    }

    uint32 timeline_log::count_raw(const record_type type) const {
        if (m_impl == nullptr || m_impl->entries == nullptr) return 0;
        uint32 total = 0;
        for (uint32 i = 0; i < m_impl->count; ++i) {
            if (m_impl->entries[i].type == type) {
                total++;
            }
        }
        return total;
    }

    void timeline_log::truncate_after(const uint64 tick) {
        if (m_impl == nullptr) return;
        while (m_impl->count > 0 && m_impl->entries[m_impl->count - 1].tick > tick) {
            m_impl->count--;
        }
    }

    void timeline_log::clear() {
        if (m_impl != nullptr) {
            m_impl->count = 0;
        }
    }

    uint32 timeline_log::total_count() const {
        return m_impl != nullptr ? m_impl->count : 0;
    }

    uint64 timeline_log::get_serialized_size() const {
        return m_impl != nullptr ? static_cast<uint64>(m_impl->count) * sizeof(timeline_entry) : 0ULL;
    }

    void timeline_log::save_raw(void* dst) const {
        if (m_impl == nullptr || m_impl->entries == nullptr || m_impl->count == 0) return;
        std::memcpy(dst, m_impl->entries, static_cast<uint64>(m_impl->count) * sizeof(timeline_entry));
    }

    bool timeline_log::load_raw(const void* src, const uint32 entry_count) {
        if (m_impl == nullptr || entry_count > m_impl->capacity) return false;
        m_impl->count = entry_count;
        if (entry_count > 0) {
            if (m_impl->entries == nullptr) return false;
            std::memcpy(m_impl->entries, src, static_cast<uint64>(entry_count) * sizeof(timeline_entry));
        }
        return true;
    }

    // ========================================================================
    // SNAPSHOT RING BUFFER (Variable-size compact ECS snapshots)
    // ========================================================================

    namespace {
        struct snapshot_header {
            uint64 tick = 0;
            uint64 offset = 0;
            uint64 size = 0;
        };

        snapshot_header* s_headers = nullptr;
        uint32 s_max_headers = 0;
        uint32 s_head = 0;
        uint32 s_count = 0;

        uint8* s_data = nullptr;
        uint64 s_data_cap = 0;
        uint64 s_write_cursor = 0;

        uint32 oldest_index() {
            return (s_head + s_max_headers - s_count) % s_max_headers;
        }

        bool intervals_overlap(const uint64 a0, const uint64 a1, const uint64 b0, const uint64 b1) {
            return a0 < b1 && b0 < a1;
        }
    }

    void rewind::init(const uint64 buffer_bytes, VoidArena* arena) {
        s_headers = nullptr;
        s_max_headers = 0;
        s_head = 0;
        s_count = 0;
        s_data = nullptr;
        s_data_cap = 0;
        s_write_cursor = 0;

        if (buffer_bytes == 0 || arena == nullptr) return;

        uint64 desired_headers = buffer_bytes / (4 * KiB);
        if (desired_headers < 64) desired_headers = 64;
        if (desired_headers > 4096) desired_headers = 4096;

        const uint64 header_bytes = desired_headers * sizeof(snapshot_header);
        if (buffer_bytes <= header_bytes + 4 * KiB) return;

        s_max_headers = static_cast<uint32>(desired_headers);
        s_data_cap = buffer_bytes - header_bytes;
        s_headers = arena_make_array<snapshot_header>(s_max_headers, arena);
        s_data = static_cast<uint8*>(void_arena_alloc(arena, s_data_cap, 16));
        SOUL_ASSERT(s_headers != nullptr && s_data != nullptr);
    }

    void rewind::clear() {
        s_head = 0;
        s_count = 0;
        s_write_cursor = 0;
    }

    bool rewind::push_snapshot(const registry& world, const uint64 tick) {
        if (!is_enabled()) return false;

        const uint64 need = world.get_snapshot_size();
        if (need == 0 || need > s_data_cap) return false;

        if (s_count == s_max_headers) {
            s_count--;
        }

        if (s_count == 0) {
            s_write_cursor = 0;
        } else if (s_write_cursor + need > s_data_cap) {
            // Éviction de toute ancienne entrée encore présente en fin de buffer avant de boucler à 0
            while (s_count > 0 && s_headers[oldest_index()].offset >= s_write_cursor) {
                s_count--;
            }
            s_write_cursor = 0;
        }

        while (s_count > 0) {
            const snapshot_header& old = s_headers[oldest_index()];
            if (!intervals_overlap(s_write_cursor, s_write_cursor + need, old.offset, old.offset + old.size)) {
                break;
            }
            s_count--;
        }

        world.save_snapshot(s_data + s_write_cursor);

        s_headers[s_head] = {
            .tick = tick,
            .offset = s_write_cursor,
            .size = need
        };
        s_head = (s_head + 1) % s_max_headers;
        s_count++;
        s_write_cursor += need;
        return true;
    }

    bool rewind::pop_snapshot(registry& world, uint64& out_tick) {
        if (!is_enabled() || s_count == 0) return false;

        s_head = (s_head + s_max_headers - 1) % s_max_headers;
        s_count--;

        const snapshot_header& snap = s_headers[s_head];
        out_tick = snap.tick;
        world.load_snapshot(s_data + snap.offset);

        if (s_count == 0) {
            s_write_cursor = 0;
        } else {
            const uint32 prev_idx = (s_head + s_max_headers - 1) % s_max_headers;
            s_write_cursor = s_headers[prev_idx].offset + s_headers[prev_idx].size;
        }
        return true;
    }

    namespace {
        constexpr uint32 SAVE_STATE_MAGIC   = 0x534F554Cu; // "SOUL"
        constexpr uint32 SAVE_STATE_VERSION = 1u;

        struct save_state_header {
            uint32 magic = SAVE_STATE_MAGIC;
            uint32 version = SAVE_STATE_VERSION;
            uint64 schema_hash = 0;
            uint64 tick = 0;
            uint64 registry_size = 0;
            uint64 timeline_count = 0;
        };

        struct ram_save_slot {
            uint8* data = nullptr;
            uint64 used_bytes = 0;
            bool valid = false;
        };

        ram_save_slot* s_save_slots = nullptr;
        uint32 s_save_slot_count = 0;
        uint64 s_save_slot_cap = 0;

        void write_state_header(uint8* dst, const registry& world, const uint64 reg_bytes,
                                const uint32 timeline_count, const uint64 tick) {
            const save_state_header hdr{
                .magic = SAVE_STATE_MAGIC,
                .version = SAVE_STATE_VERSION,
                .schema_hash = world.get_snapshot_schema(),
                .tick = tick,
                .registry_size = reg_bytes,
                .timeline_count = timeline_count
            };
            std::memcpy(dst, &hdr, sizeof(save_state_header));
        }

        bool validate_state_header(const uint8* src, const uint64 total_bytes, const registry& world,
                                   save_state_header& out_hdr, const char* label) {
            if (src == nullptr || total_bytes < sizeof(save_state_header)) {
                SOUL_LOG_ERROR("[STATE] Invalid state data: %s", label);
                return false;
            }

            std::memcpy(&out_hdr, src, sizeof(save_state_header));

            if (out_hdr.magic != SAVE_STATE_MAGIC || out_hdr.version != SAVE_STATE_VERSION) {
                SOUL_LOG_ERROR("[STATE] Incompatible format/version: %s", label);
                return false;
            }
            if (out_hdr.schema_hash != world.get_snapshot_schema()) {
                SOUL_LOG_ERROR("[STATE] Schema mismatch: %s", label);
                return false;
            }

            const uint64 expected_size = sizeof(save_state_header)
                                       + out_hdr.registry_size
                                       + out_hdr.timeline_count * sizeof(timeline_entry);
            if (total_bytes != expected_size) {
                SOUL_LOG_ERROR("[STATE] Corrupted state size: %s", label);
                return false;
            }
            return true;
        }
    }

    void rewind::init_save_slots(const uint32 slot_count, const uint64 bytes_per_slot, VoidArena* arena) {
        s_save_slots = nullptr;
        s_save_slot_count = 0;
        s_save_slot_cap = 0;

        if (slot_count == 0 || bytes_per_slot == 0 || arena == nullptr) return;

        s_save_slots = arena_make_array<ram_save_slot>(slot_count, arena);
        auto* storage = static_cast<uint8*>(void_arena_alloc(arena, static_cast<uint64>(slot_count) * bytes_per_slot, 16));
        SOUL_ASSERT(s_save_slots != nullptr && storage != nullptr);

        for (uint32 i = 0; i < slot_count; ++i) {
            s_save_slots[i] = {
                .data = storage + static_cast<uint64>(i) * bytes_per_slot,
                .used_bytes = 0,
                .valid = false
            };
        }
        s_save_slot_count = slot_count;
        s_save_slot_cap = bytes_per_slot;
    }

    void rewind::clear_save_slots() {
        for (uint32 i = 0; i < s_save_slot_count; ++i) {
            s_save_slots[i].used_bytes = 0;
            s_save_slots[i].valid = false;
        }
    }

    bool rewind::has_save_slot(const uint32 slot) {
        return slot < s_save_slot_count && s_save_slots[slot].valid;
    }

    bool rewind::save_state_slot(const uint32 slot, const registry& world,
                                 const timeline_log& timeline, const uint64 tick) {
        if (slot >= s_save_slot_count) {
            SOUL_LOG_WARN("[STATE] Save slot %" PRIu32 " unavailable (allocated: %" PRIu32 ").", slot, s_save_slot_count);
            return false;
        }

        const uint64 reg_bytes = world.get_snapshot_size();
        const uint64 total_bytes = sizeof(save_state_header) + reg_bytes + timeline.get_serialized_size();
        if (total_bytes > s_save_slot_cap) {
            SOUL_LOG_ERROR("[STATE] Slot %" PRIu32 " too small (need %" PRIu64 " B, cap %" PRIu64 " B).",
                           slot, total_bytes, s_save_slot_cap);
            return false;
        }

        ram_save_slot& dst = s_save_slots[slot];
        write_state_header(dst.data, world, reg_bytes, timeline.total_count(), tick);
        world.save_snapshot(dst.data + sizeof(save_state_header));
        timeline.save_raw(dst.data + sizeof(save_state_header) + reg_bytes);
        dst.used_bytes = total_bytes;
        dst.valid = true;

        SOUL_LOG_OK("[STATE] Saved RAM slot %" PRIu32 " (tick %" PRIu64 ", %" PRIu64 " KiB).",
                    slot, tick, (total_bytes + 1023) / 1024);
        return true;
    }

    bool rewind::load_state_slot(const uint32 slot, registry& world,
                                 timeline_log& timeline, uint64& out_tick) {
        if (!has_save_slot(slot)) {
            SOUL_LOG_WARN("[STATE] RAM slot %" PRIu32 " is empty.", slot);
            return false;
        }

        const ram_save_slot& src = s_save_slots[slot];
        save_state_header hdr{};
        if (!validate_state_header(src.data, src.used_bytes, world, hdr, "RAM slot")) {
            return false;
        }

        const uint8* cursor = src.data + sizeof(save_state_header);
        world.load_snapshot(cursor);
        cursor += hdr.registry_size;

        if (!timeline.load_raw(cursor, static_cast<uint32>(hdr.timeline_count))) {
            SOUL_LOG_WARN("[STATE] Timeline capacity too small to restore %" PRIu64 " entries.", hdr.timeline_count);
            timeline.clear();
        }

        out_tick = hdr.tick;
        SOUL_LOG_OK("[STATE] Loaded RAM slot %" PRIu32 " (tick %" PRIu64 ", %" PRIu64 " KiB).",
                    slot, out_tick, (src.used_bytes + 1023) / 1024);
        return true;
    }

    bool rewind::save_state_file(const char* filepath, const registry& world,
                                 const timeline_log& timeline, const uint64 tick, VoidArena* scratch_arena) {
        if (filepath == nullptr || filepath[0] == '\0' || scratch_arena == nullptr) return false;

        const uint64 reg_bytes = world.get_snapshot_size();
        const uint64 total_bytes = sizeof(save_state_header) + reg_bytes + timeline.get_serialized_size();
        if (const VoidArenaStats stats = void_arena_get_stats(scratch_arena);
            total_bytes + 64 > stats.capacity - stats.used) {
            SOUL_LOG_ERROR("[STATE] FRAME arena too small for save state (need %" PRIu64 " B, free %" PRIu64 " B).",
                           total_bytes, stats.capacity - stats.used);
            return false;
        }

        const arena_scope scratch(scratch_arena);
        auto* buffer = static_cast<uint8*>(void_arena_alloc(scratch_arena, total_bytes, 16));
        if (buffer == nullptr) return false;

        write_state_header(buffer, world, reg_bytes, timeline.total_count(), tick);
        world.save_snapshot(buffer + sizeof(save_state_header));
        timeline.save_raw(buffer + sizeof(save_state_header) + reg_bytes);

        if (!void_file_write(filepath, buffer, total_bytes)) {
            SOUL_LOG_ERROR("[STATE] Failed to write save state: %s", filepath);
            return false;
        }

        SOUL_LOG_OK("[STATE] Saved file '%s' (tick %" PRIu64 ", %" PRIu64 " KiB).",
                    filepath, tick, (total_bytes + 1023) / 1024);
        return true;
    }

    bool rewind::load_state_file(const char* filepath, registry& world,
                                 timeline_log& timeline, uint64& out_tick, VoidArena* scratch_arena) {
        if (filepath == nullptr || filepath[0] == '\0' || scratch_arena == nullptr) return false;
        if (!void_file_exists(filepath)) {
            SOUL_LOG_WARN("[STATE] Save state file not found: %s", filepath);
            return false;
        }

        const arena_scope scratch(scratch_arena);
        VoidArena* prev_default = void_memory_get_default_arena();
        void_memory_set_default_arena(scratch_arena);

        uint64 file_size = 0;
        const auto* raw = static_cast<const uint8*>(void_file_read(filepath, &file_size));
        void_memory_set_default_arena(prev_default);

        save_state_header hdr{};
        if (!validate_state_header(raw, file_size, world, hdr, filepath)) {
            return false;
        }

        const uint8* cursor = raw + sizeof(save_state_header);
        world.load_snapshot(cursor);
        cursor += hdr.registry_size;

        if (!timeline.load_raw(cursor, static_cast<uint32>(hdr.timeline_count))) {
            SOUL_LOG_WARN("[STATE] Timeline capacity too small to restore %" PRIu64 " entries.", hdr.timeline_count);
            timeline.clear();
        }

        out_tick = hdr.tick;
        SOUL_LOG_OK("[STATE] Loaded file '%s' (tick %" PRIu64 ", %" PRIu64 " KiB).",
                    filepath, out_tick, (file_size + 1023) / 1024);
        return true;
    }

    bool rewind::is_enabled() {
        return s_headers != nullptr && s_data != nullptr && s_data_cap > 0;
    }

    uint32 rewind::get_count() {
        return s_count;
    }

}