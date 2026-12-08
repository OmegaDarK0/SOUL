#ifndef SOUL_TIME_HPP
#define SOUL_TIME_HPP

#include "void.h"
#include "soul.hpp"

namespace soul {

    class frame_timer {
        static constexpr uint32 HISTORY_SIZE = 11;
        static constexpr uint32 TRIM_COUNT   = 2;

        clock m_frame_clock;
        double m_fps_accum = 0.0;
        uint32 m_fps_frames = 0;

        float m_max_dt = 0.05f;
        dt_mode m_dt_mode = dt_mode::raw;
        float m_smoothing = 0.0f;
        bool m_snapping = false;

        float m_prev_dt = 0.0f;
        bool m_has_prev = false;

        double m_history[HISTORY_SIZE] = {};
        uint32 m_history_count = 0;
        uint32 m_history_head = 0;

        double m_target_dt = 0.0;
        double m_fixed_dt = 1.0 / 60.0;
        double m_accumulator = 0.0;

        float m_unscaled_dt = 0.0f;

        time_metrics m_metrics{};

        double filter_dt(double clamped);
        static double snap_refresh_rate(double dt);

    public:
        void init(uint32 target_fps = 0,
                  uint32 tick_rate = 60,
                  dt_mode mode = dt_mode::raw,
                  float smoothing = 0.0f,
                  bool snapping = false,
                  float max_dt = 0.05f);
        void reset();

        float tick();
        bool consume_fixed_step();

        void set_target_fps(uint32 fps);
        void set_tick_rate(uint32 hz);
        void set_dt_mode(dt_mode mode);
        void set_smoothing(float factor);
        void set_snapping(bool enabled);
        void set_time_scale(float scale);
        void set_max_dt(float max_dt);
        void set_fixed_dt(double fixed_dt);
        void set_tick(const uint64 tick) { m_metrics.tick = tick; }
        void reset_accumulator() { m_accumulator = 0.0; m_metrics.alpha = 0.0f; }

        [[nodiscard]] const time_metrics& metrics() const { return m_metrics; }
        [[nodiscard]] float dt() const { return m_metrics.dt; }
        [[nodiscard]] float raw_dt() const { return m_metrics.raw_dt; }
        [[nodiscard]] float fixed_dt() const { return static_cast<float>(m_fixed_dt); }
        [[nodiscard]] float unscaled_dt() const { return m_unscaled_dt; }
    };

}

#endif //SOUL_TIME_HPP