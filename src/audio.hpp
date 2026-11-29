#ifndef SOUL_AUDIO_HPP
#define SOUL_AUDIO_HPP

#include "void.h"
#include "soul.hpp"
#include "asset.hpp"

namespace soul {

    struct audio {
        static void init(uint32 max_delayed_sounds, VoidArena* arena = nullptr);
        static void bind_events(event_bus& events);
        static void clear_pending();

        static void play_music(const asset_manager& assets, asset handle, bool loop = true);
        static void stop_music();
        static void pause_music();
        static void resume_music();
        static void set_master_volume(float volume);
        static void set_music_volume(float volume);
        static void fade_music(float target_volume, float duration);

        static void stop_destroyed(registry& world);
        static void stop_all_emitters(registry& world);
        static void reset_emitter_channels(registry& world);

        static void update(registry& world, const asset_manager& assets, float dt);
    };

}

#endif //SOUL_AUDIO_HPP