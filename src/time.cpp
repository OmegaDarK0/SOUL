#include <cmath>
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
    void frame_timer::init(const uint32 target_fps, const uint32 tick_rate,
                           const dt_mode mode, const float smoothing,
                           const bool snapping, const float max_dt) {
        set_target_fps(target_fps);
        set_tick_rate(tick_rate);
        set_dt_mode(mode);
        set_smoothing(smoothing);
        set_snapping(snapping);
        set_max_dt(max_dt);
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
        m_history_count = 0;
        m_history_head = 0;
        m_accumulator = 0.0;
        m_metrics = time_metrics{};
        m_metrics.time_scale = saved_scale;
    }

    double frame_timer::filter_dt(const double clamped) {
        if (m_dt_mode == dt_mode::ema) {
            double processed = clamped;
            if (m_smoothing > 0.0f && m_has_prev) {
                const auto s = static_cast<double>(m_smoothing);
                processed = s * static_cast<double>(m_prev_dt) + (1.0 - s) * clamped;
            }
            m_prev_dt = static_cast<float>(processed);
            m_has_prev = true;
            return processed;
        }

        if (m_dt_mode == dt_mode::trimmed) {
            m_history[m_history_head] = clamped;
            m_history_head = (m_history_head + 1) % HISTORY_SIZE;
            if (m_history_count < HISTORY_SIZE) {
                m_history_count++;
            }

            if (m_history_count < (TRIM_COUNT * 2 + 1)) {
                double sum = 0.0;
                for (uint32 i = 0; i < m_history_count; ++i) sum += m_history[i];
                return sum / static_cast<double>(m_history_count);
            }

            // Copy & insertion sort (11 doubles -> ~30 ns, zero allocation)
            double sorted[HISTORY_SIZE];
            for (uint32 i = 0; i < m_history_count; ++i) {
                sorted[i] = m_history[i];
            }
            for (uint32 i = 1; i < m_history_count; ++i) {
                const double key = sorted[i];
                uint32 j = i;
                while (j > 0 && sorted[j - 1] > key) {
                    sorted[j] = sorted[j - 1];
                    --j;
                }
                sorted[j] = key;
            }

            double sum = 0.0;
            const uint32 begin = TRIM_COUNT;
            const uint32 end = m_history_count - TRIM_COUNT;
            for (uint32 i = begin; i < end; ++i) {
                sum += sorted[i];
            }
            return sum / static_cast<double>(end - begin);
        }

        return clamped;
    }

    double frame_timer::snap_refresh_rate(const double dt) {
        static constexpr double STANDARD_RATES[] = {
            30.0, 60.0, 75.0, 90.0, 120.0, 144.0, 165.0, 240.0, 360.0
        };
        constexpr double SNAP_EPSILON = 0.00025; // ±0.25 ms window

        for (const double hz : STANDARD_RATES) {
            const double target = 1.0 / hz;
            if (std::fabs(dt - target) <= SNAP_EPSILON) {
                return target;
            }
        }
        return dt;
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

        double clamped = raw;
        if (clamped > static_cast<double>(m_max_dt)) {
            clamped = static_cast<double>(m_max_dt);
        }

        double processed = filter_dt(clamped);
        if (m_snapping) {
            processed = snap_refresh_rate(processed);
        }

        m_unscaled_dt = static_cast<float>(processed);

        const double scaled = processed * static_cast<double>(m_metrics.time_scale);
        m_metrics.dt = static_cast<float>(scaled);
        m_metrics.elapsed += scaled;

        if (m_fixed_dt > 0.0) {
            m_accumulator += scaled;
            // Resync micro floating-point undershoot when snapped cleanly to fixed_dt
            if (m_snapping && m_accumulator < m_fixed_dt && (m_fixed_dt - m_accumulator) < 1e-5) {
                m_accumulator = m_fixed_dt;
            }
            m_metrics.alpha = static_cast<float>(m_accumulator / m_fixed_dt);
        }

        return m_metrics.dt;
    }

    bool frame_timer::consume_fixed_step() {
        if (m_fixed_dt <= 0.0 || m_accumulator < m_fixed_dt) {
            return false;
        }
        m_accumulator -= m_fixed_dt;
        if (m_accumulator < 1e-7) {
            m_accumulator = 0.0;
        }
        m_metrics.alpha = static_cast<float>(m_accumulator / m_fixed_dt);
        return true;
    }

    void frame_timer::set_target_fps(const uint32 fps) {
        m_target_dt = fps > 0 ? 1.0 / static_cast<double>(fps) : 0.0;
    }

    void frame_timer::set_tick_rate(const uint32 hz) {
        m_fixed_dt = hz > 0 ? 1.0 / static_cast<double>(hz) : 1.0 / 60.0;
    }

    void frame_timer::set_dt_mode(const dt_mode mode) {
        m_dt_mode = mode;
        m_has_prev = false;
        m_history_count = 0;
        m_history_head = 0;
    }

    void frame_timer::set_smoothing(const float factor) {
        if (factor < 0.0f) m_smoothing = 0.0f;
        else if (factor > 0.95f) m_smoothing = 0.95f;
        else m_smoothing = factor;
    }

    void frame_timer::set_snapping(const bool enabled) {
        m_snapping = enabled;
    }

    void frame_timer::set_time_scale(const float scale) {
        if (scale < 0.0f) m_metrics.time_scale = 0.0f;
        else if (scale > 8.0f) m_metrics.time_scale = 8.0f;
        else m_metrics.time_scale = scale;
    }

    void frame_timer::set_max_dt(const float max_dt) {
        m_max_dt = max_dt > 0.0f ? max_dt : 0.05f;
    }

    void frame_timer::set_fixed_dt(const double fixed_dt) {
        m_fixed_dt = fixed_dt > 0.0 ? fixed_dt : 1.0 / 60.0;
    }

}