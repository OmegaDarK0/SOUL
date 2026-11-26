#ifndef SOUL_UTILS_HPP
#define SOUL_UTILS_HPP

#include <algorithm>
#include "components.hpp"

namespace soul::utils {

    inline bool check_aabb(const vec3f& pos1, const vec3f& scale1, const size& s1,
                           const vec3f& pos2, const vec3f& scale2, const size& s2,
                           float& out_overlap_x, float& out_overlap_y,
                           float& out_dx, float& out_dy) {
        const float half_w1 = s1.dimension.x * scale1.x * 0.5f;
        const float half_h1 = s1.dimension.y * scale1.y * 0.5f;
        const float half_w2 = s2.dimension.x * scale2.x * 0.5f;
        const float half_h2 = s2.dimension.y * scale2.y * 0.5f;

        out_dx = pos1.x - pos2.x;
        out_dy = pos1.y - pos2.y;
        out_overlap_x = half_w1 + half_w2 - std::abs(out_dx);
        out_overlap_y = half_h1 + half_h2 - std::abs(out_dy);
        return out_overlap_x > 0.0f && out_overlap_y > 0.0f;
    }

    inline bool check_aabb(const transform& t1, const size& s1,
                           const transform& t2, const size& s2,
                           float& out_overlap_x, float& out_overlap_y,
                           float& out_dx, float& out_dy) {
        return check_aabb(t1.position, t1.scale, s1,
                          t2.position, t2.scale, s2,
                          out_overlap_x, out_overlap_y, out_dx, out_dy);
    }

    template <typename T>
    [[nodiscard]] constexpr uint8 float_to_u8(const T v) {
        const T clamped = std::clamp(v, T(0), T(1));
        return static_cast<uint8>(clamped * T(255));
    }

    [[nodiscard]] constexpr color_u8 to_u8(const color& c) {
        return {
            .r = float_to_u8(c.r),
            .g = float_to_u8(c.g),
            .b = float_to_u8(c.b),
            .a = float_to_u8(c.a)
        };
    }

    template <typename T>
    [[nodiscard]] constexpr vec2u8 to_u8(const vec2<T>& v) {
        return {.x = float_to_u8(v.x), .y = float_to_u8(v.y)};
    }

    template <typename T>
    [[nodiscard]] constexpr vec3u8 to_u8(const vec3<T>& v) {
        return {.x = float_to_u8(v.x), .y = float_to_u8(v.y), .z = float_to_u8(v.z)};
    }

    template <typename T>
    [[nodiscard]] constexpr vec4u8 to_u8(const vec4<T>& v) {
        return {.x = float_to_u8(v.x), .y = float_to_u8(v.y), .z = float_to_u8(v.z), .w = float_to_u8(v.w)};
    }

}

#endif //SOUL_UTILS_HPP