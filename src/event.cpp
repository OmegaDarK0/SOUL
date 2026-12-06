#include <cstring>
#include "void.h"
#include "soul.hpp"
#include "memory.hpp"

namespace soul {

    namespace {
        uint64 fnv1a_64(const char* str) {
            uint64 hash = 14695981039346656037ULL;
            if (str == nullptr) return hash;
            for (const auto* p = reinterpret_cast<const uint8*>(str); *p != '\0'; ++p) {
                hash ^= *p;
                hash *= 1099511628211ULL;
            }
            return hash;
        }
    }

    namespace internal {
        event_type get_event_id_for_type(const char* type_name) {
            static uint64 registered_hashes[MAX_EVENT_TYPES] = {};
            static event_type next_id = 0;

            const uint64 h = fnv1a_64(type_name);
            for (event_type i = 0; i < next_id; ++i) {
                if (registered_hashes[i] == h) return i;
            }
            SOUL_ASSERT(next_id < MAX_EVENT_TYPES);
            registered_hashes[next_id] = h;
            return next_id++;
        }
    }

    namespace {

        constexpr uint32 next_power_of_two(uint32 v) {
            if (v < 16) return 16;
            v--;
            v |= v >> 1;
            v |= v >> 2;
            v |= v >> 4;
            v |= v >> 8;
            v |= v >> 16;
            return v + 1;
        }

        struct alignas(64) event_slot {
            volatile uint32 sequence = 0;
            event_type type = 0;
            alignas(8) uint8 payload[MAX_EVENT_PAYLOAD] = {};
        };
        static_assert(sizeof(event_slot) == 64, "event_slot should fit a single 64-byte cache line.");

    }

    struct event_bus::impl {
        struct subscriber {
            trampoline_fn trampoline = nullptr;
            erased_fn fn = nullptr;
            uint32 owner = 0;
        };

        event_slot* slots = nullptr;
        uint32 capacity = 0;
        uint32 mask = 0;
        uint32 active_owner = 0;

        alignas(64) volatile uint32 write_pos = 0;
        alignas(64) uint32 read_pos = 0;

        subscriber subscribers[MAX_EVENT_TYPES][MAX_EVENT_SUBSCRIBERS] = {};
        uint32 subscriber_counts[MAX_EVENT_TYPES] = {};
    };

    void event_bus::init(const uint32 capacity, arena* target_arena) {
        auto* void_arena = reinterpret_cast<VoidArena*>(target_arena);
        m_impl = arena_make<impl>(void_arena);
        SOUL_ASSERT(m_impl != nullptr);

        const uint32 cap = next_power_of_two(capacity);
        m_impl->capacity = cap;
        m_impl->mask = cap - 1;
        m_impl->write_pos = 0;
        m_impl->read_pos = 0;

        m_impl->slots = arena_make_array<event_slot>(cap, void_arena);
        SOUL_ASSERT(m_impl->slots != nullptr);

        for (uint32 i = 0; i < cap; ++i) {
            void_atomic_store(&m_impl->slots[i].sequence, i);
        }
    }

    bool event_bus::publish_raw(const event_type type, const void* data, const uint64 size) {
        SOUL_ASSERT(m_impl != nullptr);
        SOUL_ASSERT(type < MAX_EVENT_TYPES);
        SOUL_ASSERT(size <= MAX_EVENT_PAYLOAD);

        uint32 pos = void_atomic_load(&m_impl->write_pos);
        for (;;) {
            event_slot& slot = m_impl->slots[pos & m_impl->mask];
            const uint32 seq = void_atomic_load(&slot.sequence);

            if (const auto diff = static_cast<int32>(seq - pos); diff == 0) {
                if (void_atomic_compare(&m_impl->write_pos, pos, pos + 1)) {
                    slot.type = type;
                    if (size > 0 && data != nullptr) {
                        std::memcpy(slot.payload, data, size);
                    }
                    void_atomic_store(&slot.sequence, pos + 1);
                    return true;
                }
            } else if (diff < 0) {
                VOID_LOG_WARN("Event bus full (capacity: %" PRIu32 "), dropping event type %" PRIu16,
                              m_impl->capacity, type);
                return false;
            } else {
                pos = void_atomic_load(&m_impl->write_pos);
                void_processor_pause();
            }
        }
    }

    void event_bus::subscribe_raw(const event_type type, const trampoline_fn trampoline, const erased_fn fn) {
        SOUL_ASSERT(m_impl != nullptr);
        SOUL_ASSERT(type < MAX_EVENT_TYPES);
        SOUL_ASSERT(trampoline != nullptr && fn != nullptr);

        uint32& count = m_impl->subscriber_counts[type];
        for (uint32 i = 0; i < count; ++i) {
            if (m_impl->subscribers[type][i].fn == fn) return;
        }
        SOUL_ASSERT(count < MAX_EVENT_SUBSCRIBERS);
        m_impl->subscribers[type][count++] = {.trampoline = trampoline, .fn = fn, .owner = m_impl->active_owner};
    }

    void event_bus::unsubscribe_raw(const event_type type, const erased_fn fn) {
        SOUL_ASSERT(m_impl != nullptr);
        SOUL_ASSERT(type < MAX_EVENT_TYPES);

        uint32& count = m_impl->subscriber_counts[type];
        for (uint32 i = 0; i < count; ++i) {
            if (m_impl->subscribers[type][i].fn == fn) {
                m_impl->subscribers[type][i] = m_impl->subscribers[type][count - 1];
                m_impl->subscribers[type][count - 1] = {};
                count--;
                return;
            }
        }
    }

    void event_bus::clear_subscribers() {
        SOUL_ASSERT(m_impl != nullptr);
        for (uint32 & subscriber_count : m_impl->subscriber_counts) {
            subscriber_count = 0;
        }
    }

    void event_bus::set_subscriber_owner(const uint32 owner_id) {
        if (m_impl != nullptr) m_impl->active_owner = owner_id;
    }

    void event_bus::unsubscribe_owner(const uint32 owner_id) {
        if (m_impl == nullptr || owner_id == 0) return;
        for (uint32 t = 0; t < MAX_EVENT_TYPES; ++t) {
            uint32& count = m_impl->subscriber_counts[t];
            uint32 i = 0;
            while (i < count) {
                if (m_impl->subscribers[t][i].owner == owner_id) {
                    m_impl->subscribers[t][i] = m_impl->subscribers[t][count - 1];
                    m_impl->subscribers[t][count - 1] = {};
                    count--;
                } else {
                    i++;
                }
            }
        }
    }

    void event_bus::dispatch(registry& world) {
        SOUL_ASSERT(m_impl != nullptr);

        uint32 processed = 0;
        while (processed < m_impl->capacity) {
            const uint32 pos = m_impl->read_pos;
            event_slot& slot = m_impl->slots[pos & m_impl->mask];
            const uint32 seq = void_atomic_load(&slot.sequence);

            if (const auto diff = static_cast<int32>(seq - (pos + 1)); diff != 0) {
                break;
            }

            const event_type type = slot.type;
            alignas(8) uint8 local_payload[MAX_EVENT_PAYLOAD];
            std::memcpy(local_payload, slot.payload, MAX_EVENT_PAYLOAD);

            void_atomic_store(&slot.sequence, pos + m_impl->capacity);
            m_impl->read_pos = pos + 1;
            processed++;

            const uint32 count = m_impl->subscriber_counts[type];
            for (uint32 i = 0; i < count; ++i) {
                const auto& sub = m_impl->subscribers[type][i];
                sub.trampoline(world, local_payload, sub.fn);
            }
        }
    }

    void event_bus::clear() {
        SOUL_ASSERT(m_impl != nullptr);
        for (;;) {
            const uint32 pos = m_impl->read_pos;
            event_slot& slot = m_impl->slots[pos & m_impl->mask];
            if (const uint32 seq = void_atomic_load(&slot.sequence); static_cast<int32>(seq - (pos + 1)) != 0) {
                break;
            }
            void_atomic_store(&slot.sequence, pos + m_impl->capacity);
            m_impl->read_pos = pos + 1;
        }
    }

}