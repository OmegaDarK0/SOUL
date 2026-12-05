#include "soul.hpp"
#include "components.hpp"

using namespace soul;

namespace {
    struct hit_record {
        entity source = NULL_ENTITY;
        bool was_trigger = false;
    };
    struct hud_fps {};
    struct hud_prompt {};
}

// ============================================================================
// SHARED UTILITIES
// ============================================================================

static void update_dev_controls(registry& world) {
#if SOUL_DEVTOOLS
    if (vessel::is_text_input_active()) return;

    if (vessel::is_key_pressed(key_code::t)) {
        for (const entity e : world.get_view<viewport, transform>()) {
            auto&[ppu, is_tracking] = world.get_component<viewport>(e);
            auto& tr = world.get_component<transform>(e);
            is_tracking = !is_tracking;
            if (is_tracking) {
                SOUL_LOG_DEBUG("Camera Tracking : ENABLED");
            } else {
                tr.position.x = 0.0f;
                tr.position.y = 0.0f;
                SOUL_LOG_DEBUG("Camera Tracking : DISABLED");
            }
        }
    }
    if (vessel::is_key_pressed(key_code::tab)) {
        const bool next = !vessel::is_debug_overlay_enabled();
        vessel::set_debug_overlay(next);
        SOUL_LOG_DEBUG("Debug Overlay : %s", next ? "ENABLED" : "DISABLED");
    }
    if (vessel::is_key_pressed(key_code::r)) {
        vessel::set_rewinding(true);
        SOUL_LOG_DEBUG("Time Rewind : STARTED");
    }
    if (vessel::is_key_released(key_code::r)) {
        vessel::set_rewinding(false);
        SOUL_LOG_DEBUG("Time Rewind : STOPPED (tick %" PRIu64 ")", vessel::get_current_tick());
    }
    if (vessel::is_key_pressed(key_code::f1)) {
        vessel::save_state(0);
    }
    if (vessel::is_key_pressed(key_code::f2)) {
        vessel::load_state(0);
    }
    if (vessel::is_key_pressed(key_code::f11)) {
        vessel::save_state_file("quicksave.soul");
    }
    if (vessel::is_key_pressed(key_code::f12)) {
        vessel::load_state_file("quicksave.soul");
    }
    if (vessel::is_key_pressed(key_code::num_0)) {
        vessel::set_time_scale(vessel::get_time_scale() > 0.0f ? 0.0f : 1.0f);
        SOUL_LOG_DEBUG("Time Scale : %.2fx", vessel::get_time_scale());
    }
    if (vessel::is_key_pressed(key_code::num_1)) {
        const float cur = vessel::get_time_scale();
        vessel::set_time_scale(cur > 0.25f ? cur * 0.5f : 0.25f);
        SOUL_LOG_DEBUG("Time Scale : %.2fx", vessel::get_time_scale());
    }
    if (vessel::is_key_pressed(key_code::num_2)) {
        const float cur = vessel::get_time_scale();
        vessel::set_time_scale(cur == 0.0f ? 1.0f : (cur < 4.0f ? cur * 2.0f : 4.0f));
        SOUL_LOG_DEBUG("Time Scale : %.2fx", vessel::get_time_scale());
    }
    if (vessel::is_key_pressed(key_code::num_3)) {
        const float cur = vessel::get_rewind_speed();
        vessel::set_rewind_speed(cur > 0.25f ? cur * 0.5f : 0.25f);
        SOUL_LOG_DEBUG("Rewind Speed : %.2fx", vessel::get_rewind_speed());
    }
    if (vessel::is_key_pressed(key_code::num_4)) {
        const float cur = vessel::get_rewind_speed();
        vessel::set_rewind_speed(cur < 4.0f ? cur * 2.0f : 4.0f);
        SOUL_LOG_DEBUG("Rewind Speed : %.2fx", vessel::get_rewind_speed());
    }
#else
    (void)world;
#endif
}

static void setup_world_backgrounds(registry& world) {
    const entity screen_bg = world.create_entity();
    world.add_component(screen_bg, transform{ .position = {.x = 0.0f, .y = 0.0f, .z = -10.0f} });
    world.add_component(screen_bg, sprite{
        .tint = {.r = 0.117f, .g = 0.117f, .b = 0.117f, .a = 1.0f},
        .dimension = {.x = 100.0f, .y = 100.0f}
    });

    const entity world_bg = world.create_entity();
    world.add_component(world_bg, transform{ .position = {.x = 0.0f, .y = 0.0f, .z = -5.0f} });
    world.add_component(world_bg, sprite{
        .tint = {.r = 0.392f, .g = 0.392f, .b = 0.392f, .a = 1.0f},
        .dimension = {.x = 12.5f, .y = 9.375f}
    });
}

static void spawn_wall(registry& world, const float x, const float y, const float w, const float h) {
    const entity wall = world.create_entity();
    world.add_component(wall, transform{ .position = {.x = x, .y = y, .z = 0.0f} });
    world.add_component(wall, collider{ .dimension = {.x = w, .y = h} });
    world.add_component(wall, sprite{
        .tint = {.r = 0.2f, .g = 0.2f, .b = 0.2f, .a = 1.0f},
        .dimension = {.x = w, .y = h}
    });
    world.add_component(wall, body{ .imass = 0.0f, .bounciness = 1.0f });
}

static void setup_fps_hud(registry& world) {
    const asset font_tex = vessel::load_texture("assets/bitmap.png");

    const entity hud = world.create_entity();
    world.add_component(hud, hud_fps{});
    world.add_component(hud, transform{
        .position = {.x = 12.0f, .y = 12.0f, .z = 100.0f}
    });

    world.add_component(hud, screen_space{});

    text fps_text{
        .font = { .texture = font_tex },
        .tint = {.r = 0.0f, .g = 1.0f, .b = 0.4f, .a = 1.0f},
        .scale = 2.0f,
        .letter_spacing = 0.5f
    };
    set_text(fps_text, "FPS: --");
    world.add_component(hud, fps_text);
}

static void update_fps_hud(registry& world) {
    const auto& tm = world.get_context<time_metrics>();
    for (const entity e : world.get_view<hud_fps, text>()) {
        format_text(world.get_component<text>(e),
             "FPS: %.0f (%.2f ms)\nTick: %" PRIu64 " | Snap: %" PRIu32 " | Hits: %" PRIu32,
             tm.fps, tm.frame_ms, tm.tick,
             vessel::get_rewind_count(),
             vessel::get_timeline().count<hit_record>());
    }
}

// ============================================================================
// GAME 1: SANDBOX
// ============================================================================

namespace {
    struct sandbox_vfx {
        asset plasma_tex = {};
        float time = 0.0f;
    };
}

namespace {
    struct sandbox_audio {
        asset sfx_correct = {};
        asset sfx_incorrect = {};
        asset sfx_flames = {};
        asset sfx_quake = {};
        asset sfx_thunder = {};
    };
}

static void on_sandbox_collision(registry& world, const collision_event& ev) {
    const bool a_is_player = world.has_component<controller::player>(ev.a);
    const bool b_is_player = world.has_component<controller::player>(ev.b);
    if (!a_is_player && !b_is_player) return;

    const entity player = a_is_player ? ev.a : ev.b;
    const entity other  = a_is_player ? ev.b : ev.a;
    const auto& sfx = world.get_context<sandbox_audio>();
    const vec3f pos = world.get_component<transform>(other).position;

    auto& spr = world.get_component<sprite>(player);
    if (ev.is_trigger) {
        world.queue_destroy(other);
        spr.tint = {.r = 0.2f, .g = 0.9f, .b = 0.4f, .a = 1.0f};
        vessel::get_events().publish(sound_event{
            .params = { .sound = sfx.sfx_correct, .spatial = true },
            .position = pos
        });
    } else {
        spr.tint = {.r = 0.9f, .g = 0.2f, .b = 0.2f, .a = 1.0f};
        vessel::get_events().publish(sound_event{
            .params = { .sound = sfx.sfx_incorrect, .volume = 0.6f, .cooldown = 1.0f, .spatial = true },
            .position = pos
        });
    }
    vessel::get_timeline().push(hit_record{ .source = other, .was_trigger = ev.is_trigger });
}

static void update_sandbox_plasma(registry& world) {
    if (!world.has_context<sandbox_vfx>()) return;
    const auto& vfx = world.get_context<sandbox_vfx>();

    constexpr int32 TEX_SIZE = 64;
    uint32 pixels[TEX_SIZE * TEX_SIZE];
    for (int32 y = 0; y < TEX_SIZE; ++y) {
        for (int32 x = 0; x < TEX_SIZE; ++x) {
            const float nx = static_cast<float>(x) * 0.08f + vfx.time * 0.6f;
            const float ny = static_cast<float>(y) * 0.08f + vfx.time * 0.35f;
            const float n = noise::fbm2d_01(nx, ny, 42u, 4u);
            const auto r = static_cast<uint8>(n * 255.0f);
            const auto g = static_cast<uint8>(n * n * 200.0f);
            const auto b = static_cast<uint8>((1.0f - n) * 180.0f);
            pixels[y * TEX_SIZE + x] = 0xFF000000u | (static_cast<uint32>(b) << 16) | (static_cast<uint32>(g) << 8) | r;
        }
    }
    vessel::update_texture(vfx.plasma_tex, pixels);
}

static void update_sandbox_input_demo(registry& world) {
    const auto& mouse = world.get_context<mouse_state>();
    const auto& ti = world.get_context<text_input_state>();

    if (is_pressed(mouse, mouse_button::left) && world.has_context<sandbox_audio>()) {
        const auto& sfx = world.get_context<sandbox_audio>();
        vessel::get_events().publish(sound_event{
            .params = { .sound = sfx.sfx_flames, .volume = 0.8f, .spatial = true },
            .position = {.x = mouse.world_pos.x, .y = mouse.world_pos.y, .z = 0.0f}
        });
        if (const auto&[slots, active_index] = world.get_context<gamepads_state>(); active_index >= 0) {
            vessel::rumble_gamepad(active_index, 0.25f, 0.6f, 120);
        }
    }

    for (const entity e : world.get_view<hud_prompt, text>()) {
        auto& txt = world.get_component<text>(e);
        if (!ti.active) {
            if (vessel::is_key_pressed(key_code::enter)) {
                set_text(txt, "> ");
                vessel::start_text_input();
            }
        } else {
            if (ti.submit) {
                SOUL_LOG_INFO("[TEXT INPUT] Submitted: %s", txt.content);
                vessel::stop_text_input();
            } else {
                apply_text_input(txt, ti);
            }
        }
    }
}

static void game_sandbox_init(registry& world) {
    SOUL_LOG_INFO("[GAME] Loading 'Sandbox'...");

    const entity player = world.create_entity();
    world.add_component(player, controller::player{});
    world.add_component(player, transform{});
    world.add_component(player, velocity{ .speed = 8.0f });
    world.add_component(player, collider{ .dimension = {.x = 1.0f, .y = 1.0f} });
    world.add_component(player, sprite{
        .tint = {.r = 0.8f, .g = 0.5f, .b = 0.1f, .a = 1.0f},
        .dimension = {.x = 1.0f, .y = 1.0f}
    });
    world.add_component(player, body{ .imass = 1.0f, .bounciness = 0.0f });

    const entity wall1 = world.create_entity();
    world.add_component(wall1, transform{ .position = {.x = 3.0f, .y = 2.0f, .z = 0.0f} });
    world.add_component(wall1, velocity{ .direction = {.x = 0.0f, .y = 1.0f, .z = 0.0f}, .speed = 4.0f });
    world.add_component(wall1, collider{ .dimension = {.x = 3.0f, .y = 1.0f} });
    world.add_component(wall1, sprite{
        .tint = {.r = 0.2f, .g = 0.5f, .b = 0.9f, .a = 1.0f},
        .dimension = {.x = 3.0f, .y = 1.0f}
    });
    world.add_component(wall1, body{ .imass = 0.0f, .bounciness = 1.0f });

    const entity wall2 = world.create_entity();
    world.add_component(wall2, transform{ .position = {.x = 2.0f, .y = 3.0f, .z = 0.0f} });
    world.add_component(wall2, velocity{ .direction = {.x = 1.0f, .y = 0.0f, .z = 0.0f}, .speed = 4.0f });
    world.add_component(wall2, collider{ .dimension = {.x = 1.0f, .y = 3.0f} });
    world.add_component(wall2, sprite{
        .tint = {.r = 0.2f, .g = 0.5f, .b = 0.9f, .a = 1.0f},
        .dimension = {.x = 1.0f, .y = 3.0f}
    });
    world.add_component(wall2, body{ .imass = 0.0f, .bounciness = 1.0f });

    const entity zone = world.create_entity();
    world.add_component(zone, transform{ .position = {.x = -3.0f, .y = 0.0f, .z = -1.0f} });
    world.add_component(zone, collider{ .dimension = {.x = 2.0f, .y = 2.0f} });
    world.add_component(zone, sprite{
        .tint = {.r = 0.2f, .g = 0.9f, .b = 0.4f, .a = 0.35f},
        .dimension = {.x = 2.0f, .y = 2.0f}
    });
    world.add_component(zone, trigger{});

    vessel::get_events().subscribe<collision_event>(on_sandbox_collision);

    const sandbox_audio sfx{
        .sfx_correct = vessel::load_sound("assets/correct.wav"),
        .sfx_incorrect = vessel::load_sound("assets/incorrect.wav"),
        .sfx_flames = vessel::load_sound("assets/flames.wav"),
        .sfx_quake = vessel::load_sound("assets/quake.wav"),
        .sfx_thunder = vessel::load_sound("assets/thunder.wav")
    };
    world.set_context(sfx);

    world.add_component(player, sound_listener{ .max_distance = 8.0f, .speed_of_sound = 0.0f, .priority = 1 });

    world.add_component(zone, sound_emitter{
      .params = { .sound = sfx.sfx_quake, .volume = 1.0f, .cooldown = 1.0f, .spatial = true },
      .loop = true,
      .play = true
  });

    const entity anim_demo = world.create_entity();
    world.add_component(anim_demo, transform{ .position = {.x = -4.0f, .y = -2.5f, .z = 2.0f} });
    world.add_component(anim_demo, sprite{
        .texture = vessel::load_texture("assets/bitmap.png"),
        .tint = {.r = 0.3f, .g = 0.9f, .b = 1.0f, .a = 1.0f},
        .dimension = {.x = 1.0f, .y = 1.0f}
    });
    world.add_component(anim_demo, sprite_region{});
    world.add_component(anim_demo, render_state{ .blend = blend_mode::add, .filter = filter_mode::nearest });
    world.add_component(anim_demo, animator{
        .frame_duration = 0.12f, .frame_width = 8, .frame_height = 8,
        .columns = 16, .start_frame = 33, // 'A'..'Z'
        .frame_count = 26
    });

    const entity hud_bg = world.create_entity();
    world.add_component(hud_bg, screen_space{});
    world.add_component(hud_bg, transform{ .position = {.x = 8.0f, .y = 8.0f, .z = 90.0f} });
    world.add_component(hud_bg, sprite{
        .tint = {.r = 0.0f, .g = 0.0f, .b = 0.0f, .a = 0.55f},
        .dimension = {.x = 300.0f, .y = 48.0f},
        .pivot = {.x = 0.0f, .y = 0.0f}
    });

    constexpr int32 TEX_SIZE = 64;
    uint32 pixels[TEX_SIZE * TEX_SIZE];
    for (int32 y = 0; y < TEX_SIZE; ++y) {
        for (int32 x = 0; x < TEX_SIZE; ++x) {
            const float nx = (static_cast<float>(x) + 0.5f) / static_cast<float>(TEX_SIZE) * 2.0f - 1.0f;
            const float ny = (static_cast<float>(y) + 0.5f) / static_cast<float>(TEX_SIZE) * 2.0f - 1.0f;
            const float d = std::sqrt(nx * nx + ny * ny);
            const float falloff = d < 1.0f ? (1.0f - d) * (1.0f - d) : 0.0f;
            const auto v = static_cast<uint8>(falloff * 255.0f);
            pixels[y * TEX_SIZE + x] = (static_cast<uint32>(v) << 24) | 0x00FFFFFFu; // RGBA/ABGR blanc doux
        }
    }
    const asset light_tex = vessel::create_texture(TEX_SIZE, TEX_SIZE, pixels);
    const asset plasma_tex = vessel::create_texture(TEX_SIZE, TEX_SIZE, pixels);

    const entity plasma = world.create_entity();
    world.add_component(plasma, transform{ .position = {.x = 4.2f, .y = -2.8f, .z = 1.0f} });
    world.add_component(plasma, sprite{ .texture = plasma_tex, .dimension = {.x = 1.5f, .y = 1.5f} });
    world.add_component(plasma, render_state{ .blend = blend_mode::blend, .filter = filter_mode::linear });

    const auto [lw, lh] = world.get_context<cfg::window>();
    const asset lightmap = vessel::create_render_target(static_cast<int32>(lw), static_cast<int32>(lh));
    vessel::configure_render_target(lightmap, {.r = 0.22f, .g = 0.24f, .b = 0.34f, .a = 1.0f}, true);

    const entity light_ent = world.create_entity();
    world.add_component(light_ent, transform{});
    world.add_component(light_ent, sprite{
        .texture = light_tex,
        .tint = {.r = 1.0f, .g = 0.92f, .b = 0.75f, .a = 1.0f},
        .dimension = {.x = 6.0f, .y = 6.0f}
    });
    world.add_component(light_ent, render_state{ .blend = blend_mode::add, .filter = filter_mode::linear });
    world.add_component(light_ent, render_target{ .texture = lightmap });

    const entity light_overlay = world.create_entity();
    world.add_component(light_overlay, screen_space{});
    world.add_component(light_overlay, transform{ .position = {.x = 0.0f, .y = 0.0f, .z = 50.0f} });
    world.add_component(light_overlay, sprite{
        .texture = lightmap,
        .dimension = {.x = static_cast<float>(lw), .y = static_cast<float>(lh)},
        .pivot = {.x = 0.0f, .y = 0.0f}
    });
    world.add_component(light_overlay, render_state{ .blend = blend_mode::mod, .filter = filter_mode::linear });
    world.set_context(sandbox_vfx{ .plasma_tex = plasma_tex }, true);

    vessel::attach(light_ent, player, hierarchy_flags::inherit_pos | hierarchy_flags::cascade_destroy);

    const entity turret = world.create_entity();
    world.add_component(turret, transform{ .position = {.x = 0.55f, .y = 0.0f, .z = 0.5f} });
    world.add_component(turret, sprite{
        .tint = {.r = 0.9f, .g = 0.9f, .b = 0.95f, .a = 1.0f},
        .dimension = {.x = 0.6f, .y = 0.2f}
    });
    vessel::attach(turret, player);

    const entity muzzle = world.create_entity();
    world.add_component(muzzle, transform{ .position = {.x = 0.35f, .y = 0.0f, .z = 0.1f} });
    world.add_component(muzzle, sprite{
        .tint = {.r = 1.0f, .g = 0.25f, .b = 0.2f, .a = 1.0f},
        .dimension = {.x = 0.16f, .y = 0.16f}
    });
    vessel::attach(muzzle, turret);

    const entity hp_bar = world.create_entity();
    world.add_component(hp_bar, transform{ .position = {.x = 0.0f, .y = -0.85f, .z = 5.0f} });
    world.add_component(hp_bar, sprite{
        .tint = {.r = 0.2f, .g = 0.95f, .b = 0.35f, .a = 1.0f},
        .dimension = {.x = 1.1f, .y = 0.14f}
    });
    vessel::attach(hp_bar, player, hierarchy_flags::inherit_pos | hierarchy_flags::cascade_destroy);

    vessel::set_cursor_visible(false);
    const entity reticle = world.create_entity();
    world.add_component(reticle, software_cursor{});
    world.add_component(reticle, transform{ .position = {.x = 0.0f, .y = 0.0f, .z = 40.0f} });
    world.add_component(reticle, sprite{
        .tint = {.r = 1.0f, .g = 0.9f, .b = 0.2f, .a = 0.9f},
        .dimension = {.x = 0.25f, .y = 0.25f}
    });

    const entity prompt = world.create_entity();
    world.add_component(prompt, hud_prompt{});
    world.add_component(prompt, screen_space{});
    world.add_component(prompt, transform{ .position = {.x = 12.0f, .y = 564.0f, .z = 100.0f} });
    text prompt_txt{
        .font = { .texture = vessel::load_texture("assets/bitmap.png") },
        .tint = {.r = 0.9f, .g = 0.9f, .b = 0.9f, .a = 1.0f},
        .scale = 2.0f,
        .letter_spacing = 0.5f
    };
    set_text(prompt_txt, "[ENTER] Type text...");
    world.add_component(prompt, prompt_txt);
}

static void game_sandbox_update(registry& world, const float dt) {
    for (const entity e : world.get_view<sprite, transform, body>()) {
        if (world.has_component<controller::player>(e)) continue;
        auto& spr = world.get_component<sprite>(e);
        const auto& trans = world.get_component<transform>(e);
        spr.tint.r = (std::sin(trans.position.x) + 1.0f) * 0.5f;
        spr.tint.b = (std::cos(trans.position.y) + 1.0f) * 0.5f;
    }
    auto&[plasma_tex, time] = world.get_context<sandbox_vfx>();
    time += dt;

    const auto [x, y] = world.get_context<mouse_state>().world_pos;
    for (const entity p : world.get_view<controller::player, transform>()) {
        auto& tr = world.get_component<transform>(p);
        const float dx = x - tr.position.x;
        const float dy = y - tr.position.y;
        tr.rotation.z = std::atan2(dy, dx) * 57.2957795f;
        break;
    }
}

// ============================================================================
// GAME 2: KINETIK (Physics & ECS Stress Test)
// ============================================================================

static void game_kinetik_init(registry& world) {
    SOUL_LOG_INFO("[GAME] Loading 'Kinetik' (Stress Test)...");

    spawn_wall(world,  0.0f, -4.5f, 12.0f, 1.0f); // Top
    spawn_wall(world,  0.0f,  4.5f, 12.0f, 1.0f); // Bottom
    spawn_wall(world, -6.0f,  0.0f,  1.0f, 9.0f); // Left
    spawn_wall(world,  6.0f,  0.0f,  1.0f, 9.0f); // Right

    auto& prng = world.get_context<rng>();

    for (int i = 0; i < 150; ++i) {
        const entity box = world.create_entity();
        const float rx = random::range(prng, -5.0f, 5.0f);
        const float ry = random::range(prng, -3.0f, 3.0f);
        const auto [x, y] = random::unit_vec2(prng);

        world.add_component(box, transform{ .position = {.x = rx, .y = ry, .z = 0.0f} });
        world.add_component(box, collider{ .dimension = {.x = 0.3f, .y = 0.3f} });
        world.add_component(box, velocity{ .direction = {.x = x, .y = y, .z = 0.0f}, .speed = 6.0f });
        world.add_component(box, body{ .imass = 1.0f, .bounciness = 1.0f });
        world.add_component(box, sprite{
            .tint = {
                .r = random::next_float(prng),
                .g = random::next_float(prng),
                .b = random::next_float(prng),
                .a = 1.0f
            },
            .dimension = {.x = 0.3f, .y = 0.3f}
        });
    }
}

static void game_kinetik_update(registry& world, const float dt) {
    for (const entity box : world.get_view<transform, velocity>()) {
        const auto& trans = world.get_component<transform>(box);
        auto&[direction, speed] = world.get_component<velocity>(box);

        if (const vec3f to_center = {.x = -trans.position.x, .y = -trans.position.y, .z = 0.0f}; to_center.norm_sq() > 0.01f) {
            direction += to_center.unit() * (dt * 0.5f);
            direction.z = 0.0f;
            direction = direction.unit();
        }
    }
}

// ============================================================================
// GAME 3: SURVIVAL (Dodge the cubes)
// ============================================================================

static void game_survival_init(registry& world) {
    SOUL_LOG_INFO("[GAME] Loading 'Survival'...");

    const entity player = world.create_entity();
    world.add_component(player, controller::player{});
    world.add_component(player, transform{ .position = {.x = 0.0f, .y = 0.0f, .z = 0.0f} });
    world.add_component(player, velocity{ .speed = 10.0f });
    world.add_component(player, collider{ .dimension = {.x = 0.8f, .y = 0.8f} });
    world.add_component(player, sprite{
        .tint = {.r = 0.2f, .g = 0.8f, .b = 0.4f, .a = 1.0f},
        .dimension = {.x = 0.8f, .y = 0.8f}
    });
    world.add_component(player, body{ .imass = 1.0f, .bounciness = 0.2f });

    for (int i = 0; i < 4; ++i) {
        const entity enemy = world.create_entity();
        const float start_x = i % 2 == 0 ? -4.0f : 4.0f;
        const float start_y = i < 2 ? -3.0f : 3.0f;

        world.add_component(enemy, transform{ .position = {.x = start_x, .y = start_y, .z = 0.0f} });
        world.add_component(enemy, collider{ .dimension = {.x = 1.5f, .y = 1.5f} });
        world.add_component(enemy, sprite{
            .tint = {.r = 0.9f, .g = 0.1f, .b = 0.2f, .a = 1.0f},
            .dimension = {.x = 1.5f, .y = 1.5f}
        });
        world.add_component(enemy, velocity{
            .direction = vec3f{.x = -start_x, .y = -start_y, .z = 0.0f}.unit(),
            .speed = 12.0f
        });
        world.add_component(enemy, body{ .imass = 0.1f, .bounciness = 1.0f });
    }
}

static void game_survival_update(registry& world, const float dt) {
    vec3f player_pos = {.x = 0.0f, .y = 0.0f, .z = 0.0f};
    for (const entity p : world.get_view<controller::player, transform>()) {
        player_pos = world.get_component<transform>(p).position;
        break;
    }

    for (const entity enemy : world.get_view<sprite, velocity, body, transform>()) {
        if (world.has_component<controller::player>(enemy)) continue;
        auto&[direction, speed] = world.get_component<velocity>(enemy);
        const auto& trans = world.get_component<transform>(enemy);

        speed += 1.0f * dt;
        if (speed > 20.0f) speed = 20.0f;

        const vec3f to_player = {
            .x = player_pos.x - trans.position.x,
            .y = player_pos.y - trans.position.y,
            .z = 0.0f
        };
        if (to_player.norm_sq() > 0.0f) {
            direction += to_player.unit() * (dt * 1.5f);
            direction.z = 0.0f;
            direction = direction.unit();
        }
    }
}

// ============================================================================
// ENTRY POINT
// ============================================================================

int main(const int argc, char* argv[]) {
    auto vessel = init(argc, argv, {
        .memory_size = 8 * MiB,
        .window_width = 1920,
        .window_height = 1080,
        .max_entities = 1024,
        .max_render_commands = 1024,
        .rewind_buffer_size = 4 * MiB,
        .save_state_slots = 4
    });

    vessel.set_frame_update([](registry& w, const float) {
        update_fps_hud(w);
        update_sandbox_plasma(w);
        update_sandbox_input_demo(w);
        update_dev_controls(w);
    });

    registry& world = vessel::get_world();
    world.register_component<controller::player>();
    world.register_component<hud_fps>();
    world.register_component<hud_prompt>();

    setup_world_backgrounds(world);
    setup_fps_hud(world);

    bool game_launched = false;
    if (argc > 1) {
        if (std::strcmp(argv[1], "sandbox") == 0) {
            game_sandbox_init(world);
            vessel.set_update(game_sandbox_update);
            game_launched = true;
        } else if (std::strcmp(argv[1], "kinetik") == 0) {
            game_kinetik_init(world);
            vessel.set_update(game_kinetik_update);
            game_launched = true;
        } else if (std::strcmp(argv[1], "survival") == 0) {
            game_survival_init(world);
            vessel.set_update(game_survival_update);
            game_launched = true;
        } else {
            SOUL_LOG_WARN("Unknown game: %s", argv[1]);
        }
    }

    if (!game_launched) {
        SOUL_LOG_INFO("Usage: %s [sandbox] [kinetik] [survival]", argv[0]);
        SOUL_LOG_INFO("No valid argument provided. Launching 'Sandbox' by default.");
        game_sandbox_init(world);
        vessel.set_update(game_sandbox_update);
    }

#ifndef NDEBUG
    vessel::print_memory();
#endif

    vessel.run();
    return 0;
}