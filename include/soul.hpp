#ifndef SOUL_HPP
#define SOUL_HPP

#include "souldef.hpp"

#if defined(_WIN32) || defined(__CYGWIN__)
    #define SOUL_EXPORT __declspec(dllexport)
    #define SOUL_IMPORT __declspec(dllimport)
#elif defined(__GNUC__) && (__GNUC__ >= 4)
    #define SOUL_EXPORT __attribute__((visibility("default")))
    #define SOUL_IMPORT __attribute__((visibility("default")))
#else
    #define SOUL_EXPORT
    #define SOUL_IMPORT
#endif

#if defined(SOUL_STATIC)
    #define SOUL_API
#elif defined(SOUL_BUILD_DLL)
    #define SOUL_API SOUL_EXPORT
#else
    #define SOUL_API SOUL_IMPORT
#endif

namespace soul {

    class registry;

    namespace internal {
        SOUL_API void* arena_alloc(arena* target, uint64 size, uint32 alignment);
        SOUL_API void log_push(log_level level, const char* file, int line, const char* fmt, ...);
        [[noreturn]] SOUL_API void assert_fail(const char* condition, const char* file, int line);
    }

    struct engine_config {
        const char* title = "SOUL ENGINE";

        uint64 memory_size = 4 * MiB;
        uint64 frame_memory_size = 256 * KiB;

        uint32 window_width = 1280;
        uint32 window_height = 720;
        uint32 logic_width = 800;
        uint32 logic_height = 600;
        window_flags win_flags = window_flags::shown;
        render_flags rnd_flags = render_flags::accelerated | render_flags::present_vsync;

        float world_width = 12.5f;
        float world_height = 9.375f;
        float ppu = 64.0f;

        uint32 max_entities = 256;
        uint32 max_assets = 64;
        uint32 max_render_commands = 512;
        uint32 max_jobs = 64;

        uint32 grid_width = 0;
        uint32 grid_height = 0;
        float  cell_size = 2.0f;
    };

    using game_update_fn = void (*)(registry& world, float dt);

    class SOUL_API engine {
        game_update_fn m_game_update = nullptr;

    public:
        engine(int argc, char* argv[], engine_config config);
        ~engine();

        engine(const engine&) = delete;
        engine& operator=(const engine&) = delete;

        static registry& get_world();
        static asset load_texture(const char* name);
        static void release_texture(asset handle);
        static const window* get_window();
        static arena* get_level_arena();
        static arena* get_frame_arena();
        static void print_memory();

        void set_game_update(const game_update_fn func) { m_game_update = func; }
        void run() const;
    };

    inline engine init(const int argc, char* argv[], const engine_config& config = {}) {
        return {argc, argv, config};
    }

}

#define SOUL_LOG_DEBUG(...) ::soul::internal::log_push(::soul::log_level::debug, __FILE__, __LINE__, __VA_ARGS__)
#define SOUL_LOG_OK(...)    ::soul::internal::log_push(::soul::log_level::ok,    __FILE__, __LINE__, __VA_ARGS__)
#define SOUL_LOG_INFO(...)  ::soul::internal::log_push(::soul::log_level::info,  __FILE__, __LINE__, __VA_ARGS__)
#define SOUL_LOG_WARN(...)  ::soul::internal::log_push(::soul::log_level::warn,  __FILE__, __LINE__, __VA_ARGS__)
#define SOUL_LOG_ERROR(...) ::soul::internal::log_push(::soul::log_level::error, __FILE__, __LINE__, __VA_ARGS__)
#define SOUL_LOG_FATAL(...) ::soul::internal::log_push(::soul::log_level::fatal, __FILE__, __LINE__, __VA_ARGS__)

#ifdef NDEBUG
    #define SOUL_ASSERT(condition) ((void)0)
#else
    #define SOUL_ASSERT(condition) \
        do { \
            if (!(condition)) { \
                ::soul::internal::assert_fail(#condition, __FILE__, __LINE__); \
            } \
        } while (0)
#endif

#endif //SOUL_HPP