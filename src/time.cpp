#include "time.hpp"

namespace soul {

    static double get_inv_frequency() {
        static const double inv_freq = [] {
            const uint64 freq = void_time_get_frequency();
            return freq > 0 ? 1.0 / static_cast<double>(freq) : 0.0;
        }();
        return inv_freq;
    }

    // =========================================================================
    // soul::clock
    // =========================================================================
    clock::clock() {
        reset();
    }

    void clock::reset() {
        m_start = void_time_get_counter();
    }

    double clock::restart() {
        const uint64 now = void_time_get_counter();
        const uint64 diff = now - m_start;
        m_start = now;
        return static_cast<double>(diff) * get_inv_frequency();
    }

    double clock::elapsed() const {
        const uint64 now = void_time_get_counter();
        return static_cast<double>(now - m_start) * get_inv_frequency();
    }

    // =========================================================================
    // soul::frame_timer
    // =========================================================================
    void frame_timer::init(const uint32 target_fps, const float smoothing, const float max_dt, const float fixed_dt) {
        set_target_fps(target_fps);
        set_smoothing(smoothing);
        set_max_dt(max_dt);
        set_fixed_dt(fixed_dt);
        reset();
    }

    void frame_timer::reset() {
        const float saved_scale = m_metrics.time_scale;
        m_frame_clock.reset();
        m_fps_accum = 0.0;
        m_fps_frames = 0;
        m_prev_dt = 0.0f;
        m_unscaled_dt = 0.0f;
        m_has_prev = false;
        m_accumulator = 0.0f;
        m_metrics = time_metrics{};
        m_metrics.time_scale = saved_scale;
    }

    float frame_timer::tick() {
        if (m_target_dt > 0.0) {
            double remaining = m_target_dt - m_frame_clock.elapsed();
            while (remaining > 0.002) {
                const auto sleep_ms = static_cast<uint32>((remaining - 0.0015) * 1000.0);
                void_thread_sleep(sleep_ms > 0 ? sleep_ms : 1);
                remaining = m_target_dt - m_frame_clock.elapsed();
            }
            while (m_frame_clock.elapsed() < m_target_dt) {
            }
        }

        const double raw = m_frame_clock.restart();
        m_metrics.raw_dt = static_cast<float>(raw);
        m_metrics.frame_count++;

        m_fps_accum += raw;
        m_fps_frames++;
        if (m_fps_accum >= 0.25) {
            m_metrics.fps = static_cast<float>(m_fps_frames / m_fps_accum);
            m_metrics.frame_ms = static_cast<float>(m_fps_accum / m_fps_frames * 1000.0);
            m_fps_accum  = 0.0;
            m_fps_frames = 0;
        }

        float clamped = m_metrics.raw_dt;
        if (clamped > m_max_dt) {
            clamped = m_max_dt;
        }

        float processed = clamped;
        if (m_smoothing > 0.0f && m_has_prev) {
            processed = m_smoothing * m_prev_dt + (1.0f - m_smoothing) * clamped;
        }
        m_prev_dt = processed;
        m_has_prev = true;

        m_unscaled_dt = processed;

        m_metrics.dt = processed * m_metrics.time_scale;
        m_metrics.elapsed += static_cast<double>(m_metrics.dt);

        if (m_fixed_dt > 0.0f) {
            m_accumulator += m_metrics.dt;
            m_metrics.alpha = m_accumulator / m_fixed_dt;
        }

        return m_metrics.dt;
    }

    bool frame_timer::consume_fixed_step() {
        if (m_fixed_dt <= 0.0f || m_accumulator < m_fixed_dt) {
            return false;
        }
        m_accumulator -= m_fixed_dt;
        m_metrics.alpha = m_accumulator / m_fixed_dt;
        return true;
    }

    void frame_timer::set_target_fps(const uint32 fps) {
        m_target_dt = fps > 0 ? 1.0 / static_cast<double>(fps) : 0.0;
    }

    void frame_timer::set_smoothing(const float factor) {
        if (factor < 0.0f) m_smoothing = 0.0f;
        else if (factor > 0.95f) m_smoothing = 0.95f;
        else m_smoothing = factor;
    }

    void frame_timer::set_time_scale(const float scale) {
        if (scale < 0.0f) m_metrics.time_scale = 0.0f;
        else if (scale > 8.0f) m_metrics.time_scale = 8.0f;
        else m_metrics.time_scale = scale;
    }

    void frame_timer::set_max_dt(const float max_dt) {
        m_max_dt = max_dt > 0.0f ? max_dt : 0.05f;
    }

    void frame_timer::set_fixed_dt(const float fixed_dt) {
        m_fixed_dt = fixed_dt > 0.0f ? fixed_dt : 1.0f / 60.0f;
    }

}