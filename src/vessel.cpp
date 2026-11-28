#include <cstdlib>
#include "void.h"
#include "soul.hpp"
#include "components.hpp"
#include "memory.hpp"
#include "asset.hpp"
#include "time.hpp"
#include "input.hpp"
#include "physics.hpp"
#include "scene.hpp"
#include "collision.hpp"
#include "camera.hpp"
#include "render.hpp"
#include "job.hpp"

namespace soul {

    namespace internal {
        void* arena_alloc(arena* target, const uint64 size, const uint32 alignment) {
            return void_arena_alloc(reinterpret_cast<VoidArena*>(target), size, alignment);
        }

        void log_push(const log_level level, const char* file, const int line, const char* fmt, ...) {
            char buffer[1024];
            va_list args;
            va_start(args, fmt);
            std::vsnprintf(buffer, sizeof(buffer), fmt, args);
            va_end(args);

            void_log_push(static_cast<VoidLogLevel>(level), file, line, "%s", buffer);
        }

        [[noreturn]] void assert_fail(const char* condition, const char* file, const int line) {
            void_log_push(VOID_LOG_FATAL, file, line, "Assertion failed: %s", condition);
            void_log_flush();
            std::abort();
        }
    }

    namespace {
        struct vessel_state {
            memory_arenas arenas;
            VoidWindow* window = nullptr;
            registry world;
            asset_manager assets;
            frame_timer timer;
        };
    }

    static vessel_state* s_state = nullptr;

    vessel::vessel(const int argc, char* argv[], config config) {
        for (int i = 1; i < argc; ++i) {
            if (std::strcmp(argv[i], "--width") == 0 && i + 1 < argc) {
                config.window_width = static_cast<uint32>(std::strtoul(argv[++i], nullptr, 10));
            } else if (std::strcmp(argv[i], "--height") == 0 && i + 1 < argc) {
                config.window_height = static_cast<uint32>(std::strtoul(argv[++i], nullptr, 10));
            } else if (std::strcmp(argv[i], "--memory") == 0 && i + 1 < argc) {
                config.memory_size = std::strtoull(argv[++i], nullptr, 10) * MiB;
            }
        }

        void_log_set_app_name(NAME);
        if (!void_init()) std::abort();

        VoidArena* root = void_memory_init(config.memory_size);
        if (root == nullptr) std::abort();

        constexpr uint64 header_margin = 4 * KiB;
        SOUL_ASSERT(config.memory_size > header_margin * 4);
        const uint64 usable = config.memory_size - header_margin;
        const uint64 frame_cap = config.frame_memory_size < usable / 8 ? config.frame_memory_size : usable / 8;
        const uint64 engine_cap = (usable - frame_cap) / 3;
        const uint64 level_cap = usable - frame_cap - engine_cap;

        VoidArena* engine_arena = void_arena_suballoc(root, "ENGINE", engine_cap);
        VoidArena* level_arena = void_arena_suballoc(root, "LEVEL",  level_cap);
        VoidArena* frame_arena = void_arena_suballoc(root, "FRAME",  frame_cap);
        SOUL_ASSERT(engine_arena != nullptr && level_arena != nullptr && frame_arena != nullptr);

        void_memory_set_default_arena(level_arena);

        s_state = arena_make<vessel_state>(engine_arena);
        SOUL_ASSERT(s_state != nullptr);
        s_state->arenas = {.root = root, .engine = engine_arena, .level = level_arena, .frame = frame_arena};

        if (config.grid_width == 0) {
            config.grid_width = static_cast<uint32>(config.world_width / config.cell_size) + 2;
        }
        if (config.grid_height == 0) {
            config.grid_height = static_cast<uint32>(config.world_height / config.cell_size) + 2;
        }

        s_state->world.init(config.max_entities, reinterpret_cast<arena *>(level_arena));
        s_state->assets.init(config.max_assets, engine_arena);
        scene::init(config.max_entities, config.grid_width, config.grid_height, config.cell_size, engine_arena);
        collision::init(config.max_entities, engine_arena);
        render::init(config.max_render_commands, engine_arena);
        job::init(config.max_jobs, engine_arena);

        s_state->window = void_window_create(
            config.title,
            VOID_WINDOWPOS_CENTERED,
            VOID_WINDOWPOS_CENTERED,
            config.window_width,
            config.window_height,
            static_cast<VoidWindowFlags>(config.win_flags),
            static_cast<VoidRenderFlags>(config.rnd_flags)
        );
        SOUL_ASSERT(s_state->window != nullptr);
        void_render_set_logical_size(
            s_state->window,
            static_cast<int>(config.logic_width),
            static_cast<int>(config.logic_height)
        );

        s_state->world.register_component<viewport>();
        s_state->world.register_component<transform>();
        s_state->world.register_component<text>();

        s_state->world.set_context<cfg::window>({
            .logic_width  = config.logic_width,
            .logic_height = config.logic_height
        });
        s_state->world.set_context<cfg::physics>({
            .world_width  = config.world_width,
            .world_height = config.world_height
        });

        const entity cam = s_state->world.create_entity();
        s_state->world.add_component(cam, viewport{ .ppu = config.ppu });
        s_state->world.add_component(cam, transform{});

        s_state->timer.init(config.target_fps, config.dt_smoothing, config.max_dt, config.fixed_dt);

        VOID_LOG_OK("SOUL initialized! (window: %" PRIu32 "x%" PRIu32 ", mem: %" PRIu64 " KiB)",
                    config.window_width, config.window_height, config.memory_size / KiB);
    }

    vessel::~vessel() {
        job::exit();
        if (s_state != nullptr) {
            s_state->assets.exit();
            VOID_LOG_INFO("SOUL exited.");
            void_log_flush();
            if (s_state->window != nullptr) {
                void_window_destroy(s_state->window);
                s_state->window = nullptr;
            }
            s_state = nullptr;
        }
        void_memory_exit();
        void_exit();
    }

    registry& vessel::get_world() {
        SOUL_ASSERT(s_state != nullptr);
        return s_state->world;
    }

    asset vessel::load_texture(const char* name) {
        SOUL_ASSERT(s_state != nullptr);
        return s_state->assets.load_texture(s_state->window, name);
    }

    void vessel::release_texture(const asset handle) {
        SOUL_ASSERT(s_state != nullptr);
        s_state->assets.release_texture(handle);
    }

    const window *vessel::get_window() {
        return s_state != nullptr ? reinterpret_cast<const window*>(s_state->window) : nullptr;
    }

    arena *vessel::get_level_arena() {
        return s_state != nullptr ? reinterpret_cast<arena*>(s_state->arenas.level) : nullptr;
    }

    arena *vessel::get_frame_arena() {
        return s_state != nullptr ? reinterpret_cast<arena*>(s_state->arenas.frame) : nullptr;
    }

    void vessel::print_memory() {
        void_memory_print();
    }

    void vessel::set_time_scale(const float scale) {
        SOUL_ASSERT(s_state != nullptr);
        s_state->timer.set_time_scale(scale);
    }

    void vessel::set_target_fps(const uint32 fps) {
        SOUL_ASSERT(s_state != nullptr);
        s_state->timer.set_target_fps(fps);
    }

    void vessel::run() const {
        SOUL_ASSERT(s_state != nullptr);
        s_state->timer.reset();

        while (void_window_is_running(s_state->window) && !void_window_should_close(s_state->window)) {
            const float dt = s_state->timer.tick();
            s_state->world.set_context<time_metrics>(s_state->timer.metrics());

            void_window_poll_events(s_state->window);

            if (void_window_should_close(s_state->window) || void_input_is_key_just_pressed(VOID_KEY_ESCAPE)) {
                void_window_close(s_state->window);
                break;
            }

            input::update(s_state->world);
            if (m_update != nullptr) {
                m_update(s_state->world, dt);
            }
            physics::update(s_state->world, dt);
            scene::update(s_state->world);
            collision::update(s_state->world, s_state->arenas.frame);
            camera::update(s_state->world);
            render::update(s_state->world, s_state->window, s_state->assets);

            void_log_flush();
            void_arena_reset(s_state->arenas.frame);
        }
    }

}