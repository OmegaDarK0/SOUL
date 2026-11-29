#include <cmath>
#include <cstring>
#include "audio.hpp"
#include "components.hpp"
#include "memory.hpp"

namespace soul {

    namespace {
        constexpr float RAD_TO_DEG = 57.2957795f;
        constexpr uint32 MAX_COOLDOWN_ASSETS = 256;
        constexpr uint32 MAX_ACTIVE_ONESHOTS = 64;

        struct delayed_sound {
            sound_event ev;
            float delay_remaining = 0.0f;
        };

        struct active_oneshot {
            int32 channel = -1;
            float volume = 1.0f;
            float max_distance = 0.0f;
            vec3f position = {.x = 0.0f, .y = 0.0f, .z = 0.0f};
        };

        struct listener_info {
            vec3f position = {.x = 0.0f, .y = 0.0f, .z = 0.0f};
            float max_distance = 25.0f;
            float speed_of_sound = 0.0f;
            bool found = false;
        };

        float s_cooldowns[MAX_COOLDOWN_ASSETS] = {};

        delayed_sound* s_pending = nullptr;
        uint32 s_pending_cap = 0;
        uint32 s_pending_count = 0;

        active_oneshot s_oneshots[MAX_ACTIVE_ONESHOTS] = {};
        uint32 s_oneshot_count = 0;

        float s_music_vol = 1.0f;
        float s_music_start_vol = 1.0f;
        float s_music_target_vol = 1.0f;
        float s_music_fade_duration = 0.0f;
        float s_music_fade_elapsed = 0.0f;

        float clamp01(const float v) {
            if (v < 0.0f) return 0.0f;
            if (v > 1.0f) return 1.0f;
            return v;
        }

        listener_info find_listener(const registry& world) {
            listener_info info{};
            int32 best_priority = 0;
            for (const entity e : world.get_view<sound_listener, transform>()) {
                const auto& l = world.get_component<sound_listener>(e);
                if (!l.active) continue;
                if (!info.found || l.priority > best_priority) {
                    best_priority = l.priority;
                    info.position = world.get_component<transform>(e).position;
                    info.max_distance = l.max_distance > 0.0f ? l.max_distance : 25.0f;
                    info.speed_of_sound = l.speed_of_sound;
                    info.found = true;
                }
            }
            return info;
        }

        void apply_spatial(const int32 channel, const float base_volume, const vec3f& src_pos,
                           const listener_info& listener, const float max_dist) {
            const float dx = src_pos.x - listener.position.x;
            const float dy = src_pos.y - listener.position.y;
            const float dist = std::sqrt(dx * dx + dy * dy);

            if (dist >= max_dist) {
                void_audio_set_channel_volume(channel, 0.0f);
                void_audio_set_channel_position(channel, 0, 255);
                return;
            }

            void_audio_set_channel_volume(channel, clamp01(base_volume));

            if (dist < 0.001f) {
                void_audio_set_channel_position(channel, 0, 0);
                return;
            }
            
            auto angle = static_cast<int16>(std::atan2(dx, -dy) * RAD_TO_DEG);
            if (angle < 0) angle += 360;

            const float ratio = clamp01(dist / max_dist);
            const auto mixer_dist = static_cast<uint8>(ratio * 255.0f);
            void_audio_set_channel_position(channel, angle, mixer_dist);
        }

        int32 play_now(const asset_manager& assets, const sound_params& params,
                       const bool has_pos, const vec3f& pos, const listener_info& listener) {
            const VoidSound* snd = assets.get_sound(params.sound);
            if (snd == nullptr) return -1;

            const bool use_spatial = params.spatial && has_pos && listener.found;
            const float max_dist = params.max_distance > 0.0f ? params.max_distance : listener.max_distance;

            if (use_spatial) {
                const float dx = pos.x - listener.position.x;
                const float dy = pos.y - listener.position.y;
                if (dx * dx + dy * dy >= max_dist * max_dist) {
                    return -1;
                }
            }

            const int32 ch = void_audio_play_sound(snd);
            if (ch < 0) return -1;

            if (use_spatial) {
                apply_spatial(ch, params.volume, pos, listener, max_dist);
            } else {
                void_audio_set_channel_volume(ch, clamp01(params.volume));
            }
            return ch;
        }

        void stop_active_oneshots() {
            for (uint32 i = 0; i < s_oneshot_count; ++i) {
                if (s_oneshots[i].channel >= 0) {
                    void_audio_stop_channel(s_oneshots[i].channel);
                }
            }
            s_oneshot_count = 0;
        }

        void on_sound_event(registry& world, const sound_event& ev) {
            if (!ev.params.sound.is_valid() || s_pending == nullptr || s_pending_count >= s_pending_cap) return;

            if (ev.params.cooldown > 0.0f && ev.params.sound.id < MAX_COOLDOWN_ASSETS) {
                if (s_cooldowns[ev.params.sound.id] > 0.0f) return;
                s_cooldowns[ev.params.sound.id] = ev.params.cooldown;
            }

            float delay = 0.0f;
            if (ev.params.spatial) {
                if (const auto [position, max_distance, speed_of_sound, found] = find_listener(world); found && speed_of_sound > 0.0f) {
                    const float dx = ev.position.x - position.x;
                    const float dy = ev.position.y - position.y;
                    const float dist = std::sqrt(dx * dx + dy * dy);
                    if (const float max_dist = ev.params.max_distance > 0.0f ? ev.params.max_distance : max_distance; dist >= max_dist) return;
                    delay = dist / speed_of_sound;
                }
            }

            s_pending[s_pending_count++] = {.ev = ev, .delay_remaining = delay};
        }
    }

    void audio::init(const uint32 max_delayed_sounds, VoidArena* arena) {
        SOUL_ASSERT(max_delayed_sounds > 0);
        s_pending_cap = max_delayed_sounds;
        s_pending_count = 0;
        s_oneshot_count = 0;
        std::memset(s_cooldowns, 0, sizeof(s_cooldowns));
        s_pending = arena_make_array<delayed_sound>(max_delayed_sounds, arena);
        SOUL_ASSERT(s_pending != nullptr);
    }

    void audio::bind_events(event_bus& events) {
        events.subscribe<sound_event>(on_sound_event);
    }

    void audio::clear_pending() {
        s_pending_count = 0;
        stop_active_oneshots();
        std::memset(s_cooldowns, 0, sizeof(s_cooldowns));
    }

    void audio::play_music(const asset_manager& assets, const asset handle, const bool loop) {
        if (const VoidMusic* mus = assets.get_music(handle); mus != nullptr) {
            void_audio_play_music(mus, loop);
        }
    }

    void audio::stop_music() {
        void_audio_stop_music();
    }

    void audio::pause_music() {
        void_audio_pause_music();
    }

    void audio::resume_music() {
        void_audio_resume_music();
    }

    void audio::set_master_volume(const float volume) {
        void_audio_set_master_volume(clamp01(volume));
    }

    void audio::set_music_volume(const float volume) {
        s_music_vol = clamp01(volume);
        s_music_target_vol = s_music_vol;
        s_music_fade_duration = 0.0f;
        void_audio_set_music_volume(s_music_vol);
    }

    void audio::fade_music(const float target_volume, const float duration) {
        if (duration <= 0.0f) {
            set_music_volume(target_volume);
            return;
        }
        s_music_start_vol = s_music_vol;
        s_music_target_vol = clamp01(target_volume);
        s_music_fade_duration = duration;
        s_music_fade_elapsed = 0.0f;
    }

    void audio::stop_destroyed(registry& world) {
        for (const entity e : world.get_view<sound_emitter>()) {
            if (!world.is_pending_destroy(e)) continue;
            if (auto& em = world.get_component<sound_emitter>(e); em.channel >= 0) {
                void_audio_stop_channel(em.channel);
                em.channel = -1;
            }
        }
    }

    void audio::stop_all_emitters(registry& world) {
        stop_active_oneshots();
        for (const entity e : world.get_view<sound_emitter>()) {
            if (auto& em = world.get_component<sound_emitter>(e); em.channel >= 0) {
                void_audio_stop_channel(em.channel);
                em.channel = -1;
                em.timer = 0.0f;
            }
        }
    }

    void audio::reset_emitter_channels(registry& world) {
        for (const entity e : world.get_view<sound_emitter>()) {
            world.get_component<sound_emitter>(e).channel = -1;
        }
    }

    void audio::update(registry& world, const asset_manager& assets, const float dt) {
        if (s_music_fade_duration > 0.0f) {
            s_music_fade_elapsed += dt;
            const float t = clamp01(s_music_fade_elapsed / s_music_fade_duration);
            s_music_vol = s_music_start_vol + (s_music_target_vol - s_music_start_vol) * t;
            void_audio_set_music_volume(s_music_vol);
            if (t >= 1.0f) {
                s_music_fade_duration = 0.0f;
            }
        }

        const listener_info listener = find_listener(world);

        for (float& cd : s_cooldowns) {
            if (cd > 0.0f) {
                cd -= dt;
                if (cd < 0.0f) cd = 0.0f;
            }
        }

        uint32 i = 0;
        while (i < s_pending_count) {
            s_pending[i].delay_remaining -= dt;
            if (s_pending[i].delay_remaining <= 0.0f) {
                const auto&[params, position] = s_pending[i].ev;
                if (const int32 ch = play_now(assets, params, true, position, listener); ch >= 0 && params.spatial && s_oneshot_count < MAX_ACTIVE_ONESHOTS) {
                    s_oneshots[s_oneshot_count++] = {
                        .channel = ch,
                        .volume = params.volume,
                        .max_distance = params.max_distance,
                        .position = position
                    };
                }
                s_pending[i] = s_pending[--s_pending_count];
            } else {
                ++i;
            }
        }

        i = 0;
        while (i < s_oneshot_count) {
            if (!void_audio_is_channel_playing(s_oneshots[i].channel)) {
                s_oneshots[i] = s_oneshots[--s_oneshot_count];
                continue;
            }
            if (listener.found) {
                const float max_dist = s_oneshots[i].max_distance > 0.0f ? s_oneshots[i].max_distance : listener.max_distance;
                apply_spatial(s_oneshots[i].channel, s_oneshots[i].volume, s_oneshots[i].position, listener, max_dist);
            }
            ++i;
        }

        for (const entity e : world.get_view<sound_emitter>()) {
            auto& em = world.get_component<sound_emitter>(e);

            if (em.timer > 0.0f) {
                em.timer -= dt;
                if (em.timer < 0.0f) em.timer = 0.0f;
            }

            if (em.channel >= 0 && !void_audio_is_channel_playing(em.channel)) {
                em.channel = -1;
                if (em.loop) {
                    em.timer = em.params.cooldown;
                }
            }

            const bool has_pos = world.has_component<transform>(e);
            const vec3f pos = has_pos ? world.get_component<transform>(e).position : vec3f{};

            if (em.play) {
                if (em.channel < 0 && em.params.sound.is_valid()) {
                    if (em.timer <= 0.0f) {
                        em.channel = play_now(assets, em.params, has_pos, pos, listener);
                        if (!em.loop) {
                            em.play = false;
                            if (em.channel >= 0) {
                                em.timer = em.params.cooldown;
                            }
                        }
                    } else if (!em.loop) {
                        em.play = false;
                    }
                }
            } else if (em.channel >= 0 && em.loop) {
                void_audio_stop_channel(em.channel);
                em.channel = -1;
                em.timer = 0.0f;
            }

            if (em.channel >= 0 && em.params.spatial && has_pos && listener.found) {
                const float max_dist = em.params.max_distance > 0.0f ? em.params.max_distance : listener.max_distance;
                apply_spatial(em.channel, em.params.volume, pos, listener, max_dist);
            }
        }
    }

}