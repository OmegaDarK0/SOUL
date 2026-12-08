#ifndef SOUL_DEF_HPP
#define SOUL_DEF_HPP

#include <cinttypes>

namespace soul {

    using int8 = std::int8_t;
    using int16 = std::int16_t;
    using int32 = std::int32_t;
    using int64 = std::int64_t;

    using uint8 = std::uint8_t;
    using uint16 = std::uint16_t;
    using uint32 = std::uint32_t;
    using uint64 = std::uint64_t;

    using entity = uint32;
    using component = uint8;
    using signature = uint64;

    inline constexpr component MAX_COMPONENTS = 64;
    inline constexpr uint32 MAX_CONTEXTS = 32;
    inline constexpr entity NULL_ENTITY = 0xFFFFFFFFu;

    using event_type = uint16;

    inline constexpr uint32 MAX_EVENT_TYPES = 64;
    inline constexpr uint32 MAX_EVENT_SUBSCRIBERS = 16;
    inline constexpr uint64 MAX_EVENT_PAYLOAD = 56;

    using record_type = uint16;

    inline constexpr uint32 MAX_RECORD_TYPES = 64;
    inline constexpr uint64 MAX_RECORD_PAYLOAD = 48;

    // IEC Standards
#undef KiB
    inline constexpr uint64 KiB = 1024ULL;
#undef MiB
    inline constexpr uint64 MiB = 1024ULL * KiB;
#undef GiB
    inline constexpr uint64 GiB = 1024ULL * MiB;

    // SI Standards
#undef KB
    inline constexpr uint64 KB = 1000ULL;
#undef MB
    inline constexpr uint64 MB = 1000ULL * KB;
#undef GB
    inline constexpr uint64 GB = 1000ULL * MB;

    struct arena;
    struct window;

    struct asset {
        uint32 id = 0;
        uint32 generation = 0;

        [[nodiscard]] constexpr bool is_valid() const { return id != 0; }
        [[nodiscard]] constexpr bool operator==(const asset&) const = default;
    };

    enum class window_flags : uint32 {
        none = 0,
        fullscreen = 1u << 0,
        opengl = 1u << 1,
        shown = 1u << 2,
        hidden = 1u << 3,
        borderless = 1u << 4,
        resizable = 1u << 5,
        minimized = 1u << 6,
        maximized = 1u << 7,
        grabbed = 1u << 8
    };

    constexpr window_flags operator|(const window_flags a, const window_flags b) {
        return static_cast<window_flags>(static_cast<uint32>(a) | static_cast<uint32>(b));
    }

    constexpr window_flags operator&(const window_flags a, const window_flags b) {
        return static_cast<window_flags>(static_cast<uint32>(a) & static_cast<uint32>(b));
    }

    constexpr window_flags operator~(const window_flags a) {
        return static_cast<window_flags>(~static_cast<uint32>(a));
    }

    [[nodiscard]] constexpr bool has_flag(const window_flags value, const window_flags flag) {
        return (static_cast<uint32>(value) & static_cast<uint32>(flag)) != 0;
    }

    enum class render_flags : uint32 {
        none = 0,
        software = 1u << 0,
        accelerated = 1u << 1,
        present_vsync = 1u << 2,
        target_texture = 1u << 3
    };

    constexpr render_flags operator|(const render_flags a, const render_flags b) {
        return static_cast<render_flags>(static_cast<uint32>(a) | static_cast<uint32>(b));
    }

    constexpr render_flags operator&(const render_flags a, const render_flags b) {
        return static_cast<render_flags>(static_cast<uint32>(a) & static_cast<uint32>(b));
    }

    constexpr render_flags operator~(const render_flags a) {
        return static_cast<render_flags>(~static_cast<uint32>(a));
    }

    [[nodiscard]] constexpr bool has_flag(const render_flags value, const render_flags flag) {
        return (static_cast<uint32>(value) & static_cast<uint32>(flag)) != 0;
    }

    enum class flip_mode : uint8 {
        none = 0,
        horizontal = 1u << 0,
        vertical = 1u << 1,
        both = 3u
    };

    enum class blend_mode : uint8 {
        none = 0x00,
        blend = 0x01,
        add = 0x02,
        mod = 0x04,
        mul = 0x08,
        premul = 0x10,
        add_premul = 0x20
    };

    enum class filter_mode : uint8 {
        nearest = 0,
        linear = 1,
        best = 2
    };

    enum class animator_flags : uint8 {
        none = 0,
        playing = 1u << 0,
        loop = 1u << 1,
        finished = 1u << 2,
        ping_pong = 1u << 3,
        reversed = 1u << 4
    };

    constexpr animator_flags operator|(const animator_flags a, const animator_flags b) {
        return static_cast<animator_flags>(static_cast<uint8>(a) | static_cast<uint8>(b));
    }

    constexpr animator_flags operator&(const animator_flags a, const animator_flags b) {
        return static_cast<animator_flags>(static_cast<uint8>(a) & static_cast<uint8>(b));
    }

    constexpr animator_flags operator~(const animator_flags a) {
        return static_cast<animator_flags>(~static_cast<uint8>(a));
    }

    [[nodiscard]] constexpr bool has_flag(const animator_flags value, const animator_flags flag) {
        return (static_cast<uint8>(value) & static_cast<uint8>(flag)) != 0;
    }

    enum class hierarchy_flags : uint8 {
        none = 0,
        inherit_pos = 1u << 0,
        inherit_rot = 1u << 1,
        inherit_scale = 1u << 2,
        cascade_destroy = 1u << 3,
        all = inherit_pos | inherit_rot | inherit_scale | cascade_destroy
    };

    constexpr hierarchy_flags operator|(const hierarchy_flags a, const hierarchy_flags b) {
        return static_cast<hierarchy_flags>(static_cast<uint8>(a) | static_cast<uint8>(b));
    }

    constexpr hierarchy_flags operator&(const hierarchy_flags a, const hierarchy_flags b) {
        return static_cast<hierarchy_flags>(static_cast<uint8>(a) & static_cast<uint8>(b));
    }

    constexpr hierarchy_flags operator~(const hierarchy_flags a) {
        return static_cast<hierarchy_flags>(~static_cast<uint8>(a));
    }

    [[nodiscard]] constexpr bool has_flag(const hierarchy_flags value, const hierarchy_flags flag) {
        return (static_cast<uint8>(value) & static_cast<uint8>(flag)) != 0;
    }

    enum class log_level : uint8 {
        debug = 0,
        ok,
        info,
        warn,
        error,
        fatal
    };
    
    enum class dt_mode : uint8 {
        raw = 0,
        ema,
        trimmed
    };

    struct time_metrics {
        float raw_dt = 0.0f;
        float dt = 0.0f;
        float time_scale = 1.0f;
        float alpha = 0.0f;
        double elapsed = 0.0;
        float fps = 0.0f;
        float frame_ms = 0.0f;
        uint64 frame_count = 0;
        uint64 tick = 0;
    };

    inline constexpr uint32 MAX_GAMEPADS = 4;

    enum class key_code : uint8 {
        a = 0, b, c, d, e, f, g, h, i, j, k, l, m,
        n, o, p, q, r, s, t, u, v, w, x, y, z,
        num_0, num_1, num_2, num_3, num_4, num_5, num_6, num_7, num_8, num_9,
        up, down, left, right,
        space, enter, escape, tab, backspace,
        lshift, rshift, lctrl, rctrl, lalt, ralt,
        f1, f2, f3, f4, f5, f6, f7, f8, f9, f10, f11, f12
    };

    enum class mouse_button : uint8 {
        left = 1,
        middle = 2,
        right = 3,
        x1 = 4,
        x2 = 5
    };

    enum class gamepad_axis : uint8 {
        left_x = 0,
        left_y,
        right_x,
        right_y,
        trigger_left,
        trigger_right
    };

    enum class gamepad_button : uint8 {
        south = 0, // Xbox A / PS Cross / Steam Deck A
        east,      // Xbox B / PS Circle / Steam Deck B
        west,      // Xbox X / PS Square / Steam Deck X
        north,     // Xbox Y / PS Triangle / Steam Deck Y
        back,
        guide,
        start,
        left_stick,
        right_stick,
        left_shoulder,
        right_shoulder,
        dpad_up,
        dpad_down,
        dpad_left,
        dpad_right
    };

    inline constexpr uint32 MAX_SHARDS = 8;
    inline constexpr uint32 MAX_COMMANDS = 64;

    struct shard {
        uint32 id = 0;

        [[nodiscard]] constexpr bool is_valid() const { return id != 0; }
        [[nodiscard]] constexpr bool operator==(const shard&) const = default;
    };

    enum class shard_flags : uint32 {
        none = 0,
        hot_reload = 1u << 0,
        simulation = 1u << 1,
        tool = 1u << 2
    };

    constexpr shard_flags operator|(const shard_flags a, const shard_flags b) {
        return static_cast<shard_flags>(static_cast<uint32>(a) | static_cast<uint32>(b));
    }

    constexpr shard_flags operator&(const shard_flags a, const shard_flags b) {
        return static_cast<shard_flags>(static_cast<uint32>(a) & static_cast<uint32>(b));
    }

    [[nodiscard]] constexpr bool has_flag(const shard_flags value, const shard_flags flag) {
        return (static_cast<uint32>(value) & static_cast<uint32>(flag)) != 0;
    }

}

#endif //SOUL_DEF_HPP