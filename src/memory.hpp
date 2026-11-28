#ifndef SOUL_MEMORY_HPP
#define SOUL_MEMORY_HPP

#include <new>
#include <utility>

namespace soul {

    struct memory_arenas {
        VoidArena* root = nullptr;
        VoidArena* engine = nullptr;
        VoidArena* world = nullptr;
        VoidArena* stage = nullptr;
        VoidArena* frame = nullptr;
    };

    struct arena_scope {
        VoidArena* arena;
        VoidScope scope;

        explicit arena_scope(VoidArena* target_arena)
            : arena(target_arena), scope(void_arena_push(target_arena)) {}

        ~arena_scope() {
            void_arena_pop(arena, scope);
        }

        arena_scope(const arena_scope&) = delete;
        arena_scope& operator=(const arena_scope&) = delete;
    };

    template <typename T, typename... Args>
    [[nodiscard]] T* arena_make(VoidArena* arena, Args&&... args) {
        void* ptr = void_arena_alloc(arena, sizeof(T), static_cast<uint32>(alignof(T)));
        if (ptr == nullptr) return nullptr;
        return new (ptr) T(std::forward<Args>(args)...);
    }

    template <typename T>
    [[nodiscard]] T* arena_make_array(const std::size_t count, VoidArena* arena = nullptr) {
        if (count == 0) return nullptr;
        void* ptr = void_arena_alloc(arena, static_cast<uint64>(count) * sizeof(T), static_cast<uint32>(alignof(T)));
        if (ptr == nullptr) return nullptr;
        auto* arr = static_cast<T*>(ptr);
        if constexpr (!std::is_trivially_default_constructible_v<T>) {
            for (std::size_t i = 0; i < count; ++i) {
                new (&arr[i]) T();
            }
        }
        return arr;
    }

}

#endif //SOUL_MEMORY_HPP