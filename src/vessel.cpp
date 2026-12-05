#include <cstdlib>
#include "void.h"
#include "soul.hpp"
#include "components.hpp"
#include "memory.hpp"
#include "asset.hpp"
#include "rewind.hpp"
#include "audio.hpp"
#include "time.hpp"
#include "input.hpp"
#include "physics.hpp"
#include "scene.hpp"
#include "collision.hpp"
#include "camera.hpp"
#include "hierarchy.hpp"
#include "animation.hpp"
#include "render.hpp"
#include "job.hpp"
#include "debug.hpp"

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
            st.world.add_component(cam, sound_listener{});
        }

        void setup_default_world(state& st) {
            st.world.register_component<viewport>();
            st.world.register_component<transform>();
            st.world.register_component<velocity>();
            st.world.register_component<collider>();
            st.world.register_component<body>();
            st.world.register_component<trigger>();
            st.world.register_component<sprite>();
            st.world.register_component<sprite_region>();
            st.world.register_component<render_target>();
            st.world.register_component<render_state>();
            st.world.register_component<parallax>();
            st.world.register_component<animator>();
            st.world.register_component<text>();
            st.world.register_component<screen_space>();
            st.world.register_component<hidden>();
            st.world.register_component<sound_listener>();
            st.world.register_component<sound_emitter>();
            st.world.register_component<software_cursor>();
            st.world.register_component<local_transform>();
            st.world.register_component<relationship>();

            st.world.set_context<mouse_state>({});
            st.world.set_context<gamepads_state>({});
            st.world.set_context<text_input_state>({});

            st.world.set_context<cfg::window>({
                .logic_width  = st.cfg.logic_width,
                .logic_height = st.cfg.logic_height
            });
            st.world.set_context<cfg::physics>({
                .world_width  = st.cfg.world_width,
                .world_height = st.cfg.world_height
            });
            st.world.set_context<time_metrics>(st.timer.metrics());
            const uint64 seed = st.cfg.random_seed != 0 ? st.cfg.random_seed : void_get_random_seed();
            st.world.set_context<rng>(random::seed(seed), true);

            spawn_default_camera(st);
            audio::bind_events(st.events);
        }
    }

    static state* s_state = nullptr;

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
        SOUL_ASSERT(config.memory_size > header_margin * 8);
        const uint64 usable = config.memory_size - header_margin;
        const uint64 frame_cap  = config.frame_memory_size < usable / 8 ? config.frame_memory_size : usable / 8;
        const uint64 rewind_cap = config.rewind_buffer_size;
        const uint64 slots_cap  = static_cast<uint64>(config.save_state_slots) * config.save_state_slot_size;
        SOUL_ASSERT(frame_cap + rewind_cap + slots_cap < usable);
        const uint64 remaining  = usable - frame_cap - rewind_cap - slots_cap;

        const uint64 engine_cap = config.engine_memory_size > 0 ? config.engine_memory_size : remaining * 25 / 100;
        const uint64 world_cap  = config.world_memory_size  > 0 ? config.world_memory_size  : remaining * 45 / 100;
        const uint64 stage_cap  = config.stage_memory_size  > 0 ? config.stage_memory_size  : remaining * 20 / 100;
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

        s_state->events.init(s_state->cfg.max_events, reinterpret_cast<arena*>(engine_arena));
        s_state->assets.init(s_state->cfg.max_assets, engine_arena);
        if (s_state->cfg.rewind_snapshot_interval == 0) {
            s_state->cfg.rewind_snapshot_interval = 1;
        }
        s_state->timeline.init(s_state->cfg.max_timeline_records, &s_state->sim_tick, reinterpret_cast<arena*>(engine_arena));
        rewind::init(rewind_cap, root);
        rewind::init_save_slots(s_state->cfg.save_state_slots, s_state->cfg.save_state_slot_size, root);
        audio::init(s_state->cfg.max_audio_queue, engine_arena);
        scene::init(s_state->cfg.max_entities, s_state->cfg.grid_width, s_state->cfg.grid_height, s_state->cfg.cell_size, engine_arena);
        collision::init(s_state->cfg.max_entities, engine_arena);
        render::init(s_state->cfg.max_render_commands, engine_arena);
        job::init(s_state->cfg.max_jobs, engine_arena);
        input::init(s_state->cfg.gamepad_deadzone);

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

        SOUL_LOG_OK("SOUL initialized! (window: %" PRIu32 "x%" PRIu32 ", mem: %" PRIu64 " KiB)",
                    s_state->cfg.window_width, s_state->cfg.window_height, s_state->cfg.memory_size / KiB);
    }

    vessel::~vessel() {
        job::exit();
        if (s_state != nullptr) {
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

    uint64 vessel::get_random_seed() {
        return void_get_random_seed();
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

    const window* vessel::get_window() {
        return s_state != nullptr ? reinterpret_cast<const window*>(s_state->window) : nullptr;
    }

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

    event_bus& vessel::get_events() {
        SOUL_ASSERT(s_state != nullptr);
        return s_state->events;
    }

    timeline_log& vessel::get_timeline() {
        SOUL_ASSERT(s_state != nullptr);
        return s_state->timeline;
    }

    float vessel::get_time_scale() {
        SOUL_ASSERT(s_state != nullptr);
        return s_state->timer.metrics().time_scale;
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

    void vessel::set_rewinding(const bool active) {
        SOUL_ASSERT(s_state != nullptr);
        const bool next = active && rewind::is_enabled();
        if (next != s_state->rewinding) {
            s_state->rewinding = next;
            s_state->rewind_accum = 0.0f;
            s_state->timer.reset_accumulator();
        }
    }

    bool vessel::is_rewinding() {
        return s_state != nullptr && s_state->rewinding;
    }

    uint32 vessel::get_rewind_count() {
        return rewind::get_count();
    }

    uint64 vessel::get_current_tick() {
        return s_state != nullptr ? s_state->sim_tick : 0;
    }

    void vessel::clear_rewind_history() {
        SOUL_ASSERT(s_state != nullptr);
        rewind::clear();
        s_state->timeline.clear();
    }

    namespace {
        void finish_state_load(state& st, const uint64 restored_tick) {
            rewind::clear();
            st.rewinding = false;
            st.sim_tick = restored_tick;
            st.timer.set_tick(restored_tick);
            st.timer.reset_accumulator();
            st.world.set_context<time_metrics>(st.timer.metrics());
            audio::reset_emitter_channels(st.world);
        }
    }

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

    bool vessel::save_state_file(const char* filepath) {
        SOUL_ASSERT(s_state != nullptr);
        return rewind::save_state_file(filepath, s_state->world, s_state->timeline,
                                       s_state->sim_tick, s_state->arenas.frame);
    }

    bool vessel::load_state_file(const char* filepath) {
        SOUL_ASSERT(s_state != nullptr);
        if (filepath == nullptr || !void_file_exists(filepath)) {
            SOUL_LOG_WARN("[STATE] Save state file not found: %s", filepath ? filepath : "(null)");
            return false;
        }
        audio::clear_pending();
        audio::stop_all_emitters(s_state->world);
        s_state->events.clear();

        uint64 restored_tick = 0;
        if (!rewind::load_state_file(filepath, s_state->world, s_state->timeline,
                                     restored_tick, s_state->arenas.frame)) {
            return false;
        }
        finish_state_load(*s_state, restored_tick);
        return true;
    }

    void vessel::set_debug_overlay(const bool enabled) {
        debug::set_enabled(enabled);
    }

    bool vessel::is_debug_overlay_enabled() {
        return debug::is_enabled();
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

            if (void_window_should_close(s_state->window)) {
                void_window_close(s_state->window);
                break;
            }
            if (void_input_is_key_just_pressed(VOID_KEY_ESCAPE)) {
                if (void_input_is_text_active()) {
                    void_input_stop_text();
                } else {
                    void_window_close(s_state->window);
                    break;
                }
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

}