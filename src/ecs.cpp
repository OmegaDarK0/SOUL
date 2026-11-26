#include <cstring>
#include "void.h"
#include "ecs.hpp"
#include "memory.hpp"

namespace soul {

    namespace internal {
        component get_component_id_for_type(const char* type_name) {
            static const char* registered_names[MAX_COMPONENTS] = {nullptr};
            static component next_id = 0;

            for (component i = 0; i < next_id; ++i) {
                if (std::strcmp(registered_names[i], type_name) == 0) {
                    return i;
                }
            }
            SOUL_ASSERT(next_id < MAX_COMPONENTS);
            registered_names[next_id] = type_name;
            return next_id++;
        }

        uint32 get_context_id_for_type(const char* type_name) {
            static const char* registered_names[MAX_CONTEXTS] = {nullptr};
            static uint32 next_id = 0;

            for (uint32 i = 0; i < next_id; ++i) {
                if (std::strcmp(registered_names[i], type_name) == 0) {
                    return i;
                }
            }
            SOUL_ASSERT(next_id < MAX_CONTEXTS);
            registered_names[next_id] = type_name;
            return next_id++;
        }
    }

    void entity_manager::init(const entity max_entities, arena* arena) {
        m_max_entities = max_entities;
        m_available_count = max_entities;
        m_alive_count = 0;
        m_signatures = arena_make_array<signature>(max_entities, reinterpret_cast<VoidArena*>(arena));
        m_available_entities = arena_make_array<entity>(max_entities, reinterpret_cast<VoidArena*>(arena));
        m_alive = arena_make_array<uint8>(max_entities, reinterpret_cast<VoidArena*>(arena));
        SOUL_ASSERT(m_signatures != nullptr && m_available_entities != nullptr && m_alive != nullptr);

        for (entity i = 0; i < max_entities; ++i) {
            m_signatures[i] = 0;
            m_alive[i] = 0;
            m_available_entities[i] = max_entities - 1 - i;
        }
    }

    entity entity_manager::create_entity() {
        SOUL_ASSERT(m_available_count > 0);
        m_available_count--;
        const entity e = m_available_entities[m_available_count];
        m_alive[e] = 1;
        m_signatures[e] = 0;
        m_alive_count++;
        return e;
    }

    void entity_manager::destroy_entity(const entity e) {
        SOUL_ASSERT(e < m_max_entities);
        SOUL_ASSERT(m_alive[e] != 0);
        m_alive[e] = 0;
        m_signatures[e] = 0;
        m_available_entities[m_available_count] = e;
        m_available_count++;
        m_alive_count--;
    }

    void entity_manager::set_signature(const entity e, const signature sig) const {
        SOUL_ASSERT(e < m_max_entities);
        SOUL_ASSERT(m_alive[e] != 0);
        m_signatures[e] = sig;
    }

    signature entity_manager::get_signature(const entity e) const {
        SOUL_ASSERT(e < m_max_entities);
        return m_signatures[e];
    }

    const signature* entity_manager::get_signatures() const {
        return m_signatures;
    }

    bool entity_manager::is_alive(const entity e) const {
        return e < m_max_entities && m_alive[e] != 0;
    }

    uint32 entity_manager::get_alive_count() const {
        return m_alive_count;
    }

    entity entity_manager::get_max_entities() const {
        return m_max_entities;
    }

    uint64 entity_manager::get_snapshot_size() const {
        return sizeof(uint32) * 2
             + static_cast<uint64>(m_max_entities) * sizeof(entity)
             + static_cast<uint64>(m_max_entities) * sizeof(signature)
             + static_cast<uint64>(m_max_entities) * sizeof(uint8);
    }

    void entity_manager::save_snapshot(void* dst) const {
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

    void entity_manager::load_snapshot(const void* src) {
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

    void registry::init(const uint32 max_entities, arena* arena) {
        m_arena = arena;
        m_max_entities = max_entities;
        m_entity_manager.init(max_entities, arena);

        for (auto& arr : m_component_arrays) {
            arr = nullptr;
        }
        for (auto& ctx : m_contexts) {
            ctx = {};
        }
    }

    entity registry::create_entity() {
        return m_entity_manager.create_entity();
    }

    void registry::destroy_entity(const entity e) {
        if (!m_entity_manager.is_alive(e)) return;
        m_entity_manager.destroy_entity(e);
        for (auto* arr : m_component_arrays) {
            if (arr != nullptr) {
                arr->entity_destroyed(e);
            }
        }
    }

    bool registry::is_alive(const entity e) const {
        return m_entity_manager.is_alive(e);
    }

    uint32 registry::get_alive_count() const {
        return m_entity_manager.get_alive_count();
    }

    uint64 registry::get_snapshot_size() const {
        uint64 total = m_entity_manager.get_snapshot_size();
        for (const auto* arr : m_component_arrays) {
            if (arr != nullptr) {
                total += arr->get_snapshot_size();
            }
        }
        for (const auto&[ptr, size, snapshottable] : m_contexts) {
            if (ptr != nullptr && snapshottable) {
                total += size;
            }
        }
        return total;
    }

    void registry::save_snapshot(void* dst) const {
        auto* out = static_cast<uint8*>(dst);
        m_entity_manager.save_snapshot(out);
        out += m_entity_manager.get_snapshot_size();

        for (const auto* arr : m_component_arrays) {
            if (arr != nullptr) {
                arr->save_snapshot(out);
                out += arr->get_snapshot_size();
            }
        }
        for (const auto&[ptr, size, snapshottable] : m_contexts) {
            if (ptr != nullptr && snapshottable) {
                std::memcpy(out, ptr, size);
                out += size;
            }
        }
    }

    void registry::load_snapshot(const void* src) {
        const auto* in = static_cast<const uint8*>(src);
        m_entity_manager.load_snapshot(in);
        in += m_entity_manager.get_snapshot_size();

        for (auto* arr : m_component_arrays) {
            if (arr != nullptr) {
                arr->load_snapshot(in);
                in += arr->get_snapshot_size();
            }
        }
        for (auto&[ptr, size, snapshottable] : m_contexts) {
            if (ptr != nullptr && snapshottable) {
                std::memcpy(ptr, in, size);
                in += size;
            }
        }
    }

}