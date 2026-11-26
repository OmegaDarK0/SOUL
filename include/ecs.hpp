#ifndef SOUL_ECS_HPP
#define SOUL_ECS_HPP

#include <cstring>
#include <type_traits>
#include "soul.hpp"

namespace soul {

    namespace internal {
        SOUL_API component get_component_id_for_type(const char* type_name);
        SOUL_API uint32 get_context_id_for_type(const char* type_name);
    }

    template <typename T>
    component get_component_type() {
#if defined(_MSC_VER)
        static const component type = internal::get_component_id_for_type(__FUNCSIG__);
#else
        static const component type = internal::get_component_id_for_type(__PRETTY_FUNCTION__);
#endif
        return type;
    }

    template <typename T>
    uint32 get_context_type_id() {
#if defined(_MSC_VER)
        static const uint32 id = internal::get_context_id_for_type(__FUNCSIG__);
#else
        static const uint32 id = internal::get_context_id_for_type(__PRETTY_FUNCTION__);
#endif
        return id;
    }

    class SOUL_API entity_manager {
        entity* m_available_entities = nullptr;
        uint32 m_available_count = 0;
        signature* m_signatures = nullptr;
        uint8* m_alive = nullptr;
        uint32 m_alive_count = 0;
        entity m_max_entities = 0;

    public:
        void init(entity max_entities, arena* arena = nullptr);
        entity create_entity();
        void destroy_entity(entity e);

        void set_signature(entity e, signature sig) const;
        [[nodiscard]] signature get_signature(entity e) const;
        [[nodiscard]] const signature* get_signatures() const;
        [[nodiscard]] bool is_alive(entity e) const;
        [[nodiscard]] uint32 get_alive_count() const;
        [[nodiscard]] entity get_max_entities() const;

        [[nodiscard]] uint64 get_snapshot_size() const;
        void save_snapshot(void* dst) const;
        void load_snapshot(const void* src);
    };

    struct i_component_array {
        virtual ~i_component_array() = default;
        virtual void entity_destroyed(entity e) = 0;
        [[nodiscard]] virtual uint64 get_snapshot_size() const = 0;
        virtual void save_snapshot(void* dst) const = 0;
        virtual void load_snapshot(const void* src) = 0;
    };

    template <typename T>
    class component_array final : public i_component_array {
        static_assert(std::is_trivially_copyable_v<T>,
                      "SOUL ECS components must be trivially copyable PODs (DOD & Time Rewind).");

        T* m_components = nullptr;
        entity* m_entity_to_index = nullptr;
        entity* m_index_to_entity = nullptr;
        uint32 m_size = 0;
        entity m_max_entities = 0;

    public:
        void init(const entity max_entities, arena* arena = nullptr) {
            m_max_entities = max_entities;
            m_size         = 0;
            m_components = static_cast<T*>(
                internal::arena_alloc(arena, static_cast<uint64>(max_entities) * sizeof(T), static_cast<uint32>(alignof(T)))
            );
            m_entity_to_index = static_cast<entity*>(
                internal::arena_alloc(arena, static_cast<uint64>(max_entities) * sizeof(entity), static_cast<uint32>(alignof(entity)))
            );
            m_index_to_entity = static_cast<entity*>(
                internal::arena_alloc(arena, static_cast<uint64>(max_entities) * sizeof(entity), static_cast<uint32>(alignof(entity)))
            );
            SOUL_ASSERT(m_components != nullptr && m_entity_to_index != nullptr && m_index_to_entity != nullptr);
            for (entity i = 0; i < max_entities; ++i) {
                m_entity_to_index[i] = NULL_ENTITY;
            }
        }

        void insert_data(const entity e, const T& comp) {
            SOUL_ASSERT(e < m_max_entities);
            SOUL_ASSERT(m_entity_to_index[e] == NULL_ENTITY);
            const uint32 new_index = m_size;
            m_entity_to_index[e] = new_index;
            m_index_to_entity[new_index] = e;
            m_components[new_index] = comp;
            m_size++;
        }

        void remove_data(const entity e) {
            SOUL_ASSERT(e < m_max_entities);
            SOUL_ASSERT(m_entity_to_index[e] != NULL_ENTITY);
            const uint32 removed_index = m_entity_to_index[e];
            const uint32 last_index = m_size - 1;
            m_components[removed_index] = m_components[last_index];
            const entity last_entity = m_index_to_entity[last_index];
            m_entity_to_index[last_entity] = removed_index;
            m_index_to_entity[removed_index] = last_entity;
            m_entity_to_index[e] = NULL_ENTITY;
            m_size--;
        }

        [[nodiscard]] T& get_data(const entity e) {
            SOUL_ASSERT(e < m_max_entities);
            SOUL_ASSERT(m_entity_to_index[e] != NULL_ENTITY);
            return m_components[m_entity_to_index[e]];
        }

        [[nodiscard]] const T& get_data(const entity e) const {
            SOUL_ASSERT(e < m_max_entities);
            SOUL_ASSERT(m_entity_to_index[e] != NULL_ENTITY);
            return m_components[m_entity_to_index[e]];
        }

        void entity_destroyed(const entity e) override {
            if (e < m_max_entities && m_entity_to_index[e] != NULL_ENTITY) {
                remove_data(e);
            }
        }

        [[nodiscard]] uint64 get_snapshot_size() const override {
            return sizeof(uint32)
                 + static_cast<uint64>(m_max_entities) * sizeof(entity)
                 + static_cast<uint64>(m_max_entities) * sizeof(entity)
                 + static_cast<uint64>(m_max_entities) * sizeof(T);
        }

        void save_snapshot(void* dst) const override {
            auto* out = static_cast<uint8*>(dst);
            std::memcpy(out, &m_size, sizeof(uint32));
            out += sizeof(uint32);

            const uint64 map_bytes = static_cast<uint64>(m_max_entities) * sizeof(entity);
            std::memcpy(out, m_entity_to_index, map_bytes);
            out += map_bytes;

            if (const uint64 active_idx_bytes = static_cast<uint64>(m_size) * sizeof(entity); active_idx_bytes > 0) {
                std::memcpy(out, m_index_to_entity, active_idx_bytes);
            }
            out += map_bytes;

            if (const uint64 active_data_bytes = static_cast<uint64>(m_size) * sizeof(T); active_data_bytes > 0) {
                std::memcpy(out, m_components, active_data_bytes);
            }
        }

        void load_snapshot(const void* src) override {
            const auto* in = static_cast<const uint8*>(src);
            std::memcpy(&m_size, in, sizeof(uint32));
            in += sizeof(uint32);

            const uint64 map_bytes = static_cast<uint64>(m_max_entities) * sizeof(entity);
            std::memcpy(m_entity_to_index, in, map_bytes);
            in += map_bytes;

            if (const uint64 active_idx_bytes = static_cast<uint64>(m_size) * sizeof(entity); active_idx_bytes > 0) {
                std::memcpy(m_index_to_entity, in, active_idx_bytes);
            }
            in += map_bytes;

            if (const uint64 active_data_bytes = static_cast<uint64>(m_size) * sizeof(T); active_data_bytes > 0) {
                std::memcpy(m_components, in, active_data_bytes);
            }
        }
    };

    class SOUL_API registry {
        struct context_slot {
            void* ptr  = nullptr;
            uint64 size = 0;
            bool snapshottable = false;
        };

        arena* m_arena = nullptr;
        entity_manager m_entity_manager;
        i_component_array* m_component_arrays[MAX_COMPONENTS] = {nullptr};
        context_slot m_contexts[MAX_CONTEXTS] = {};
        uint32 m_max_entities = 0;

        template <typename T>
        component_array<T>* get_component_array() {
            const component type = get_component_type<T>();
            SOUL_ASSERT(type < MAX_COMPONENTS);
            SOUL_ASSERT(m_component_arrays[type] != nullptr);
            return static_cast<component_array<T>*>(m_component_arrays[type]);
        }

        template <typename T>
        const component_array<T>* get_component_array() const {
            const component type = get_component_type<T>();
            SOUL_ASSERT(type < MAX_COMPONENTS);
            SOUL_ASSERT(m_component_arrays[type] != nullptr);
            return static_cast<const component_array<T>*>(m_component_arrays[type]);
        }

    public:
        void init(uint32 max_entities, arena* arena = nullptr);

        entity create_entity();
        void destroy_entity(entity e);
        [[nodiscard]] bool is_alive(entity e) const;
        [[nodiscard]] uint32 get_alive_count() const;

        template <typename T>
        void set_context(const T& data, const bool snapshottable = false) {
            static_assert(std::is_trivially_copyable_v<T>,
                          "SOUL registry contexts must be trivially copyable.");
            const uint32 id = get_context_type_id<T>();
            SOUL_ASSERT(id < MAX_CONTEXTS);
            if (m_contexts[id].ptr == nullptr) {
                m_contexts[id].ptr = internal::arena_alloc(m_arena, sizeof(T), static_cast<uint32>(alignof(T)));
                SOUL_ASSERT(m_contexts[id].ptr != nullptr);
                m_contexts[id].size = sizeof(T);
            }
            m_contexts[id].snapshottable = snapshottable;
            *static_cast<T*>(m_contexts[id].ptr) = data;
        }

        template <typename T>
        [[nodiscard]] bool has_context() const {
            const uint32 id = get_context_type_id<T>();
            return id < MAX_CONTEXTS && m_contexts[id].ptr != nullptr;
        }

        template <typename T>
        [[nodiscard]] T& get_context() {
            const uint32 id = get_context_type_id<T>();
            SOUL_ASSERT(id < MAX_CONTEXTS);
            SOUL_ASSERT(m_contexts[id].ptr != nullptr);
            return *static_cast<T*>(m_contexts[id].ptr);
        }

        template <typename T>
        [[nodiscard]] const T& get_context() const {
            const uint32 id = get_context_type_id<T>();
            SOUL_ASSERT(id < MAX_CONTEXTS);
            SOUL_ASSERT(m_contexts[id].ptr != nullptr);
            return *static_cast<const T*>(m_contexts[id].ptr);
        }

        template <typename T>
        void register_component() {
            const component type = get_component_type<T>();
            SOUL_ASSERT(type < MAX_COMPONENTS);
            if (m_component_arrays[type] != nullptr) return;
            auto* ptr = static_cast<component_array<T>*>(
                internal::arena_alloc(m_arena, sizeof(component_array<T>), static_cast<uint32>(alignof(component_array<T>)))
            );
            SOUL_ASSERT(ptr != nullptr);
            new (ptr) component_array<T>();
            ptr->init(m_max_entities, m_arena);
            m_component_arrays[type] = ptr;
        }

        template <typename T>
        void add_component(const entity e, const T& comp) {
            SOUL_ASSERT(m_entity_manager.is_alive(e));
            get_component_array<T>()->insert_data(e, comp);
            signature sig = m_entity_manager.get_signature(e);
            sig |= (signature{1ULL} << get_component_type<T>());
            m_entity_manager.set_signature(e, sig);
        }

        template <typename T>
        void remove_component(const entity e) {
            SOUL_ASSERT(m_entity_manager.is_alive(e));
            get_component_array<T>()->remove_data(e);
            signature sig = m_entity_manager.get_signature(e);
            sig &= ~(signature{1ULL} << get_component_type<T>());
            m_entity_manager.set_signature(e, sig);
        }

        template <typename T>
        [[nodiscard]] T& get_component(const entity e) {
            return get_component_array<T>()->get_data(e);
        }

        template <typename T>
        [[nodiscard]] const T& get_component(const entity e) const {
            return get_component_array<T>()->get_data(e);
        }

        template <typename T>
        [[nodiscard]] bool has_component(const entity e) const {
            if (!m_entity_manager.is_alive(e)) return false;
            const signature sig = m_entity_manager.get_signature(e);
            return (sig & (signature{1ULL} << get_component_type<T>())) != 0;
        }

        [[nodiscard]] uint64 get_snapshot_size() const;
        void save_snapshot(void* dst) const;
        void load_snapshot(const void* src);

        template <typename...>
        class view {
            const signature* m_signatures;
            uint32 m_max_entities;
            signature m_mask;

        public:
            view(const signature* sigs, const uint32 max_e, const signature mask)
                : m_signatures(sigs), m_max_entities(max_e), m_mask(mask) {}

            struct iterator {
                const signature* signatures;
                uint32 max_entities;
                signature mask;
                entity current;

                iterator(const signature* sigs, const uint32 max_e, const signature m, const entity start)
                    : signatures(sigs), max_entities(max_e), mask(m), current(start) {
                    while (current < max_entities && (signatures[current] & mask) != mask) current++;
                }

                entity operator*() const { return current; }
                iterator& operator++() {
                    current++;
                    while (current < max_entities && (signatures[current] & mask) != mask) current++;
                    return *this;
                }
                bool operator!=(const iterator& other) const { return current != other.current; }
            };

            iterator begin() const { return iterator(m_signatures, m_max_entities, m_mask, 0); }
            iterator end() const { return iterator(m_signatures, m_max_entities, m_mask, m_max_entities); }
        };

        template <typename... ComponentTypes>
        [[nodiscard]] view<ComponentTypes...> get_view() const {
            signature mask = 0;
            ((mask |= signature{1ULL} << get_component_type<ComponentTypes>()), ...);
            SOUL_ASSERT(mask != 0);
            return view<ComponentTypes...>(m_entity_manager.get_signatures(), m_entity_manager.get_max_entities(), mask);
        }
    };

}

#endif //SOUL_ECS_HPP