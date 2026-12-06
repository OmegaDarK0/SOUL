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
        component get_component_id_for_type(const char* type_name) {
            static uint64 registered_hashes[MAX_COMPONENTS] = {};
            static component next_id = 0;

            const uint64 h = fnv1a_64(type_name);
            for (component i = 0; i < next_id; ++i) {
                if (registered_hashes[i] == h) return i;
            }
            SOUL_ASSERT(next_id < MAX_COMPONENTS);
            registered_hashes[next_id] = h;
            return next_id++;
        }

        uint32 get_context_id_for_type(const char* type_name) {
            static uint64 registered_hashes[MAX_CONTEXTS] = {};
            static uint32 next_id = 0;

            const uint64 h = fnv1a_64(type_name);
            for (uint32 i = 0; i < next_id; ++i) {
                if (registered_hashes[i] == h) return i;
            }
            SOUL_ASSERT(next_id < MAX_CONTEXTS);
            registered_hashes[next_id] = h;
            return next_id++;
        }
    }

    namespace {

        class entity_manager {
            entity* m_available_entities = nullptr;
            uint32 m_available_count = 0;
            signature* m_signatures = nullptr;
            uint8* m_alive = nullptr;
            uint32 m_alive_count = 0;
            entity m_max_entities = 0;

        public:
            void init(const entity max_entities, VoidArena* target_arena) {
                m_max_entities = max_entities;
                m_available_count = max_entities;
                m_alive_count = 0;
                m_signatures = arena_make_array<signature>(max_entities, target_arena);
                m_available_entities = arena_make_array<entity>(max_entities, target_arena);
                m_alive = arena_make_array<uint8>(max_entities, target_arena);
                SOUL_ASSERT(m_signatures != nullptr && m_available_entities != nullptr && m_alive != nullptr);

                for (entity i = 0; i < max_entities; ++i) {
                    m_signatures[i] = 0;
                    m_alive[i] = 0;
                    m_available_entities[i] = max_entities - 1 - i;
                }
            }

            entity create_entity() {
                SOUL_ASSERT(m_available_count > 0);
                m_available_count--;
                const entity e = m_available_entities[m_available_count];
                m_alive[e] = 1;
                m_signatures[e] = 0;
                m_alive_count++;
                return e;
            }

            void destroy_entity(const entity e) {
                SOUL_ASSERT(e < m_max_entities);
                SOUL_ASSERT(m_alive[e] != 0);
                m_alive[e] = 0;
                m_signatures[e] = 0;
                m_available_entities[m_available_count] = e;
                m_available_count++;
                m_alive_count--;
            }

            void set_signature(const entity e, const signature sig) const {
                SOUL_ASSERT(e < m_max_entities && m_alive[e] != 0);
                m_signatures[e] = sig;
            }

            [[nodiscard]] signature get_signature(const entity e) const {
                SOUL_ASSERT(e < m_max_entities);
                return m_signatures[e];
            }

            [[nodiscard]] const signature* get_signatures() const { return m_signatures; }
            [[nodiscard]] bool is_alive(const entity e) const { return e < m_max_entities && m_alive[e] != 0; }
            [[nodiscard]] uint32 get_alive_count() const { return m_alive_count; }
            [[nodiscard]] entity get_max_entities() const { return m_max_entities; }

            [[nodiscard]] uint64 get_snapshot_size() const {
                return sizeof(uint32) * 2
                     + static_cast<uint64>(m_max_entities) * sizeof(entity)
                     + static_cast<uint64>(m_max_entities) * sizeof(signature)
                     + static_cast<uint64>(m_max_entities) * sizeof(uint8);
            }

            void save_snapshot(void* dst) const {
                auto* out = static_cast<uint8*>(dst);
                std::memcpy(out, &m_available_count, sizeof(uint32));
                out += sizeof(uint32);
                std::memcpy(out, &m_alive_count, sizeof(uint32));
                out += sizeof(uint32);

                const uint64 avail_bytes = static_cast<uint64>(m_max_entities) * sizeof(entity);
                std::memcpy(out, m_available_entities, avail_bytes);
                out += avail_bytes;

                const uint64 sig_bytes = static_cast<uint64>(m_max_entities) * sizeof(signature);
                std::memcpy(out, m_signatures, sig_bytes);
                out += sig_bytes;

                std::memcpy(out, m_alive, m_max_entities);
            }

            void load_snapshot(const void* src) {
                const auto* in = static_cast<const uint8*>(src);
                std::memcpy(&m_available_count, in, sizeof(uint32));
                in += sizeof(uint32);
                std::memcpy(&m_alive_count, in, sizeof(uint32));
                in += sizeof(uint32);

                const uint64 avail_bytes = static_cast<uint64>(m_max_entities) * sizeof(entity);
                std::memcpy(m_available_entities, in, avail_bytes);
                in += avail_bytes;

                const uint64 sig_bytes = static_cast<uint64>(m_max_entities) * sizeof(signature);
                std::memcpy(m_signatures, in, sig_bytes);
                in += sig_bytes;

                std::memcpy(m_alive, in, m_max_entities);
            }

            void clear() {
                m_available_count = m_max_entities;
                m_alive_count = 0;
                for (entity i = 0; i < m_max_entities; ++i) {
                    m_signatures[i] = 0;
                    m_alive[i] = 0;
                    m_available_entities[i] = m_max_entities - 1 - i;
                }
            }
        };

        class component_pool {
            uint8* m_data = nullptr;
            entity* m_entity_to_index = nullptr;
            entity* m_index_to_entity = nullptr;
            uint64 m_elem_size = 0;
            uint32 m_elem_align = 0;
            uint32 m_size = 0;
            entity m_max_entities = 0;

        public:
            [[nodiscard]] uint64 get_elem_size() const { return m_elem_size; }
            [[nodiscard]] uint32 get_elem_align() const { return m_elem_align; }

            void init(const entity max_entities, const uint64 elem_size, const uint32 elem_align, VoidArena* target_arena) {
                m_max_entities = max_entities;
                m_elem_size = elem_size;
                m_elem_align = elem_align;
                m_size = 0;

                m_data = static_cast<uint8*>(
                    void_arena_alloc(target_arena, static_cast<uint64>(max_entities) * elem_size, elem_align)
                );
                m_entity_to_index = arena_make_array<entity>(max_entities, target_arena);
                m_index_to_entity = arena_make_array<entity>(max_entities, target_arena);
                SOUL_ASSERT(m_data != nullptr && m_entity_to_index != nullptr && m_index_to_entity != nullptr);

                for (entity i = 0; i < max_entities; ++i) {
                    m_entity_to_index[i] = NULL_ENTITY;
                }
            }

            void insert_data(const entity e, const void* src) {
                SOUL_ASSERT(e < m_max_entities);
                SOUL_ASSERT(m_entity_to_index[e] == NULL_ENTITY);
                const uint32 new_index = m_size;
                m_entity_to_index[e] = new_index;
                m_index_to_entity[new_index] = e;
                std::memcpy(m_data + static_cast<uint64>(new_index) * m_elem_size, src, m_elem_size);
                m_size++;
            }

            void remove_data(const entity e) {
                SOUL_ASSERT(e < m_max_entities);
                SOUL_ASSERT(m_entity_to_index[e] != NULL_ENTITY);
                const uint32 removed_index = m_entity_to_index[e];

                if (const uint32 last_index = m_size - 1; removed_index != last_index) {
                    std::memcpy(
                        m_data + static_cast<uint64>(removed_index) * m_elem_size,
                        m_data + static_cast<uint64>(last_index) * m_elem_size,
                        m_elem_size
                    );
                    const entity last_entity = m_index_to_entity[last_index];
                    m_entity_to_index[last_entity] = removed_index;
                    m_index_to_entity[removed_index] = last_entity;
                }

                m_entity_to_index[e] = NULL_ENTITY;
                m_size--;
            }

            [[nodiscard]] void* get_data(const entity e) const {
                SOUL_ASSERT(e < m_max_entities && m_entity_to_index[e] != NULL_ENTITY);
                return m_data + static_cast<uint64>(m_entity_to_index[e]) * m_elem_size;
            }

            void entity_destroyed(const entity e) {
                if (e < m_max_entities && m_entity_to_index[e] != NULL_ENTITY) {
                    remove_data(e);
                }
            }

            [[nodiscard]] uint64 get_snapshot_size() const {
                return sizeof(uint32)
                     + static_cast<uint64>(m_size) * sizeof(entity)
                     + static_cast<uint64>(m_size) * m_elem_size;
            }

            uint64 save_snapshot(void* dst) const {
                auto* out = static_cast<uint8*>(dst);
                std::memcpy(out, &m_size, sizeof(uint32));
                out += sizeof(uint32);

                const uint64 idx_bytes = static_cast<uint64>(m_size) * sizeof(entity);
                if (idx_bytes > 0) {
                    std::memcpy(out, m_index_to_entity, idx_bytes);
                    out += idx_bytes;
                }

                const uint64 data_bytes = static_cast<uint64>(m_size) * m_elem_size;
                if (data_bytes > 0) {
                    std::memcpy(out, m_data, data_bytes);
                    out += data_bytes;
                }
                return sizeof(uint32) + idx_bytes + data_bytes;
            }

            uint64 load_snapshot(const void* src) {
                const auto* in = static_cast<const uint8*>(src);
                std::memcpy(&m_size, in, sizeof(uint32));
                in += sizeof(uint32);

                std::memset(m_entity_to_index, 0xFF, static_cast<uint64>(m_max_entities) * sizeof(entity));

                const uint64 idx_bytes = static_cast<uint64>(m_size) * sizeof(entity);
                if (idx_bytes > 0) {
                    std::memcpy(m_index_to_entity, in, idx_bytes);
                    in += idx_bytes;
                    for (uint32 i = 0; i < m_size; ++i) {
                        m_entity_to_index[m_index_to_entity[i]] = i;
                    }
                }

                const uint64 data_bytes = static_cast<uint64>(m_size) * m_elem_size;
                if (data_bytes > 0) {
                    std::memcpy(m_data, in, data_bytes);
                    in += data_bytes;
                }
                return sizeof(uint32) + idx_bytes + data_bytes;
            }

            void clear() {
                m_size = 0;
                for (entity i = 0; i < m_max_entities; ++i) {
                    m_entity_to_index[i] = NULL_ENTITY;
                }
            }
        };

        struct context_slot {
            void* ptr = nullptr;
            uint64 size = 0;
            bool snapshottable = false;
        };

    }

    struct registry::impl {
        VoidArena* arena = nullptr;
        entity_manager entities;
        component_pool* pools[MAX_COMPONENTS] = {nullptr};
        context_slot contexts[MAX_CONTEXTS] = {};
        entity* destroy_queue = nullptr;
        uint8* destroy_pending = nullptr;
        uint32 destroy_count = 0;
        uint32 max_entities = 0;
    };

    void registry::init(const uint32 max_entities, arena* target_arena) {
        auto* void_arena = reinterpret_cast<VoidArena*>(target_arena);
        m_impl = arena_make<impl>(void_arena);
        SOUL_ASSERT(m_impl != nullptr);

        m_impl->arena = void_arena;
        m_impl->max_entities = max_entities;
        m_impl->entities.init(max_entities, void_arena);

        m_impl->destroy_queue = arena_make_array<entity>(max_entities, void_arena);
        m_impl->destroy_pending = arena_make_array<uint8>(max_entities, void_arena);
        SOUL_ASSERT(m_impl->destroy_queue != nullptr && m_impl->destroy_pending != nullptr);
        std::memset(m_impl->destroy_pending, 0, max_entities);
        m_impl->destroy_count = 0;
    }

    entity registry::create_entity() {
        return m_impl->entities.create_entity();
    }

    void registry::destroy_entity(const entity e) {
        if (!m_impl->entities.is_alive(e)) return;
        m_impl->destroy_pending[e] = 0;
        m_impl->entities.destroy_entity(e);
        for (auto* pool : m_impl->pools) {
            if (pool != nullptr) {
                pool->entity_destroyed(e);
            }
        }
    }

    void registry::queue_destroy(const entity e) {
        if (!m_impl->entities.is_alive(e) || m_impl->destroy_pending[e] != 0) return;
        m_impl->destroy_pending[e] = 1;
        m_impl->destroy_queue[m_impl->destroy_count++] = e;
    }

    bool registry::is_pending_destroy(const entity e) const {
        return e < m_impl->max_entities && m_impl->destroy_pending[e] != 0;
    }

    void registry::flush_destroyed() {
        const uint32 count = m_impl->destroy_count;
        for (uint32 i = 0; i < count; ++i) {
            const entity e = m_impl->destroy_queue[i];
            m_impl->destroy_pending[e] = 0;
            destroy_entity(e);
        }
        m_impl->destroy_count = 0;
    }

    void registry::clear_entities() {
        m_impl->entities.clear();
        for (auto* pool : m_impl->pools) {
            if (pool != nullptr) {
                pool->clear();
            }
        }
        m_impl->destroy_count = 0;
        std::memset(m_impl->destroy_pending, 0, m_impl->max_entities);
    }

    bool registry::is_alive(const entity e) const {
        return m_impl->entities.is_alive(e);
    }

    uint32 registry::get_alive_count() const {
        return m_impl->entities.get_alive_count();
    }

    void registry::register_component_raw(const component type, const uint64 elem_size, const uint32 elem_align) {
        SOUL_ASSERT(type < MAX_COMPONENTS);
        if (m_impl->pools[type] != nullptr) {
            if (m_impl->pools[type]->get_elem_size() != elem_size ||
                m_impl->pools[type]->get_elem_align() != elem_align) {
                SOUL_LOG_ERROR("[ECS] Component %" PRIu8 " layout changed on reload (pool: %" PRIu64 " B / align %" PRIu32
                               ", new: %" PRIu64 " B / align %" PRIu32 "). Reset world required.",
                               type, m_impl->pools[type]->get_elem_size(), m_impl->pools[type]->get_elem_align(),
                               elem_size, elem_align);
                }
            return;
        }

        auto* pool = arena_make<component_pool>(m_impl->arena);
        SOUL_ASSERT(pool != nullptr);
        pool->init(m_impl->max_entities, elem_size, elem_align, m_impl->arena);
        m_impl->pools[type] = pool;
    }

    void registry::add_component_raw(const entity e, const component type, const void* data) {
        SOUL_ASSERT(type < MAX_COMPONENTS && m_impl->pools[type] != nullptr);
        SOUL_ASSERT(m_impl->entities.is_alive(e));
        m_impl->pools[type]->insert_data(e, data);
        signature sig = m_impl->entities.get_signature(e);
        sig |= signature{1ULL} << type;
        m_impl->entities.set_signature(e, sig);
    }

    void registry::remove_component_raw(const entity e, const component type) {
        SOUL_ASSERT(type < MAX_COMPONENTS && m_impl->pools[type] != nullptr);
        SOUL_ASSERT(m_impl->entities.is_alive(e));
        m_impl->pools[type]->remove_data(e);
        signature sig = m_impl->entities.get_signature(e);
        sig &= ~(signature{1ULL} << type);
        m_impl->entities.set_signature(e, sig);
    }

    void* registry::get_component_raw(const entity e, const component type) {
        SOUL_ASSERT(type < MAX_COMPONENTS && m_impl->pools[type] != nullptr);
        return m_impl->pools[type]->get_data(e);
    }

    const void* registry::get_component_raw(const entity e, const component type) const {
        SOUL_ASSERT(type < MAX_COMPONENTS && m_impl->pools[type] != nullptr);
        return m_impl->pools[type]->get_data(e);
    }

    bool registry::has_component_raw(const entity e, const component type) const {
        if (type >= MAX_COMPONENTS || !m_impl->entities.is_alive(e)) return false;
        return (m_impl->entities.get_signature(e) & (signature{1ULL} << type)) != 0;
    }

    void registry::set_context_raw(const uint32 id, const void* data, const uint64 size, const uint32 align, const bool snapshottable) {
        SOUL_ASSERT(id < MAX_CONTEXTS);
        auto& slot = m_impl->contexts[id];
        if (slot.ptr == nullptr) {
            slot.ptr = void_arena_alloc(m_impl->arena, size, align);
            SOUL_ASSERT(slot.ptr != nullptr);
            slot.size = size;
        } else if (slot.size != size) {
            SOUL_LOG_ERROR("[ECS] Context %" PRIu32 " size changed on reload (slot: %" PRIu64 " B, new: %" PRIu64 " B).",
                           id, slot.size, size);
            return;
        }
        slot.snapshottable = snapshottable;
        std::memcpy(slot.ptr, data, size);
    }

    bool registry::has_context_raw(const uint32 id) const {
        return id < MAX_CONTEXTS && m_impl->contexts[id].ptr != nullptr;
    }

    void* registry::get_context_raw(const uint32 id) {
        SOUL_ASSERT(id < MAX_CONTEXTS && m_impl->contexts[id].ptr != nullptr);
        return m_impl->contexts[id].ptr;
    }

    const void* registry::get_context_raw(const uint32 id) const {
        SOUL_ASSERT(id < MAX_CONTEXTS && m_impl->contexts[id].ptr != nullptr);
        return m_impl->contexts[id].ptr;
    }

    const signature* registry::get_signatures_raw() const {
        return m_impl->entities.get_signatures();
    }

    uint32 registry::get_max_entities_raw() const {
        return m_impl->entities.get_max_entities();
    }

    uint64 registry::get_snapshot_size() const {
        uint64 total = m_impl->entities.get_snapshot_size();
        for (const auto* pool : m_impl->pools) {
            if (pool != nullptr) {
                total += pool->get_snapshot_size();
            }
        }
        for (const auto&[ptr, size, snapshottable] : m_impl->contexts) {
            if (ptr != nullptr && snapshottable) {
                total += size;
            }
        }
        return total;
    }

    uint64 registry::get_snapshot_schema() const {
        uint64 hash = 14695981039346656037ULL;
        const auto mix = [&hash](const uint64 v) {
            hash ^= v;
            hash *= 1099511628211ULL;
        };

        mix(m_impl->max_entities);
        for (component i = 0; i < MAX_COMPONENTS; ++i) {
            if (m_impl->pools[i] != nullptr) {
                mix(i + 1ULL);
                mix(m_impl->pools[i]->get_elem_size());
            }
        }
        for (uint32 i = 0; i < MAX_CONTEXTS; ++i) {
            if (const auto&[ptr, size, snapshottable] = m_impl->contexts[i]; ptr != nullptr && snapshottable) {
                mix(0x1000ULL + i);
                mix(size);
            }
        }
        return hash;
    }

    void registry::save_snapshot(void* dst) const {
        auto* out = static_cast<uint8*>(dst);
        m_impl->entities.save_snapshot(out);
        out += m_impl->entities.get_snapshot_size();

        for (const auto* pool : m_impl->pools) {
            if (pool != nullptr) {
                out += pool->save_snapshot(out);
            }
        }
        for (const auto&[ptr, size, snapshottable] : m_impl->contexts) {
            if (ptr != nullptr && snapshottable) {
                std::memcpy(out, ptr, size);
                out += size;
            }
        }
    }

    void registry::load_snapshot(const void* src) {
        const auto* in = static_cast<const uint8*>(src);
        m_impl->entities.load_snapshot(in);
        in += m_impl->entities.get_snapshot_size();

        for (auto* pool : m_impl->pools) {
            if (pool != nullptr) {
                in += pool->load_snapshot(in);
            }
        }
        for (auto&[ptr, size, snapshottable] : m_impl->contexts) {
            if (ptr != nullptr && snapshottable) {
                std::memcpy(ptr, in, size);
                in += size;
            }
        }
        m_impl->destroy_count = 0;
        std::memset(m_impl->destroy_pending, 0, m_impl->max_entities);
    }

}
