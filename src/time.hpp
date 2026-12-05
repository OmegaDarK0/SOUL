#ifndef SOUL_TIME_HPP
#define SOUL_TIME_HPP

#include "void.h"
#include "soul.hpp"

namespace soul {

    class frame_timer {
        clock m_frame_clock;
        double m_fps_accum = 0.0;
        uint32 m_fps_frames = 0;

        float m_max_dt = 0.05f;
        float m_smoothing = 0.0f;
        float m_prev_dt = 0.0f;
        bool m_has_prev = false;

        double m_target_dt = 0.0;
        float m_fixed_dt = 1.0f / 60.0f;
        float m_accumulator = 0.0f;

        float m_unscaled_dt = 0.0f;

        time_metrics m_metrics{};

    public:
        void init(uint32 target_fps = 0, float smoothing = 0.0f, float max_dt = 0.05f, float fixed_dt = 1.0f / 60.0f);
        void reset();

        float tick();

        bool consume_fixed_step();

        void set_target_fps(uint32 fps);
        void set_smoothing(float factor);
        void set_time_scale(float scale);
        void set_max_dt(float max_dt);
        void set_fixed_dt(float fixed_dt);
        void set_tick(const uint64 tick) { m_metrics.tick = tick; }
        void reset_accumulator() { m_accumulator = 0.0f; m_metrics.alpha = 0.0f; }

        [[nodiscard]] const time_metrics& metrics() const { return m_metrics; }
        [[nodiscard]] float dt() const { return m_metrics.dt; }
        [[nodiscard]] float raw_dt() const { return m_metrics.raw_dt; }
        [[nodiscard]] float fixed_dt() const { return m_fixed_dt; }
        [[nodiscard]] float unscaled_dt() const { return m_unscaled_dt; }
    };

}

#endif //SOUL_TIME_HPP