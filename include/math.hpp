#ifndef SOUL_MATH_HPP
#define SOUL_MATH_HPP

#include <cmath>
#include "souldef.hpp"

namespace soul {

    template <typename T>
    struct vec2 {
        T x = T(0);
        T y = T(0);

        constexpr T& operator[](const size_t i) { return i == 0 ? x : y; }
        constexpr const T& operator[](const size_t i) const { return i == 0 ? x : y; }

        constexpr vec2& operator+=(const vec2 v) { x += v.x; y += v.y; return *this; }
        constexpr vec2& operator-=(const vec2 v) { x -= v.x; y -= v.y; return *this; }
        constexpr vec2& operator*=(const vec2 v) { x *= v.x; y *= v.y; return *this; }
        constexpr vec2& operator/=(const vec2 v) { x /= v.x; y /= v.y; return *this; }
        constexpr vec2& operator+=(const T s) { x += s; y += s; return *this; }
        constexpr vec2& operator-=(const T s) { x -= s; y -= s; return *this; }
        constexpr vec2& operator*=(const T s) { x *= s; y *= s; return *this; }
        constexpr vec2& operator/=(const T s) { x /= s; y /= s; return *this; }
        constexpr vec2& operator++() { ++x; ++y; return *this; }
        constexpr vec2& operator--() { --x; --y; return *this; }

        [[nodiscard]] constexpr vec2 operator+(const vec2 v) const { return {.x = x + v.x, .y = y + v.y}; }
        [[nodiscard]] constexpr vec2 operator-(const vec2 v) const { return {.x = x - v.x, .y = y - v.y}; }
        [[nodiscard]] constexpr vec2 operator*(const vec2 v) const { return {.x = x * v.x, .y = y * v.y}; }
        [[nodiscard]] constexpr vec2 operator/(const vec2 v) const { return {.x = x / v.x, .y = y / v.y}; }
        [[nodiscard]] constexpr vec2 operator+(const T s) const { return {.x = x + s, .y = y + s}; }
        [[nodiscard]] constexpr vec2 operator-(const T s) const { return {.x = x - s, .y = y - s}; }
        [[nodiscard]] constexpr vec2 operator*(const T s) const { return {.x = x * s, .y = y * s}; }
        [[nodiscard]] constexpr vec2 operator/(const T s) const { return {.x = x / s, .y = y / s}; }
        [[nodiscard]] constexpr vec2 operator-() const { return {.x = -x, .y = -y}; }
        [[nodiscard]] constexpr bool operator==(const vec2&) const = default;

        [[nodiscard]] constexpr T dot(const vec2 v) const { return x * v.x + y * v.y; }
        [[nodiscard]] constexpr T norm_sq() const { return x * x + y * y; }
        [[nodiscard]] T norm() const { return std::sqrt(norm_sq()); }
        [[nodiscard]] T dist(const vec2 v) const { return (*this - v).norm(); }
        [[nodiscard]] vec2 unit() const {
            const T length = norm();
            if (length == T(0)) return {.x = T(0), .y = T(0)};
            return {.x = x / length, .y = y / length};
        }
    };

    using vec2d = vec2<double>;
    using vec2f = vec2<float>;
    using vec2i = vec2<int32>;
    using vec2u = vec2<uint32>;
    using vec2u8 = vec2<uint8>;

    template <typename T>
    struct vec3 {
        T x = T(0);
        T y = T(0);
        T z = T(0);

        constexpr T& operator[](const size_t i) { return i == 0 ? x : i == 1 ? y : z; }
        constexpr const T& operator[](const size_t i) const { return i == 0 ? x : i == 1 ? y : z; }

        constexpr vec3& operator+=(const vec3 v) { x += v.x; y += v.y; z += v.z; return *this; }
        constexpr vec3& operator-=(const vec3 v) { x -= v.x; y -= v.y; z -= v.z; return *this; }
        constexpr vec3& operator*=(const vec3 v) { x *= v.x; y *= v.y; z *= v.z; return *this; }
        constexpr vec3& operator/=(const vec3 v) { x /= v.x; y /= v.y; z /= v.z; return *this; }
        constexpr vec3& operator+=(const T s) { x += s; y += s; z += s; return *this; }
        constexpr vec3& operator-=(const T s) { x -= s; y -= s; z -= s; return *this; }
        constexpr vec3& operator*=(const T s) { x *= s; y *= s; z *= s; return *this; }
        constexpr vec3& operator/=(const T s) { x /= s; y /= s; z /= s; return *this; }
        constexpr vec3& operator++() { ++x; ++y; ++z; return *this; }
        constexpr vec3& operator--() { --x; --y; --z; return *this; }

        [[nodiscard]] constexpr vec3 operator+(const vec3 v) const { return {.x = x + v.x, .y = y + v.y, .z = z + v.z}; }
        [[nodiscard]] constexpr vec3 operator-(const vec3 v) const { return {.x = x - v.x, .y = y - v.y, .z = z - v.z}; }
        [[nodiscard]] constexpr vec3 operator*(const vec3 v) const { return {.x = x * v.x, .y = y * v.y, .z = z * v.z}; }
        [[nodiscard]] constexpr vec3 operator/(const vec3 v) const { return {.x = x / v.x, .y = y / v.y, .z = z / v.z}; }
        [[nodiscard]] constexpr vec3 operator+(const T s) const { return {.x = x + s, .y = y + s, .z = z + s}; }
        [[nodiscard]] constexpr vec3 operator-(const T s) const { return {.x = x - s, .y = y - s, .z = z - s}; }
        [[nodiscard]] constexpr vec3 operator*(const T s) const { return {.x = x * s, .y = y * s, .z = z * s}; }
        [[nodiscard]] constexpr vec3 operator/(const T s) const { return {.x = x / s, .y = y / s, .z = z / s}; }
        [[nodiscard]] constexpr vec3 operator-() const { return {.x = -x, .y = -y, .z = -z}; }
        [[nodiscard]] constexpr bool operator==(const vec3&) const = default;

        [[nodiscard]] constexpr T dot(const vec3 v) const { return x * v.x + y * v.y + z * v.z; }
        [[nodiscard]] constexpr T norm_sq() const { return x * x + y * y + z * z; }
        [[nodiscard]] T norm() const { return std::sqrt(norm_sq()); }
        [[nodiscard]] T dist(const vec3 v) const { return (*this - v).norm(); }
        [[nodiscard]] vec3 unit() const {
            const T length = norm();
            if (length == T(0)) return {.x = T(0), .y = T(0), .z = T(0)};
            return {.x = x / length, .y = y / length, .z = z / length};
        }
        [[nodiscard]] constexpr vec3 cross(const vec3 v) const {
            return {
                .x = y * v.z - z * v.y,
                .y = z * v.x - x * v.z,
                .z = x * v.y - y * v.x
            };
        }
    };

    using vec3d = vec3<double>;
    using vec3f = vec3<float>;
    using vec3i = vec3<int32>;
    using vec3u = vec3<uint32>;
    using vec3u8 = vec3<uint8>;

    template <typename T>
    struct vec4 {
        T x = T(0);
        T y = T(0);
        T z = T(0);
        T w = T(0);

        constexpr T& operator[](const size_t i) {
            return i == 0 ? x : i == 1 ? y : i == 2 ? z : w;
        }
        constexpr const T& operator[](const size_t i) const {
            return i == 0 ? x : i == 1 ? y : i == 2 ? z : w;
        }

        constexpr vec4& operator+=(const vec4 v) { x += v.x; y += v.y; z += v.z; w += v.w; return *this; }
        constexpr vec4& operator-=(const vec4 v) { x -= v.x; y -= v.y; z -= v.z; w -= v.w; return *this; }
        constexpr vec4& operator*=(const vec4 v) { x *= v.x; y *= v.y; z *= v.z; w *= v.w; return *this; }
        constexpr vec4& operator/=(const vec4 v) { x /= v.x; y /= v.y; z /= v.z; w /= v.w; return *this; }
        constexpr vec4& operator+=(const T s) { x += s; y += s; z += s; w += s; return *this; }
        constexpr vec4& operator-=(const T s) { x -= s; y -= s; z -= s; w -= s; return *this; }
        constexpr vec4& operator*=(const T s) { x *= s; y *= s; z *= s; w *= s; return *this; }
        constexpr vec4& operator/=(const T s) { x /= s; y /= s; z /= s; w /= s; return *this; }
        constexpr vec4& operator++() { ++x; ++y; ++z; ++w; return *this; }
        constexpr vec4& operator--() { --x; --y; --z; --w; return *this; }

        [[nodiscard]] constexpr vec4 operator+(const vec4 v) const { return {.x = x + v.x, .y = y + v.y, .z = z + v.z, .w = w + v.w}; }
        [[nodiscard]] constexpr vec4 operator-(const vec4 v) const { return {.x = x - v.x, .y = y - v.y, .z = z - v.z, .w = w - v.w}; }
        [[nodiscard]] constexpr vec4 operator*(const vec4 v) const { return {.x = x * v.x, .y = y * v.y, .z = z * v.z, .w = w * v.w}; }
        [[nodiscard]] constexpr vec4 operator/(const vec4 v) const { return {.x = x / v.x, .y = y / v.y, .z = z / v.z, .w = w / v.w}; }
        [[nodiscard]] constexpr vec4 operator+(const T s) const { return {.x = x + s, .y = y + s, .z = z + s, .w = w + s}; }
        [[nodiscard]] constexpr vec4 operator-(const T s) const { return {.x = x - s, .y = y - s, .z = z - s, .w = w - s}; }
        [[nodiscard]] constexpr vec4 operator*(const T s) const { return {.x = x * s, .y = y * s, .z = z * s, .w = w * s}; }
        [[nodiscard]] constexpr vec4 operator/(const T s) const { return {.x = x / s, .y = y / s, .z = z / s, .w = w / s}; }
        [[nodiscard]] constexpr vec4 operator-() const { return {.x = -x, .y = -y, .z = -z, .w = -w}; }
        [[nodiscard]] constexpr bool operator==(const vec4&) const = default;

        [[nodiscard]] constexpr T dot(const vec4 v) const { return x * v.x + y * v.y + z * v.z + w * v.w; }
        [[nodiscard]] constexpr T norm_sq() const { return x * x + y * y + z * z + w * w; }
        [[nodiscard]] T norm() const { return std::sqrt(norm_sq()); }
        [[nodiscard]] T dist(const vec4 v) const { return (*this - v).norm(); }
        [[nodiscard]] vec4 unit() const {
            const T length = norm();
            if (length == T(0)) return {.x = T(0), .y = T(0), .z = T(0), .w = T(0)};
            return {.x = x / length, .y = y / length, .z = z / length, .w = w / length};
        }
        [[nodiscard]] constexpr vec3<T> div_w() const {
            if (w == T(0)) return {T(0), T(0), T(0)};
            return {x / w, y / w, z / w};
        }
    };

    using vec4d = vec4<double>;
    using vec4f = vec4<float>;
    using vec4i = vec4<int32>;
    using vec4u = vec4<uint32>;
    using vec4u8 = vec4<uint8>;

    struct color {
        float r = 1.0f;
        float g = 1.0f;
        float b = 1.0f;
        float a = 1.0f;

        [[nodiscard]] constexpr bool operator==(const color&) const = default;
    };

    struct color_u8 {
        uint8 r = 255;
        uint8 g = 255;
        uint8 b = 255;
        uint8 a = 255;

        [[nodiscard]] constexpr bool operator==(const color_u8&) const = default;
    };

    template <typename T>
    struct mat3 {
        vec3<T> cols[3];

        constexpr vec3<T>& operator[](const size_t i) { return cols[i]; }
        constexpr const vec3<T>& operator[](const size_t i) const { return cols[i]; }

        static constexpr mat3 id() {
            return {{
                vec3<T>{T(1), T(0), T(0)},
                vec3<T>{T(0), T(1), T(0)},
                vec3<T>{T(0), T(0), T(1)}
            }};
        }

        [[nodiscard]] constexpr vec3<T> operator*(const vec3<T> v) const {
            return {
                cols[0].x * v.x + cols[1].x * v.y + cols[2].x * v.z,
                cols[0].y * v.x + cols[1].y * v.y + cols[2].y * v.z,
                cols[0].z * v.x + cols[1].z * v.y + cols[2].z * v.z
            };
        }
        [[nodiscard]] constexpr mat3 operator*(const mat3& m) const {
            return {{
                *this * m.cols[0],
                *this * m.cols[1],
                *this * m.cols[2]
            }};
        }
        [[nodiscard]] constexpr mat3 operator+(const mat3& m) const {
            return {{cols[0] + m.cols[0], cols[1] + m.cols[1], cols[2] + m.cols[2]}};
        }
        [[nodiscard]] constexpr mat3 operator-(const mat3& m) const {
            return {{cols[0] - m.cols[0], cols[1] - m.cols[1], cols[2] - m.cols[2]}};
        }
    };

    using mat3d = mat3<double>;
    using mat3f = mat3<float>;
    using mat3i = mat3<int32>;
    using mat3u = mat3<uint32>;

    template <typename T>
    struct mat4 {
        vec4<T> cols[4];

        constexpr vec4<T>& operator[](const size_t i) { return cols[i]; }
        constexpr const vec4<T>& operator[](const size_t i) const { return cols[i]; }

        static constexpr mat4 id() {
            return {{
                vec4<T>{T(1), T(0), T(0), T(0)},
                vec4<T>{T(0), T(1), T(0), T(0)},
                vec4<T>{T(0), T(0), T(1), T(0)},
                vec4<T>{T(0), T(0), T(0), T(1)}
            }};
        }

        [[nodiscard]] constexpr vec4<T> operator*(const vec4<T> v) const {
            return {
                cols[0].x * v.x + cols[1].x * v.y + cols[2].x * v.z + cols[3].x * v.w,
                cols[0].y * v.x + cols[1].y * v.y + cols[2].y * v.z + cols[3].y * v.w,
                cols[0].z * v.x + cols[1].z * v.y + cols[2].z * v.z + cols[3].z * v.w,
                cols[0].w * v.x + cols[1].w * v.y + cols[2].w * v.z + cols[3].w * v.w
            };
        }
        [[nodiscard]] constexpr mat4 operator*(const mat4& m) const {
            return {{
                *this * m.cols[0],
                *this * m.cols[1],
                *this * m.cols[2],
                *this * m.cols[3]
            }};
        }
        [[nodiscard]] constexpr mat4 operator+(const mat4& m) const {
            return {{cols[0] + m.cols[0], cols[1] + m.cols[1], cols[2] + m.cols[2], cols[3] + m.cols[3]}};
        }
        [[nodiscard]] constexpr mat4 operator-(const mat4& m) const {
            return {{cols[0] - m.cols[0], cols[1] - m.cols[1], cols[2] - m.cols[2], cols[3] - m.cols[3]}};
        }
    };

    using mat4d = mat4<double>;
    using mat4f = mat4<float>;
    using mat4i = mat4<int32>;
    using mat4u = mat4<uint32>;

}

#endif //SOUL_MATH_HPP