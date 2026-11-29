#ifndef SOUL_RANDOM_HPP
#define SOUL_RANDOM_HPP

#include "math.hpp"

namespace soul {

    // Pure POD state for PCG32 (XSH-RR 64/32) — 16 bytes, trivially copyable & snapshottable.
    struct rng {
        uint64 state = 0ULL;
        uint64 inc = 1ULL; // Must always remain odd (stream selector)
    };

    // ========================================================================
    // DETERMINISTIC PRNG (PCG32)
    // ========================================================================

    namespace random {

        [[nodiscard]] inline uint32 next_u32(rng& r) {
            const uint64 old_state = r.state;
            r.state = old_state * 6364136223846793005ULL + (r.inc | 1ULL);
            const auto xorshifted = static_cast<uint32>(((old_state >> 18u) ^ old_state) >> 27u);
            const auto rot = static_cast<uint32>(old_state >> 59u);
            return (xorshifted >> rot) | (xorshifted << ((32u - rot) & 31u));
        }

        [[nodiscard]] inline rng seed(const uint64 init_state, const uint64 stream_seq = 1ULL) {
            rng r{};
            r.state = 0ULL;
            r.inc = (stream_seq << 1u) | 1ULL;
            (void)next_u32(r);
            r.state += init_state;
            (void)next_u32(r);
            return r;
        }

        // Unbiased uniform uint32 in [0, bound)
        [[nodiscard]] inline uint32 next_bounded(rng& r, const uint32 bound) {
            if (bound == 0u) return 0u;
            const uint32 threshold = (~bound + 1u) % bound;
            for (;;) {
                if (const uint32 v = next_u32(r); v >= threshold) return v % bound;
            }
        }

        // Uniform float in [0.0f, 1.0f) using 24-bit mantissa precision
        [[nodiscard]] inline float next_float(rng& r) {
            constexpr float INV_24 = 1.0f / 16777216.0f;
            return static_cast<float>(next_u32(r) >> 8u) * INV_24;
        }

        // Uniform float in [min_val, max_val)
        [[nodiscard]] inline float range(rng& r, const float min_val, const float max_val) {
            return min_val + next_float(r) * (max_val - min_val);
        }

        // Inclusive uniform int32 in [min_val, max_val]
        [[nodiscard]] inline int32 range(rng& r, const int32 min_val, const int32 max_val) {
            if (min_val >= max_val) return min_val;
            const uint64 span = static_cast<uint64>(static_cast<int64>(max_val) - static_cast<int64>(min_val)) + 1ULL;
            if (span >= 0x100000000ULL) {
                return static_cast<int32>(next_u32(r));
            }
            return min_val + static_cast<int32>(next_bounded(r, static_cast<uint32>(span)));
        }

        [[nodiscard]] inline bool chance(rng& r, const float probability) {
            return next_float(r) < probability;
        }

        [[nodiscard]] inline vec2f unit_vec2(rng& r) {
            constexpr float TWO_PI = 6.28318530718f;
            const float angle = next_float(r) * TWO_PI;
            return {.x = std::cos(angle), .y = std::sin(angle)};
        }

    }

    // ========================================================================
    // COHERENT NOISE (Stateless, Thread-Safe Perlin 1D/2D & fBm)
    // ========================================================================

    namespace noise {

        namespace detail {
            [[nodiscard]] constexpr float fade(const float t) {
                return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
            }

            [[nodiscard]] constexpr float lerp(const float a, const float b, const float t) {
                return a + t * (b - a);
            }

            [[nodiscard]] constexpr uint32 hash1d(const int32 x, const uint32 seed) {
                uint32 h = static_cast<uint32>(x) * 374761393u + seed * 668265263u;
                h = (h ^ (h >> 13u)) * 1274126177u;
                return h ^ (h >> 16u);
            }

            [[nodiscard]] constexpr uint32 hash2d(const int32 x, const int32 y, const uint32 seed) {
                uint32 h = static_cast<uint32>(x) * 374761393u
                         + static_cast<uint32>(y) * 668265263u
                         + seed * 2147483647u;
                h = (h ^ (h >> 13u)) * 1274126177u;
                return h ^ (h >> 16u);
            }

            [[nodiscard]] constexpr float grad1d(const uint32 h, const float dx) {
                const float slope = static_cast<float>(h & 0xFFFFu) * (2.0f / 65535.0f) - 1.0f;
                return slope * dx;
            }

            [[nodiscard]] constexpr float grad2d(const uint32 h, const float dx, const float dy) {
                switch (h & 7u) {
                    case 0u: return  dx + dy;
                    case 1u: return -dx + dy;
                    case 2u: return  dx - dy;
                    case 3u: return -dx - dy;
                    case 4u: return  dx;
                    case 5u: return -dx;
                    case 6u: return  dy;
                    default: return -dy;
                }
            }
        }

        // 1D gradient noise in [-1.0f, 1.0f] (ideal for organic camera shake / flicker)
        [[nodiscard]] inline float perlin1d(const float x, const uint32 seed = 0u) {
            const float fx_floor = std::floor(x);
            const auto ix = static_cast<int32>(fx_floor);
            const float fx = x - fx_floor;
            const float u = detail::fade(fx);

            const float n0 = detail::grad1d(detail::hash1d(ix, seed), fx);
            const float n1 = detail::grad1d(detail::hash1d(ix + 1, seed), fx - 1.0f);
            return detail::lerp(n0, n1, u) * 2.0f;
        }

        // 2D gradient noise in [-1.0f, 1.0f]
        [[nodiscard]] inline float perlin2d(const float x, const float y, const uint32 seed = 0u) {
            const float fx_floor = std::floor(x);
            const float fy_floor = std::floor(y);
            const auto ix = static_cast<int32>(fx_floor);
            const auto iy = static_cast<int32>(fy_floor);
            const float fx = x - fx_floor;
            const float fy = y - fy_floor;

            const float u = detail::fade(fx);
            const float v = detail::fade(fy);

            const float n00 = detail::grad2d(detail::hash2d(ix,     iy,     seed), fx,        fy);
            const float n10 = detail::grad2d(detail::hash2d(ix + 1, iy,     seed), fx - 1.0f, fy);
            const float n01 = detail::grad2d(detail::hash2d(ix,     iy + 1, seed), fx,        fy - 1.0f);
            const float n11 = detail::grad2d(detail::hash2d(ix + 1, iy + 1, seed), fx - 1.0f, fy - 1.0f);

            const float nx0 = detail::lerp(n00, n10, u);
            const float nx1 = detail::lerp(n01, n11, u);
            return detail::lerp(nx0, nx1, v);
        }

        // 2D Fractal Brownian Motion in [-1.0f, 1.0f]
        [[nodiscard]] inline float fbm2d(const float x, const float y, const uint32 seed = 0u,
                                         const uint32 octaves = 4u, const float lacunarity = 2.0f,
                                         const float gain = 0.5f) {
            float sum = 0.0f;
            float amp = 1.0f;
            float freq = 1.0f;
            float norm = 0.0f;

            for (uint32 i = 0u; i < octaves; ++i) {
                sum += perlin2d(x * freq, y * freq, seed + i * 1013u) * amp;
                norm += amp;
                freq *= lacunarity;
                amp *= gain;
            }
            return norm > 0.0f ? sum / norm : 0.0f;
        }

        // Normalized [0.0f, 1.0f] fBm convenience helper (useful for heightmaps / procedural textures)
        [[nodiscard]] inline float fbm2d_01(const float x, const float y, const uint32 seed = 0u,
                                            const uint32 octaves = 4u, const float lacunarity = 2.0f,
                                            const float gain = 0.5f) {
            const float v = fbm2d(x, y, seed, octaves, lacunarity, gain) * 0.5f + 0.5f;
            if (v < 0.0f) return 0.0f;
            if (v > 1.0f) return 1.0f;
            return v;
        }

    }

}

#endif //SOUL_RANDOM_HPP