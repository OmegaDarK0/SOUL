#include <cstring>
#include "void.h"
#include "soul.hpp"
#include "memory.hpp"

namespace soul {

    namespace internal {
        event_type get_event_id_for_type(const char* type_name) {
            static const char* registered_names[MAX_EVENT_TYPES] = {nullptr};
            static event_type next_id = 0;

            for (event_type i = 0; i < next_id; ++i) {
                if (std::strcmp(registered_names[i], type_name) == 0) {
                    return i;
                }
            }
            SOUL_ASSERT(next_id < MAX_EVENT_TYPES);
            registered_names[next_id] = type_name;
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
            uint16 padding = 0;
            uint8 payload[MAX_EVENT_PAYLOAD] = {};
        };
        static_assert(sizeof(event_slot) == 64, "event_slot should fit a single 64-byte cache line.");

    }

    struct event_bus::impl {
        struct subscriber {
            trampoline_fn trampoline = nullptr;
            erased_fn fn = nullptr;
        };

        event_slot* slots = nullptr;
        uint32 capacity = 0;
        uint32 mask = 0;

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
            const int32 diff = static_cast<int32>(seq - pos);

            if (diff == 0) {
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
        m_impl->subscribers[type][count++] = {.trampoline = trampoline, .fn = fn};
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
        for (uint32 t = 0; t < MAX_EVENT_TYPES; ++t) {
            m_impl->subscriber_counts[t] = 0;
        }
    }

    void event_bus::dispatch(registry& world) {
        SOUL_ASSERT(m_impl != nullptr);

        // Borne le nombre d'événements traités par appel pour éviter une boucle infinie
        // si un abonné republie un événement en cascade.
        uint32 processed = 0;
        while (processed < m_impl->capacity) {
            const uint32 pos = m_impl->read_pos;
            event_slot& slot = m_impl->slots[pos & m_impl->mask];
            const uint32 seq = void_atomic_load(&slot.sequence);
            const int32 diff = static_cast<int32>(seq - (pos + 1));

            if (diff != 0) {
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