#include <cstdlib>
#include "void.h"
#include "soul.hpp"
#include "components.hpp"

// Core & Memory
#include "memory.hpp"
#include "job.hpp"
#include "time.hpp"
#include "module.hpp"

// State & Persistence
#include "rewind.hpp"
#include "persistence.hpp"

// Simulation & Scene
#include "input.hpp"
#include "physics.hpp"
#include "hierarchy.hpp"
#include "scene.hpp"
#include "collision.hpp"
#include "camera.hpp"

// Assets, Rendering, Audio & DevTools
#include "asset.hpp"
#include "animation.hpp"
#include "render.hpp"
#include "audio.hpp"
#include "debug.hpp"
#include "console.hpp"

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
            void_log_push(static_cast<VoidLogLevel>(log_level::fatal), file, line, "Assertion failed: %s", condition);
            void_log_flush();
            std::abort();
        }
    }

    namespace {
        struct state {
            config cfg;
            memory_arenas arenas;
            VoidWindow* window = nullptr;
            registry world;
            asset_manager assets;
            frame_timer timer;
            event_bus events;
            timeline_log timeline;
            uint64 sim_tick = 0;
            bool rewinding = false;
            float rewind_speed = 1.0f;
            float rewind_accum = 0.0f;
        };

        void spawn_default_camera(state& st) {
            const entity cam = st.world.create_entity();
            st.world.add_component(cam, viewport{ .ppu = st.cfg.ppu });
            st.world.add_component(cam, transform{});
            st.world.add_component(cam, listener{});
        }

        void setup_default_world(state& st) {
            // Spatial & Hierarchy
            st.world.register_component<viewport>();
            st.world.register_component<transform>();
            st.world.register_component<local>();
            st.world.register_component<relationship>();
            st.world.register_component<velocity>();

            // Physics & Collisions
            st.world.register_component<collider>();
            st.world.register_component<body>();
            st.world.register_component<trigger>();

            // Rendering & Animation
            st.world.register_component<sprite>();
            st.world.register_component<ui>();
            st.world.register_component<hidden>();
            st.world.register_component<cursor>();
            st.world.register_component<region>();
            st.world.register_component<material>();
            st.world.register_component<parallax>();
            st.world.register_component<canvas>();
            st.world.register_component<animator>();
            st.world.register_component<text>();

            // Audio
            st.world.register_component<listener>();
            st.world.register_component<emitter>();

            // Engine Contexts
            st.world.set_context<cfg::window>({
                .logic_width  = st.cfg.logic_width,
                .logic_height = st.cfg.logic_height
            });
            st.world.set_context<cfg::physics>({
                .world_width  = st.cfg.world_width,
                .world_height = st.cfg.world_height
            });
            st.world.set_context<hid::mouse>({});
            st.world.set_context<hid::gamepads>({});
            st.world.set_context<hid::text>({});
            st.world.set_context<time_metrics>(st.timer.metrics());

            const uint64 seed = st.cfg.random_seed != 0 ? st.cfg.random_seed : void_get_random_seed();
            st.world.set_context<rng>(random::seed(seed), true);

            spawn_default_camera(st);
            audio::bind_events(st.events);
        }

        void finish_state_load(state& st, const uint64 restored_tick) {
            rewind::clear();
            st.rewinding = false;
            st.rewind_accum = 0.0f;
            st.sim_tick = restored_tick;
            st.timer.set_tick(restored_tick);
            st.timer.reset_accumulator();
            st.world.set_context<time_metrics>(st.timer.metrics());
            audio::reset_emitter_channels(st.world);
        }
    }

    static state* s_state = nullptr;

    // ========================================================================
    // 1. LIFECYCLE & WORLD
    // ========================================================================

    vessel::vessel(const int argc, char* argv[], config config) {
        static char s_title_buf[64] = {};

        auto set_win_flag = [&config](const window_flags flag, const bool enabled) {
            const auto cur = static_cast<uint32>(config.win_flags);
            const auto bit = static_cast<uint32>(flag);
            config.win_flags = static_cast<window_flags>(enabled ? (cur | bit) : (cur & ~bit));
        };
        auto set_rnd_flag = [&config](const render_flags flag, const bool enabled) {
            const auto cur = static_cast<uint32>(config.rnd_flags);
            const auto bit = static_cast<uint32>(flag);
            config.rnd_flags = static_cast<render_flags>(enabled ? (cur | bit) : (cur & ~bit));
        };

        const char* cfg_path = config.config_file;
        for (int i = 1; i < argc; ++i) {
            if (std::strcmp(argv[i], "--config") == 0 && i + 1 < argc) {
                cfg_path = argv[++i];
            }
        }

        if (config_store ini{}; cfg_path != nullptr && persistence::load_config_boot(cfg_path, ini)) {
            if (kv::has_key(ini, "title")) {
                std::strncpy(s_title_buf, kv::get_string(ini, "title", config.title), sizeof(s_title_buf) - 1);
                s_title_buf[sizeof(s_title_buf) - 1] = '\0';
                config.title = s_title_buf;
            }
            if (kv::has_key(ini, "window_width"))     config.window_width = static_cast<uint32>(kv::get_int(ini, "window_width", config.window_width));
            if (kv::has_key(ini, "window_height"))    config.window_height = static_cast<uint32>(kv::get_int(ini, "window_height", config.window_height));
            if (kv::has_key(ini, "logic_width"))      config.logic_width = static_cast<uint32>(kv::get_int(ini, "logic_width", config.logic_width));
            if (kv::has_key(ini, "logic_height"))     config.logic_height = static_cast<uint32>(kv::get_int(ini, "logic_height", config.logic_height));
            if (kv::has_key(ini, "fullscreen"))       set_win_flag(window_flags::fullscreen, kv::get_bool(ini, "fullscreen"));
            if (kv::has_key(ini, "borderless"))       set_win_flag(window_flags::borderless, kv::get_bool(ini, "borderless"));
            if (kv::has_key(ini, "resizable"))        set_win_flag(window_flags::resizable, kv::get_bool(ini, "resizable"));
            if (kv::has_key(ini, "vsync"))            set_rnd_flag(render_flags::present_vsync, kv::get_bool(ini, "vsync"));

            if (kv::has_key(ini, "memory_mb"))        config.memory_size = static_cast<uint64>(kv::get_int(ini, "memory_mb", 8)) * MiB;
            if (kv::has_key(ini, "rewind_mb"))        config.rewind_buffer_size = static_cast<uint64>(kv::get_int(ini, "rewind_mb", 0)) * MiB;
            if (kv::has_key(ini, "target_fps"))       config.target_fps = static_cast<uint32>(kv::get_int(ini, "target_fps", config.target_fps));
            if (kv::has_key(ini, "seed"))             config.random_seed = static_cast<uint64>(kv::get_int(ini, "seed", 0));
            if (kv::has_key(ini, "time_scale"))       config.time_scale = kv::get_float(ini, "time_scale", config.time_scale);
            if (kv::has_key(ini, "rewind_speed"))     config.rewind_speed = kv::get_float(ini, "rewind_speed", config.rewind_speed);

            if (kv::has_key(ini, "master_volume"))    config.master_volume = kv::get_float(ini, "master_volume", config.master_volume);
            if (kv::has_key(ini, "music_volume"))     config.music_volume = kv::get_float(ini, "music_volume", config.music_volume);
            if (kv::has_key(ini, "gamepad_deadzone")) config.gamepad_deadzone = kv::get_float(ini, "gamepad_deadzone", config.gamepad_deadzone);

            if (kv::has_key(ini, "debug_overlay"))    config.debug_overlay = kv::get_bool(ini, "debug_overlay", config.debug_overlay);
            if (kv::has_key(ini, "console"))          config.enable_terminal_console = kv::get_bool(ini, "console", config.enable_terminal_console);
        }

        for (int i = 1; i < argc; ++i) {
            if (std::strcmp(argv[i], "--title") == 0 && i + 1 < argc) {
                std::strncpy(s_title_buf, argv[++i], sizeof(s_title_buf) - 1);
                s_title_buf[sizeof(s_title_buf) - 1] = '\0';
                config.title = s_title_buf;
            } else if (std::strcmp(argv[i], "--width") == 0 && i + 1 < argc) {
                config.window_width = static_cast<uint32>(std::strtoul(argv[++i], nullptr, 10));
            } else if (std::strcmp(argv[i], "--height") == 0 && i + 1 < argc) {
                config.window_height = static_cast<uint32>(std::strtoul(argv[++i], nullptr, 10));
            } else if (std::strcmp(argv[i], "--fullscreen") == 0) {
                set_win_flag(window_flags::fullscreen, true);
            } else if (std::strcmp(argv[i], "--windowed") == 0) {
                set_win_flag(window_flags::fullscreen, false);
            } else if (std::strcmp(argv[i], "--borderless") == 0) {
                set_win_flag(window_flags::borderless, true);
            } else if (std::strcmp(argv[i], "--vsync") == 0 && i + 1 < argc) {
                set_rnd_flag(render_flags::present_vsync, std::atoi(argv[++i]) != 0);
            } else if (std::strcmp(argv[i], "--memory") == 0 && i + 1 < argc) {
                config.memory_size = std::strtoull(argv[++i], nullptr, 10) * MiB;
            } else if (std::strcmp(argv[i], "--rewind") == 0 && i + 1 < argc) {
                config.rewind_buffer_size = std::strtoull(argv[++i], nullptr, 10) * MiB;
            } else if (std::strcmp(argv[i], "--fps") == 0 && i + 1 < argc) {
                config.target_fps = static_cast<uint32>(std::strtoul(argv[++i], nullptr, 10));
            } else if (std::strcmp(argv[i], "--seed") == 0 && i + 1 < argc) {
                config.random_seed = std::strtoull(argv[++i], nullptr, 10);
            } else if (std::strcmp(argv[i], "--volume") == 0 && i + 1 < argc) {
                config.master_volume = std::strtof(argv[++i], nullptr);
            } else if (std::strcmp(argv[i], "--music-volume") == 0 && i + 1 < argc) {
                config.music_volume = std::strtof(argv[++i], nullptr);
            } else if (std::strcmp(argv[i], "--deadzone") == 0 && i + 1 < argc) {
                config.gamepad_deadzone = std::strtof(argv[++i], nullptr);
            } else if (std::strcmp(argv[i], "--debug") == 0 && i + 1 < argc) {
                config.debug_overlay = std::atoi(argv[++i]) != 0;
            } else if (std::strcmp(argv[i], "--console") == 0) {
                config.enable_terminal_console = true;
            } else if (std::strcmp(argv[i], "--no-console") == 0) {
                config.enable_terminal_console = false;
            }
        }

        void_log_set_app_name(NAME);
        if (!void_init()) std::abort();

        VoidArena* root = void_memory_init(config.memory_size);
        if (root == nullptr) std::abort();

        constexpr uint64 header_margin = 4 * KiB;
        SOUL_ASSERT(config.memory_size > header_margin * 8);
        const uint64 usable = config.memory_size - header_margin;
        const uint64 frame_cap = config.frame_memory_size < usable / 8 ? config.frame_memory_size : usable / 8;
        const uint64 rewind_cap = config.rewind_buffer_size;
        const uint64 slots_cap = static_cast<uint64>(config.save_state_slots) * config.save_state_slot_size;
        SOUL_ASSERT(frame_cap + rewind_cap + slots_cap < usable);
        const uint64 remaining = usable - frame_cap - rewind_cap - slots_cap;

        const uint64 engine_cap = config.engine_memory_size > 0 ? config.engine_memory_size : remaining * 25 / 100;
        const uint64 world_cap = config.world_memory_size > 0 ? config.world_memory_size : remaining * 45 / 100;
        const uint64 stage_cap = config.stage_memory_size > 0 ? config.stage_memory_size : remaining * 20 / 100;
        SOUL_ASSERT(engine_cap + world_cap + stage_cap <= remaining);

        VoidArena* engine_arena = void_arena_suballoc(root, "ENGINE", engine_cap);
        VoidArena* world_arena  = void_arena_suballoc(root, "WORLD",  world_cap);
        VoidArena* stage_arena  = void_arena_suballoc(root, "STAGE",  stage_cap);
        VoidArena* frame_arena  = void_arena_suballoc(root, "FRAME",  frame_cap);
        SOUL_ASSERT(engine_arena != nullptr && world_arena != nullptr && stage_arena != nullptr && frame_arena != nullptr);

        void_memory_set_default_arena(engine_arena);

        s_state = arena_make<state>(engine_arena);
        SOUL_ASSERT(s_state != nullptr);
        s_state->cfg = config;
        s_state->arenas = {
            .root = root,
            .engine = engine_arena,
            .world = world_arena,
            .stage = stage_arena,
            .frame = frame_arena
        };

        if (s_state->cfg.grid_width == 0) {
            s_state->cfg.grid_width = static_cast<uint32>(s_state->cfg.world_width / s_state->cfg.cell_size) + 2;
        }
        if (s_state->cfg.grid_height == 0) {
            s_state->cfg.grid_height = static_cast<uint32>(s_state->cfg.world_height / s_state->cfg.cell_size) + 2;
        }
        if (s_state->cfg.rewind_snapshot_interval == 0) {
            s_state->cfg.rewind_snapshot_interval = 1;
        }

        // Subsystems initialization (ordered by dependency)
        job::init(s_state->cfg.max_jobs, engine_arena);
        s_state->events.init(s_state->cfg.max_events, reinterpret_cast<arena*>(engine_arena));
        s_state->timeline.init(s_state->cfg.max_timeline_records, &s_state->sim_tick, reinterpret_cast<arena*>(engine_arena));
        rewind::init(rewind_cap, root);
        rewind::init_save_slots(s_state->cfg.save_state_slots, s_state->cfg.save_state_slot_size, root);

        input::init(s_state->cfg.gamepad_deadzone);
        scene::init(s_state->cfg.max_entities, s_state->cfg.grid_width, s_state->cfg.grid_height, s_state->cfg.cell_size, engine_arena);
        collision::init(s_state->cfg.max_entities, engine_arena);
        s_state->assets.init(s_state->cfg.max_assets, engine_arena);
        render::init(s_state->cfg.max_render_commands, engine_arena);
        audio::init(s_state->cfg.max_audio_queue, engine_arena);

        s_state->window = void_window_create(
            s_state->cfg.title,
            VOID_WINDOWPOS_CENTERED,
            VOID_WINDOWPOS_CENTERED,
            s_state->cfg.window_width,
            s_state->cfg.window_height,
            static_cast<VoidWindowFlags>(s_state->cfg.win_flags),
            static_cast<VoidRenderFlags>(s_state->cfg.rnd_flags)
        );
        SOUL_ASSERT(s_state->window != nullptr);
        void_input_stop_text();
        void_render_set_logical_size(
            s_state->window,
            static_cast<int>(s_state->cfg.logic_width),
            static_cast<int>(s_state->cfg.logic_height)
        );

        s_state->timer.init(s_state->cfg.target_fps, s_state->cfg.dt_smoothing, s_state->cfg.max_dt, s_state->cfg.fixed_dt);
        s_state->timer.set_time_scale(s_state->cfg.time_scale);
        s_state->rewind_speed = s_state->cfg.rewind_speed > 0.0f ? s_state->cfg.rewind_speed : 1.0f;

        s_state->world.init(s_state->cfg.max_entities, reinterpret_cast<arena*>(world_arena));
        setup_default_world(*s_state);

        audio::set_master_volume(s_state->cfg.master_volume);
        audio::set_music_volume(s_state->cfg.music_volume);
        debug::set_enabled(s_state->cfg.debug_overlay);
        modules::init();
        console::init(s_state->cfg.enable_terminal_console);

        SOUL_LOG_OK("SOUL initialized! (window: %" PRIu32 "x%" PRIu32 ", mem: %" PRIu64 " KiB)",
                    s_state->cfg.window_width, s_state->cfg.window_height, s_state->cfg.memory_size / KiB);
    }

    vessel::~vessel() {
        job::exit();
        if (s_state != nullptr) {
            modules::exit(s_state->world, s_state->events);
            console::exit();
            audio::stop_all_emitters(s_state->world);
            audio::stop_music();
            debug::exit();
            s_state->assets.exit();
            SOUL_LOG_INFO("SOUL exited.");
            void_log_flush();
            void_input_stop_text();
            void_window_set_cursor_visible(true);
            if (s_state->window != nullptr) {
                void_window_destroy(s_state->window);
                s_state->window = nullptr;
            }
            s_state = nullptr;
        }
        void_memory_exit();
        void_exit();
    }

    void vessel::run() const {
        SOUL_ASSERT(s_state != nullptr);
        s_state->timer.reset();
        hierarchy::update(s_state->world);
        animation::update(s_state->world, 0.0f);

        while (void_window_is_running(s_state->window) && !void_window_should_close(s_state->window)) {
            const float dt = s_state->timer.tick();
            void_window_poll_events(s_state->window);
            input::poll_devices(s_state->world, s_state->window);
            console::poll_terminal(s_state->world);
            modules::poll_hot_reload(s_state->timer.unscaled_dt(), s_state->world, s_state->events);

            if (void_window_should_close(s_state->window)) {
                void_window_close(s_state->window);
                break;
            }

            const float fixed_dt = s_state->timer.fixed_dt();

            if (s_state->rewinding) {
                s_state->timer.reset_accumulator();
                s_state->rewind_accum += s_state->timer.unscaled_dt() * s_state->rewind_speed;

                const float rewind_step_dt = fixed_dt * static_cast<float>(s_state->cfg.rewind_snapshot_interval);
                constexpr uint32 MAX_REWIND_STEPS = 16;
                uint32 rewind_steps = 0;

                while (s_state->rewind_accum >= rewind_step_dt &&
                       rewind_steps < MAX_REWIND_STEPS &&
                       rewind::get_count() > 0) {
                    s_state->rewind_accum -= rewind_step_dt;
                    rewind_steps++;

                    audio::clear_pending();
                    audio::stop_all_emitters(s_state->world);
                    s_state->events.clear();
                    if (uint64 restored_tick = 0; rewind::pop_snapshot(s_state->world, restored_tick)) {
                        s_state->sim_tick = restored_tick;
                        s_state->timeline.truncate_after(restored_tick);
                        audio::reset_emitter_channels(s_state->world);
                    }
                }

                if (rewind::get_count() == 0 || rewind_steps == MAX_REWIND_STEPS) {
                    s_state->rewind_accum = 0.0f;
                }
            } else {
                const float scale = s_state->timer.metrics().time_scale;
                auto max_steps = static_cast<uint32>(5.0f * (scale > 1.0f ? scale : 1.0f));
                if (max_steps > 32) max_steps = 32;

                uint32 steps = 0;
                while (s_state->timer.consume_fixed_step() && steps < max_steps) {
                    steps++;

                    if (rewind::is_enabled() &&
                        s_state->sim_tick % s_state->cfg.rewind_snapshot_interval == 0) {
                        rewind::push_snapshot(s_state->world, s_state->sim_tick);
                    }

                    s_state->sim_tick++;
                    s_state->timer.set_tick(s_state->sim_tick);
                    s_state->world.set_context<time_metrics>(s_state->timer.metrics());

                    input::process_player_movement(s_state->world);
                    if (m_update != nullptr) {
                        m_update(s_state->world, fixed_dt);
                    }
                    modules::fixed_update(s_state->world, fixed_dt);
                    physics::update(s_state->world, fixed_dt);
                    hierarchy::update(s_state->world);
                    scene::update(s_state->world);
                    collision::update(s_state->world, s_state->events, s_state->arenas.frame);
                    s_state->events.dispatch(s_state->world);
                    hierarchy::process_destroyed(s_state->world);
                    audio::stop_destroyed(s_state->world);
                    s_state->world.flush_destroyed();
                    hierarchy::update(s_state->world);
                    animation::update(s_state->world, fixed_dt);
                }

                if (steps == max_steps) {
                    s_state->timer.reset_accumulator();
                }
            }

            s_state->timer.set_tick(s_state->sim_tick);
            s_state->world.set_context<time_metrics>(s_state->timer.metrics());

            if (m_frame_update != nullptr) {
                m_frame_update(s_state->world, dt);
            }

            modules::frame_update(s_state->world, dt);
            hierarchy::update(s_state->world);
            camera::update(s_state->world);
            input::sync_world_cursor(s_state->world);
            if (!s_state->rewinding) {
                audio::update(s_state->world, s_state->assets, dt);
            }
            render::update(s_state->world, s_state->window, s_state->assets, s_state->arenas);

            void_log_flush();
            void_arena_reset(s_state->arenas.frame);
        }
    }

    registry& vessel::get_world() {
        SOUL_ASSERT(s_state != nullptr);
        return s_state->world;
    }

    const window* vessel::get_window() {
        return s_state != nullptr ? reinterpret_cast<const window*>(s_state->window) : nullptr;
    }

    void vessel::reset_stage() {
        SOUL_ASSERT(s_state != nullptr);
        s_state->events.clear();
        audio::clear_pending();
        audio::stop_all_emitters(s_state->world);
        render::reset_targets();
        rewind::clear();
        s_state->timeline.clear();
        s_state->sim_tick = 0;
        s_state->rewinding = false;
        s_state->rewind_accum = 0.0f;
        s_state->timer.reset_accumulator();
        s_state->world.clear_entities();
        void_arena_reset(s_state->arenas.stage);
        spawn_default_camera(*s_state);
        SOUL_LOG_INFO("Stage reset (entities cleared & STAGE arena reset).");
    }

    void vessel::reset_world(const bool clear_subscribers) {
        SOUL_ASSERT(s_state != nullptr);
        s_state->events.clear();
        audio::clear_pending();
        if (clear_subscribers) {
            s_state->events.clear_subscribers();
        }
        void_arena_reset(s_state->arenas.stage);
        audio::stop_all_emitters(s_state->world);
        render::reset_targets();
        rewind::clear();
        rewind::clear_save_slots();
        s_state->timeline.clear();
        s_state->sim_tick = 0;
        s_state->rewinding = false;
        s_state->rewind_accum = 0.0f;
        s_state->timer.reset_accumulator();
        void_arena_reset(s_state->arenas.world);
        s_state->world.init(s_state->cfg.max_entities, reinterpret_cast<arena*>(s_state->arenas.world));
        setup_default_world(*s_state);
        SOUL_LOG_INFO("World reset (WORLD & STAGE arenas reset).");
    }

    void vessel::exit() {
        if (s_state != nullptr && s_state->window != nullptr) {
            void_window_close(s_state->window);
        }
    }

    // ========================================================================
    // 2. MEMORY (ARENAS)
    // ========================================================================

    arena* vessel::get_world_arena() {
        return s_state != nullptr ? reinterpret_cast<arena*>(s_state->arenas.world) : nullptr;
    }

    arena* vessel::get_stage_arena() {
        return s_state != nullptr ? reinterpret_cast<arena*>(s_state->arenas.stage) : nullptr;
    }

    arena* vessel::get_frame_arena() {
        return s_state != nullptr ? reinterpret_cast<arena*>(s_state->arenas.frame) : nullptr;
    }

    arena* vessel::create_arena(const char* name, const uint64 capacity, arena* parent) {
        SOUL_ASSERT(s_state != nullptr);
        VoidArena* target_parent = parent != nullptr ? reinterpret_cast<VoidArena*>(parent) : s_state->arenas.root;
        VoidArena* created = void_arena_suballoc(target_parent, name, capacity);
        SOUL_ASSERT(created != nullptr);
        return reinterpret_cast<arena*>(created);
    }

    void vessel::reset_arena(arena* target) {
        SOUL_ASSERT(target != nullptr);
        void_arena_reset(reinterpret_cast<VoidArena*>(target));
    }

    void vessel::print_memory() {
        void_memory_print();
    }

    // ========================================================================
    // 3. TIME & PRNG
    // ========================================================================

    void vessel::set_target_fps(const uint32 fps) {
        SOUL_ASSERT(s_state != nullptr);
        s_state->timer.set_target_fps(fps);
    }

    void vessel::set_time_scale(const float scale) {
        SOUL_ASSERT(s_state != nullptr);
        s_state->timer.set_time_scale(scale);
    }

    float vessel::get_time_scale() {
        SOUL_ASSERT(s_state != nullptr);
        return s_state->timer.metrics().time_scale;
    }

    uint64 vessel::get_current_tick() {
        return s_state != nullptr ? s_state->sim_tick : 0;
    }

    uint64 vessel::get_random_seed() {
        return void_get_random_seed();
    }

    // ========================================================================
    // 4. EVENTS & TIMELINE
    // ========================================================================

    event_bus& vessel::get_events() {
        SOUL_ASSERT(s_state != nullptr);
        return s_state->events;
    }

    timeline_log& vessel::get_timeline() {
        SOUL_ASSERT(s_state != nullptr);
        return s_state->timeline;
    }

    // ========================================================================
    // 5. REWIND & RAM SAVE STATES
    // ========================================================================

    void vessel::set_rewinding(const bool active) {
        SOUL_ASSERT(s_state != nullptr);
        if (const bool next = active && rewind::is_enabled(); next != s_state->rewinding) {
            s_state->rewinding = next;
            s_state->rewind_accum = 0.0f;
            s_state->timer.reset_accumulator();
        }
    }

    bool vessel::is_rewinding() {
        return s_state != nullptr && s_state->rewinding;
    }

    void vessel::set_rewind_speed(const float speed) {
        SOUL_ASSERT(s_state != nullptr);
        if (speed < 0.1f) s_state->rewind_speed = 0.1f;
        else if (speed > 8.0f) s_state->rewind_speed = 8.0f;
        else s_state->rewind_speed = speed;
    }

    float vessel::get_rewind_speed() {
        SOUL_ASSERT(s_state != nullptr);
        return s_state->rewind_speed;
    }

    uint32 vessel::get_rewind_count() {
        return rewind::get_count();
    }

    void vessel::clear_rewind_history() {
        SOUL_ASSERT(s_state != nullptr);
        rewind::clear();
        s_state->timeline.clear();
    }

    bool vessel::save_state(const uint32 slot) {
        SOUL_ASSERT(s_state != nullptr);
        return rewind::save_state_slot(slot, s_state->world, s_state->timeline, s_state->sim_tick);
    }

    bool vessel::load_state(const uint32 slot) {
        SOUL_ASSERT(s_state != nullptr);
        if (!rewind::has_save_slot(slot)) {
            SOUL_LOG_WARN("[STATE] RAM slot %" PRIu32 " is empty.", slot);
            return false;
        }
        audio::clear_pending();
        audio::stop_all_emitters(s_state->world);
        s_state->events.clear();

        uint64 restored_tick = 0;
        if (!rewind::load_state_slot(slot, s_state->world, s_state->timeline, restored_tick)) {
            return false;
        }
        finish_state_load(*s_state, restored_tick);
        return true;
    }

    bool vessel::has_state(const uint32 slot) {
        return rewind::has_save_slot(slot);
    }

    void vessel::clear_states() {
        rewind::clear_save_slots();
    }

    // ========================================================================
    // 6. PERSISTENCE (DISK I/O)
    // ========================================================================

    bool vessel::file_exists(const char* filepath) {
        return filepath != nullptr && void_file_exists(filepath);
    }

    bool vessel::save_state_file(const char* filepath) {
        SOUL_ASSERT(s_state != nullptr);
        return persistence::save_state_file(filepath, s_state->world, s_state->timeline,
                                            s_state->sim_tick, s_state->arenas.frame);
    }

    bool vessel::load_state_file(const char* filepath) {
        SOUL_ASSERT(s_state != nullptr);
        if (filepath == nullptr || !void_file_exists(filepath)) {
            SOUL_LOG_WARN("[STORAGE] Save state file not found: %s", filepath ? filepath : "(null)");
            return false;
        }
        audio::clear_pending();
        audio::stop_all_emitters(s_state->world);
        s_state->events.clear();

        uint64 restored_tick = 0;
        if (!persistence::load_state_file(filepath, s_state->world, s_state->timeline,
                                          restored_tick, s_state->arenas.frame)) {
            return false;
        }
        finish_state_load(*s_state, restored_tick);
        return true;
    }

    bool vessel::save_data_raw(const char* filepath, const void* data, const uint64 size, const uint32 version) {
        SOUL_ASSERT(s_state != nullptr);
        return persistence::save_binary(filepath, data, size, version, s_state->arenas.frame);
    }

    bool vessel::load_data_raw(const char* filepath, void* out_data, const uint64 expected_size, const uint32 expected_version) {
        SOUL_ASSERT(s_state != nullptr);
        return persistence::load_binary(filepath, out_data, expected_size, expected_version, s_state->arenas.frame);
    }

    bool vessel::save_config(const char* filepath, const config_store& store) {
        SOUL_ASSERT(s_state != nullptr);
        return persistence::save_config(filepath, store, s_state->arenas.frame);
    }

    bool vessel::load_config(const char* filepath, config_store& out_store) {
        SOUL_ASSERT(s_state != nullptr);
        return persistence::load_config(filepath, out_store, s_state->arenas.frame);
    }

    // ========================================================================
    // 7. HIERARCHY (SCENE GRAPH)
    // ========================================================================

    bool vessel::attach(const entity child, const entity parent,
                        const hierarchy_flags flags, const bool keep_world_transform) {
        SOUL_ASSERT(s_state != nullptr);
        return hierarchy::attach(s_state->world, child, parent, flags, keep_world_transform);
    }

    void vessel::detach(const entity child) {
        SOUL_ASSERT(s_state != nullptr);
        hierarchy::detach(s_state->world, child);
    }

    entity vessel::get_parent(const entity child) {
        SOUL_ASSERT(s_state != nullptr);
        return hierarchy::get_parent(s_state->world, child);
    }

    // ========================================================================
    // 8. INPUT (HID)
    // ========================================================================

    bool vessel::is_key_down(const key_code key) {
        return void_input_is_key_pressed(static_cast<VoidKeyCode>(key));
    }

    bool vessel::is_key_pressed(const key_code key) {
        return void_input_is_key_just_pressed(static_cast<VoidKeyCode>(key));
    }

    bool vessel::is_key_released(const key_code key) {
        return void_input_is_key_just_released(static_cast<VoidKeyCode>(key));
    }

    void vessel::set_cursor_visible(const bool visible) {
        void_window_set_cursor_visible(visible);
    }

    bool vessel::is_cursor_visible() {
        return void_window_is_cursor_visible();
    }

    void vessel::set_gamepad_deadzone(const float deadzone) {
        input::set_deadzone(deadzone);
    }

    bool vessel::rumble_gamepad(const int32 gamepad_index, const float low_freq, const float high_freq, const uint32 duration_ms) {
        return void_input_rumble_gamepad(gamepad_index, low_freq, high_freq, duration_ms);
    }

    void vessel::start_text_input() {
        void_input_start_text();
    }

    void vessel::stop_text_input() {
        void_input_stop_text();
    }

    bool vessel::is_text_input_active() {
        return void_input_is_text_active();
    }

    // ========================================================================
    // 9. ASSETS & RENDER (TEXTURES / FBO)
    // ========================================================================

    asset vessel::load_texture(const char* name) {
        SOUL_ASSERT(s_state != nullptr);
        return s_state->assets.load_texture(s_state->window, name);
    }

    void vessel::release_texture(const asset handle) {
        SOUL_ASSERT(s_state != nullptr);
        s_state->assets.release_texture(handle);
    }

    asset vessel::create_texture(const int32 width, const int32 height, const void* pixels) {
        SOUL_ASSERT(s_state != nullptr);
        return s_state->assets.create_texture(s_state->window, width, height, pixels);
    }

    void vessel::update_texture(const asset handle, const void* pixels) {
        SOUL_ASSERT(s_state != nullptr);
        s_state->assets.update_texture(handle, pixels);
    }

    void vessel::update_texture_rect(const asset handle, const vec4i rect, const void* pixels) {
        SOUL_ASSERT(s_state != nullptr);
        s_state->assets.update_texture_rect(handle, rect, pixels);
    }

    vec2i vessel::get_texture_size(const asset handle) {
        SOUL_ASSERT(s_state != nullptr);
        return s_state->assets.get_texture_size(handle);
    }

    asset vessel::create_render_target(const int32 width, const int32 height) {
        SOUL_ASSERT(s_state != nullptr);
        return s_state->assets.create_render_target(s_state->window, width, height);
    }

    void vessel::configure_render_target(const asset target, const color clear_color, const bool auto_clear) {
        SOUL_ASSERT(s_state != nullptr);
        render::configure_target(target, clear_color, auto_clear);
    }

    void vessel::clear_render_target(const asset target, const color clear_color) {
        SOUL_ASSERT(s_state != nullptr);
        render::clear_target(s_state->window, s_state->assets, target, clear_color);
    }

    // ========================================================================
    // 10. AUDIO
    // ========================================================================

    asset vessel::load_sound(const char* name) {
        SOUL_ASSERT(s_state != nullptr);
        return s_state->assets.load_sound(name);
    }

    void vessel::release_sound(const asset handle) {
        SOUL_ASSERT(s_state != nullptr);
        s_state->assets.release_sound(handle);
    }

    asset vessel::load_music(const char* name) {
        SOUL_ASSERT(s_state != nullptr);
        return s_state->assets.load_music(name);
    }

    void vessel::release_music(const asset handle) {
        SOUL_ASSERT(s_state != nullptr);
        s_state->assets.release_music(handle);
    }

    void vessel::play_music(const asset handle, const bool loop) {
        SOUL_ASSERT(s_state != nullptr);
        audio::play_music(s_state->assets, handle, loop);
    }

    void vessel::stop_music() {
        SOUL_ASSERT(s_state != nullptr);
        audio::stop_music();
    }

    void vessel::pause_music() {
        SOUL_ASSERT(s_state != nullptr);
        audio::pause_music();
    }

    void vessel::resume_music() {
        SOUL_ASSERT(s_state != nullptr);
        audio::resume_music();
    }

    void vessel::set_master_volume(const float volume) {
        SOUL_ASSERT(s_state != nullptr);
        audio::set_master_volume(volume);
    }

    void vessel::set_music_volume(const float volume) {
        SOUL_ASSERT(s_state != nullptr);
        audio::set_music_volume(volume);
    }

    void vessel::fade_music(const float target_volume, const float duration) {
        SOUL_ASSERT(s_state != nullptr);
        audio::fade_music(target_volume, duration);
    }

    // ========================================================================
    // 11. DEVTOOLS / DEBUG
    // ========================================================================

    void vessel::set_debug_overlay(const bool enabled) {
        debug::set_enabled(enabled);
    }

    bool vessel::is_debug_overlay_enabled() {
        return debug::is_enabled();
    }

    // ========================================================================
    // 12. MODULES
    // ========================================================================

    module_handle vessel::load_module(const char* filepath) {
        SOUL_ASSERT(s_state != nullptr);
        return modules::load(filepath, s_state->world, s_state->events);
    }

    void vessel::unload_module(const module_handle handle) {
        SOUL_ASSERT(s_state != nullptr);
        modules::unload(handle, s_state->world, s_state->events);
    }

    void vessel::set_module_paused(const module_handle handle, const bool paused) {
        modules::set_paused(handle, paused);
    }

    bool vessel::is_module_paused(const module_handle handle) {
        return modules::is_paused(handle);
    }

    // ========================================================================
    // 13. COMMAND CONSOLE
    // ========================================================================

    bool vessel::register_command(const char* name, const command_fn callback, const char* help) {
        return console::register_command(name, callback, help);
    }

    void vessel::unregister_command(const char* name) {
        console::unregister_command(name);
    }

    void vessel::set_script_handler(const script_eval_fn handler) {
        console::set_script_handler(handler);
    }

    bool vessel::exec(const char* command_line) {
        SOUL_ASSERT(s_state != nullptr);
        return console::exec(s_state->world, command_line);
    }

    bool vessel::exec_file(const char* filepath) {
        SOUL_ASSERT(s_state != nullptr);
        return console::exec_file(s_state->world, filepath, s_state->arenas.frame);
    }

}