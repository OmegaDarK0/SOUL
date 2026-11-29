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
        none     = 0,
        playing  = 1u << 0,
        loop     = 1u << 1,
        finished = 1u << 2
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

    enum class log_level : uint8 {
        debug = 0,
        ok,
        info,
        warn,
        error,
        fatal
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

}

#endif //SOUL_DEF_HPP