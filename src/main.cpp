#include "soul.hpp"
#include "components.hpp"

using namespace soul;

namespace {
    struct hit_record {
        entity source = NULL_ENTITY;
        bool was_trigger = false;
    };

    struct demo_audio {
        asset sfx_hit = {};
        asset sfx_pick = {};
        asset sfx_shot = {};
    };
}

static asset create_radial_light_texture() {
    constexpr int32 SIZE = 64;
    uint32 pixels[SIZE * SIZE];
    for (int32 y = 0; y < SIZE; ++y) {
        for (int32 x = 0; x < SIZE; ++x) {
            const float nx = (static_cast<float>(x) + 0.5f) / static_cast<float>(SIZE) * 2.0f - 1.0f;
            const float ny = (static_cast<float>(y) + 0.5f) / static_cast<float>(SIZE) * 2.0f - 1.0f;
            const float d = std::sqrt(nx * nx + ny * ny);
            const float a = d < 1.0f ? (1.0f - d) * (1.0f - d) : 0.0f;
            pixels[y * SIZE + x] = (static_cast<uint32>(a * 255.0f) << 24) | 0x00FFFFFFu;
        }
    }
    return vessel::create_texture(SIZE, SIZE, pixels);
}

static void on_collision(registry& world, const event::collision& ev) {
    const bool a_player = world.has_component<controller::player>(ev.a);
    const bool b_player = world.has_component<controller::player>(ev.b);
    if (!a_player && !b_player) return;

    const entity player = a_player ? ev.a : ev.b;
    const entity other  = a_player ? ev.b : ev.a;
    const auto& audio = world.get_context<demo_audio>();
    const vec3f pos = world.get_component<transform>(other).position;

    auto& spr = world.get_component<sprite>(player);
    if (ev.is_trigger) {
        world.queue_destroy(other);
        spr.tint = {.r = 0.25f, .g = 0.9f, .b = 0.45f, .a = 1.0f};
        vessel::get_events().publish(event::sound{
            .params = { .sound = audio.sfx_pick, .spatial = true },
            .position = pos
        });
    } else {
        spr.tint = {.r = 0.95f, .g = 0.25f, .b = 0.25f, .a = 1.0f};
        vessel::get_events().publish(event::sound{
            .params = { .sound = audio.sfx_hit, .volume = 0.6f, .cooldown = 0.5f, .spatial = true },
            .position = pos
        });
    }
    vessel::get_timeline().push(hit_record{ .source = other, .was_trigger = ev.is_trigger });
}

static void setup_scene(registry& world) {
    // Background
    const entity bg = world.create_entity();
    world.add_component(bg, transform{ .position = {.x = 0.0f, .y = 0.0f, .z = -5.0f} });
    world.add_component(bg, sprite{
        .tint = {.r = 0.35f, .g = 0.35f, .b = 0.38f, .a = 1.0f},
        .dimension = {.x = 12.5f, .y = 9.375f}
    });

    // Audio handles
    const demo_audio audio{
        .sfx_hit  = vessel::load_sound("assets/incorrect.wav"),
        .sfx_pick = vessel::load_sound("assets/correct.wav"),
        .sfx_shot = vessel::load_sound("assets/flames.wav")
    };
    world.set_context(audio);
    vessel::get_events().subscribe<event::collision>(on_collision);

    // Player + 2-level hierarchy (turret -> muzzle) + non-rotating hp bar
    const entity player = world.create_entity();
    world.add_component(player, controller::player{});
    world.add_component(player, transform{});
    world.add_component(player, velocity{ .speed = 8.0f });
    world.add_component(player, collider{ .dimension = {.x = 1.0f, .y = 1.0f} });
    world.add_component(player, body{ .imass = 1.0f, .bounciness = 0.0f });
    world.add_component(player, listener{ .max_distance = 10.0f, .priority = 1 });
    world.add_component(player, sprite{
        .tint = {.r = 0.85f, .g = 0.55f, .b = 0.15f, .a = 1.0f},
        .dimension = {.x = 1.0f, .y = 1.0f}
    });

    const entity turret = world.create_entity();
    world.add_component(turret, transform{ .position = {.x = 0.55f, .y = 0.0f, .z = 0.5f} });
    world.add_component(turret, sprite{
        .tint = {.r = 0.9f, .g = 0.92f, .b = 0.95f, .a = 1.0f},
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

    // Moving solid obstacle + collectible trigger zone
    const entity obstacle = world.create_entity();
    world.add_component(obstacle, transform{ .position = {.x = 3.5f, .y = 0.0f, .z = 0.0f} });
    world.add_component(obstacle, velocity{ .direction = {.x = 0.0f, .y = 1.0f, .z = 0.0f}, .speed = 4.0f });
    world.add_component(obstacle, collider{ .dimension = {.x = 1.0f, .y = 3.0f} });
    world.add_component(obstacle, body{ .imass = 0.0f, .bounciness = 1.0f });
    world.add_component(obstacle, sprite{
        .tint = {.r = 0.25f, .g = 0.55f, .b = 0.95f, .a = 1.0f},
        .dimension = {.x = 1.0f, .y = 3.0f}
    });

    const entity zone = world.create_entity();
    world.add_component(zone, transform{ .position = {.x = -3.2f, .y = 0.0f, .z = -1.0f} });
    world.add_component(zone, collider{ .dimension = {.x = 1.8f, .y = 1.8f} });
    world.add_component(zone, trigger{});
    world.add_component(zone, sprite{
        .tint = {.r = 0.2f, .g = 0.9f, .b = 0.45f, .a = 0.35f},
        .dimension = {.x = 1.8f, .y = 1.8f}
    });

    // FBO 2D lighting attached to player
    const auto [lw, lh] = world.get_context<cfg::window>();
    const asset lightmap = vessel::create_render_target(static_cast<int32>(lw), static_cast<int32>(lh));
    vessel::configure_render_target(lightmap, {.r = 0.22f, .g = 0.24f, .b = 0.34f, .a = 1.0f}, true);

    const entity light = world.create_entity();
    world.add_component(light, transform{});
    world.add_component(light, canvas{ .texture = lightmap });
    world.add_component(light, material{ .blend = blend_mode::add, .filter = filter_mode::linear });
    world.add_component(light, sprite{
        .texture = create_radial_light_texture(),
        .tint = {.r = 1.0f, .g = 0.92f, .b = 0.78f, .a = 1.0f},
        .dimension = {.x = 6.5f, .y = 6.5f}
    });
    vessel::attach(light, player, hierarchy_flags::inherit_pos | hierarchy_flags::cascade_destroy);

    const entity light_overlay = world.create_entity();
    world.add_component(light_overlay, ui{});
    world.add_component(light_overlay, transform{ .position = {.x = 0.0f, .y = 0.0f, .z = 50.0f} });
    world.add_component(light_overlay, material{ .blend = blend_mode::mod, .filter = filter_mode::linear });
    world.add_component(light_overlay, sprite{
        .texture = lightmap,
        .dimension = {.x = static_cast<float>(lw), .y = static_cast<float>(lh)},
        .pivot = {.x = 0.0f, .y = 0.0f}
    });

    // World software cursor
    vessel::set_cursor_visible(false);
    const entity reticle = world.create_entity();
    world.add_component(reticle, cursor{});
    world.add_component(reticle, transform{ .position = {.x = 0.0f, .y = 0.0f, .z = 40.0f} });
    world.add_component(reticle, sprite{
        .tint = {.r = 1.0f, .g = 0.9f, .b = 0.2f, .a = 0.9f},
        .dimension = {.x = 0.22f, .y = 0.22f}
    });
}

static void on_fixed_update(registry& world, const float) {
    const auto [mx, my] = world.get_context<hid::mouse>().world_pos;
    for (const entity p : world.get_view<controller::player, transform>()) {
        auto& tr = world.get_component<transform>(p);
        tr.rotation.z = std::atan2(my - tr.position.y, mx - tr.position.x) * 57.2957795f;
        break;
    }
}

static void on_frame_update(registry& world, const float) {
    if (const auto& mouse = world.get_context<hid::mouse>(); is_pressed(mouse, mouse_button::left)) {
        const auto& audio = world.get_context<demo_audio>();
        vessel::get_events().publish(event::sound{
            .params = { .sound = audio.sfx_shot, .volume = 0.7f, .spatial = true },
            .position = {.x = mouse.world_pos.x, .y = mouse.world_pos.y, .z = 0.0f}
        });
    }
    if (vessel::is_key_pressed(key_code::escape)) {
        if (vessel::is_text_input_active()) vessel::stop_text_input();
        else vessel::exit();
    }

#if SOUL_DEVTOOLS
    if (vessel::is_text_input_active()) return;

    if (vessel::is_key_pressed(key_code::tab)) vessel::set_debug_overlay(!vessel::is_debug_overlay_enabled());
    if (vessel::is_key_pressed(key_code::t)) {
        for (const entity e : world.get_view<viewport, transform>()) {
            auto& vp = world.get_component<viewport>(e);
            vp.is_tracking = !vp.is_tracking;
            if (!vp.is_tracking) {
                auto& tr = world.get_component<transform>(e);
                tr.position.x = 0.0f;
                tr.position.y = 0.0f;
            }
        }
    }
    if (vessel::is_key_pressed(key_code::r)) vessel::set_rewinding(true);
    if (vessel::is_key_released(key_code::r)) vessel::set_rewinding(false);
    if (vessel::is_key_pressed(key_code::f1)) vessel::save_state(0);
    if (vessel::is_key_pressed(key_code::f2)) vessel::load_state(0);
    if (vessel::is_key_pressed(key_code::f11)) vessel::save_state_file("quicksave.soul");
    if (vessel::is_key_pressed(key_code::f12)) vessel::load_state_file("quicksave.soul");
    if (vessel::is_key_pressed(key_code::num_0)) vessel::set_time_scale(vessel::get_time_scale() > 0.0f ? 0.0f : 1.0f);
    if (vessel::is_key_pressed(key_code::num_1)) vessel::set_time_scale(vessel::get_time_scale() * 0.5f);
    if (vessel::is_key_pressed(key_code::num_2)) vessel::set_time_scale(vessel::get_time_scale() == 0.0f ? 1.0f : vessel::get_time_scale() * 2.0f);
    if (vessel::is_key_pressed(key_code::num_3)) vessel::set_rewind_speed(vessel::get_rewind_speed() * 0.5f);
    if (vessel::is_key_pressed(key_code::num_4)) vessel::set_rewind_speed(vessel::get_rewind_speed() * 2.0f);
#endif
}

int main(const int argc, char* argv[]) {
    auto vessel = init(argc, argv, {
        .win_flags = window_flags::fullscreen,
        .memory_size = 8 * MiB,
        .max_entities = 1024,
        .max_render_commands = 1024,
        .rewind_buffer_size = 4 * MiB,
        .save_state_slots = 4
    });

    config_store settings{};
    if (!vessel::load_config("settings.cfg", settings)) {
        kv::set_float(settings, "master_volume", 1.0f);
        kv::set_float(settings, "gamepad_deadzone", 0.15f);
        kv::set_bool(settings,  "debug_overlay", false);
        vessel::save_config("settings.cfg", settings);
    }
    vessel::set_master_volume(kv::get_float(settings, "master_volume", 1.0f));
    vessel::set_gamepad_deadzone(kv::get_float(settings, "gamepad_deadzone", 0.15f));
    vessel::set_debug_overlay(kv::get_bool(settings, "debug_overlay", false));

    registry& world = vessel::get_world();
    world.register_component<controller::player>();
    setup_scene(world);

    vessel.set_update(on_fixed_update);
    vessel.set_frame_update(on_frame_update);

#if SOUL_DEVTOOLS
    vessel::print_memory();
#endif

    vessel.run();

    kv::set_bool(settings, "debug_overlay", vessel::is_debug_overlay_enabled());
    vessel::save_config("settings.cfg", settings);
    return 0;
}