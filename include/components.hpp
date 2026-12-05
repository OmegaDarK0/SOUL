#ifndef SOUL_COMPONENTS_HPP
#define SOUL_COMPONENTS_HPP

#include <cstdio>
#include <cstdarg>
#include <cstring>
#include "math.hpp"

// ============================================================================
// SOUL ECS — DATA-ORIENTED DESIGN (DOD) COMPONENT GUIDELINES
// ============================================================================
// 1. PURE POD DATA ONLY:
//    Components must be trivially copyable structs with ZERO member functions.
//    All behavior belongs in systems; convenience helpers live as free inline
//    functions outside component structs.
//
// 2. HOT / COLD SPLITTING:
//    Keep hot components minimal and cache-dense. Move rare or optional
//    attributes into separate cold components so standard entities never pay
//    their memory/bandwidth cost.
//
// 3. ZERO-BYTE TAGS OVER BOOLEANS:
//    Prefer empty tag structs over per-entity boolean flags whenever a state
//    changes which system pass processes the entity. Tags enable O(1) bitmask
//    filtering in registry::get_view().
//
// 4. COMPACT TYPES & BITFLAGS:
//    Use the smallest exact-width integer that fits the domain and pack
//    related booleans into bitflags. Order fields from largest to smallest
//    alignment to minimize struct padding.
//
// 5. SIGNATURE BUDGET (MAX_COMPONENTS = 64):
//    Do not split structs down to single fields when those fields are always
//    read together or belong to singleton entities. Keep engine components
//    lean so game modules retain most of the 64-bit signature space.
//
// 6. ENGINE-GENERIC PRIMITIVES ONLY:
//    Never hardcode gameplay-specific concepts inside SOUL. Compose them from
//    generic primitives or define them in game code.
// ============================================================================

namespace soul {

    // ========================================================================
    // REGISTRY CONTEXTS (Global singletons stored via registry::set_context)
    // ========================================================================

    namespace cfg {
        struct window {
            uint32 logic_width  = 0;
            uint32 logic_height = 0;
        };

        struct physics {
            float world_width  = 0.0f;
            float world_height = 0.0f;
        };
    }

    namespace controller {
        struct player {};
    }

    // ========================================================================
    // CAMERA & SPATIAL CORE
    // ========================================================================

    // Attached to a camera entity alongside transform (typically 1 per world).
    struct viewport {
        float ppu = 1.0f;
        bool  is_tracking = false;
    };

    // Hot spatial state: always accessed together by physics, collision, and render.
    struct transform {
        vec3f position = {.x = 0.0f, .y = 0.0f, .z = 0.0f};
        vec3f rotation = {.x = 0.0f, .y = 0.0f, .z = 0.0f};
        vec3f scale = {.x = 1.0f, .y = 1.0f, .z = 1.0f};
    };

    // Cold: local-space offset relative to relationship::parent.
    // Systems continue reading world-space `transform`, updated by hierarchy::update.
    struct local_transform {
        vec3f position = {.x = 0.0f, .y = 0.0f, .z = 0.0f};
        vec3f rotation = {.x = 0.0f, .y = 0.0f, .z = 0.0f};
        vec3f scale = {.x = 1.0f, .y = 1.0f, .z = 1.0f};
    };

    // Cold: intrusive scene-graph links (zero allocation, trivially snapshottable).
    struct relationship {
        entity parent = NULL_ENTITY;
        entity first_child  = NULL_ENTITY;
        entity next_sibling = NULL_ENTITY;
        entity prev_sibling = NULL_ENTITY;
        hierarchy_flags flags = hierarchy_flags::all;
    };

    // Linear motion integrated every tick by physics::update.
    struct velocity {
        vec3f direction = {.x = 0.0f, .y = 0.0f, .z = 0.0f};
        float speed = 0.0f;
    };

    // ========================================================================
    // COLLISION & RIGID BODY COMPOSITION
    // ========================================================================
    // Compose physics behavior via orthogonal components:
    //   - collider + body            : Solid obstacle (static if imass == 0, dynamic if > 0)
    //   - collider + trigger         : Non-blocking sensor / ghost zone (emits collision_event)
    //   - collider + body + velocity : Moving solid constrained by world bounds
    //   - collider + trigger + vel.  : Moving sensor (e.g. piercing projectile)
    // Note: body and trigger are mutually exclusive; if both exist, trigger takes precedence.

    // AABB extent in world units (registers the entity in the spatial hash grid).
    struct collider {
        vec2f dimension = {.x = 1.0f, .y = 1.0f};
    };

    // Solid response properties (imass = 0.0f means infinite mass / immovable).
    struct body {
        float imass = 1.0f;
        float bounciness = 0.0f;
    };

    // Tag: marks a collider as a non-solid trigger volume (no physical push/bounce).
    struct trigger {};

    // ========================================================================
    // 2D RENDERING & ANIMATION
    // ========================================================================

    // Hot visual representation (kept lean; optional traits live in cold components below).
    struct sprite {
        asset texture = {};
        color tint = {.r = 1.0f, .g = 1.0f, .b = 1.0f, .a = 1.0f};
        vec2f dimension = {.x = 1.0f, .y = 1.0f};
        vec2f offset = {.x = 0.0f, .y = 0.0f};
        vec2f pivot = {.x = 0.5f, .y = 0.5f};
        flip_mode flip = flip_mode::none;
    };

    // Tag: renders in logical screen-space pixels (HUD) instead of camera world-space.
    struct screen_space {};

    // Tag: skips entity during world, UI, and debug rendering passes.
    struct hidden {};

    // Tag: snaps transform.position to mouse screen_pos (with screen_space) or world_pos (without).
    struct software_cursor {};

    // Cold: source sub-rectangle in texture pixels (x, y, z = width, w = height).
    // When z <= 0 or w <= 0, the entire texture is sampled.
    struct sprite_region {
        vec4i rect = {};
    };

    // Cold: overrides default blend (blend) and sampling filter (nearest).
    struct render_state {
        blend_mode blend = blend_mode::blend;
        filter_mode filter = filter_mode::nearest;
    };

    // Cold: camera scroll multiplier for world-space layers (default 1.0, 1.0 when absent).
    struct parallax {
        vec2f factor = {.x = 1.0f, .y = 1.0f};
    };

    // Cold: routes this entity's rendering into an offscreen FBO instead of the main window.
    struct render_target {
        asset texture = {};
    };

    // Cold: frame-based spritesheet state updated by animation::update into sprite_region.
    struct animator {
        float frame_duration = 0.1f;
        float elapsed = 0.0f;
        uint16 frame_width = 0;
        uint16 frame_height = 0;
        uint16 columns = 1;
        uint16 start_frame = 0;
        uint16 frame_count = 1;
        uint16 current_frame = 0;
        animator_flags flags = animator_flags::playing | animator_flags::loop;
    };

    // ========================================================================
    // BITMAP TYPOGRAPHY
    // ========================================================================

    enum class text_align : uint8 {
        left = 0,
        center = 1,
        right = 2
    };

    struct bitmap_font {
        asset texture = {};
        uint16 glyph_width = 8;
        uint16 glyph_height = 8;
        uint16 columns = 16;
        uint8 first_char = 32; // ' '
        uint8 last_char = 126; // '~'
    };

    // Pure POD text buffer (combine with screen_space / hidden / render_state / parallax).
    struct text {
        static constexpr uint32 MAX_LENGTH = 128;

        char content[MAX_LENGTH] = {};
        bitmap_font font = {};
        color tint = {.r = 1.0f, .g = 1.0f, .b = 1.0f, .a = 1.0f};
        vec2f offset = {.x = 0.0f, .y = 0.0f};
        float scale = 1.0f;
        float letter_spacing = 0.0f;
        float line_spacing = 2.0f;
        text_align align = text_align::left;
    };

    // Free helpers for text manipulation (kept outside struct text to preserve pure POD design).
    inline void set_text(text& dst, const char* str) {
        if (str == nullptr) {
            dst.content[0] = '\0';
            return;
        }
        std::strncpy(dst.content, str, text::MAX_LENGTH - 1);
        dst.content[text::MAX_LENGTH - 1] = '\0';
    }

    inline void format_text(text& dst, const char* fmt, ...) {
        va_list args;
        va_start(args, fmt);
        std::vsnprintf(dst.content, text::MAX_LENGTH, fmt, args);
        va_end(args);
    }

    // ========================================================================
    // AUDIO (2D Spatialization & Propagation)
    // ========================================================================

    // Listener attached to camera or player (highest active priority wins).
    struct sound_listener {
        float max_distance = 25.0f;
        float speed_of_sound = 0.0f; // 0 = instantaneous propagation
        int32 priority = 0;
        bool active = true;
    };

    // Shared playback parameters between persistent emitters and one-shot events.
    struct sound_params {
        asset sound = {};
        float volume = 1.0f;
        float max_distance = 0.0f; // 0 = inherit listener max_distance
        float cooldown = 0.0f;
        bool spatial = true;
    };

    // Persistent audio source bound to an entity's transform.
    struct sound_emitter {
        sound_params params = {};
        float timer = 0.0f;
        int32 channel = -1;
        bool loop = false;
        bool play = false;
    };

    // ========================================================================
    // EVENT BUS PAYLOADS (PODs <= MAX_EVENT_PAYLOAD = 56 bytes)
    // ========================================================================

    struct collision_event {
        entity a = NULL_ENTITY;
        entity b = NULL_ENTITY;
        vec2f normal = {.x = 0.0f, .y = 0.0f};
        float penetration = 0.0f;
        bool is_trigger = false;
    };

    struct sound_event {
        sound_params params = {};
        vec3f position = {.x = 0.0f, .y = 0.0f, .z = 0.0f};
    };

    // ========================================================================
    // INPUT DEVICE CONTEXTS (Updated every frame, non-snapshottable PODs)
    // ========================================================================

    struct mouse_state {
        vec2f screen_pos = {.x = 0.0f, .y = 0.0f};  // Logical pixels [0..logic_width, 0..logic_height]
        vec2f world_pos   {.x = 0.0f, .y = 0.0f};   // World units via active camera viewport
        vec2f delta = {.x = 0.0f, .y = 0.0f};       // Screen-space movement since previous frame
        vec2f wheel = {.x = 0.0f, .y = 0.0f};       // Scroll delta this frame
        uint8 buttons_down     = 0;
        uint8 buttons_pressed  = 0;
        uint8 buttons_released = 0;
    };

    struct gamepad_state {
        vec2f left_stick = {.x = 0.0f, .y = 0.0f};  // Radial deadzone normalized [-1..1]
        vec2f right_stick = {.x = 0.0f, .y = 0.0f}; // Radial deadzone normalized [-1..1]
        float left_trigger = 0.0f;                  // Normalized [0..1]
        float right_trigger = 0.0f;                 // Normalized [0..1]
        uint16 buttons_down = 0;
        uint16 buttons_pressed = 0;
        uint16 buttons_released = 0;
        bool connected = false;
    };

    struct gamepads_state {
        gamepad_state slots[MAX_GAMEPADS] = {};
        int32 active_index = -1; // Most recently active connected gamepad (-1 if none)
    };

    struct text_input_state {
        static constexpr uint32 MAX_FRAME_BYTES = 64;

        char buffer[MAX_FRAME_BYTES] = {}; // UTF-8 bytes received this frame (null-terminated)
        uint8 length = 0;
        bool active = false;
        bool backspace = false;
        bool submit = false;
    };

    // Free POD query helpers (no member functions on components/contexts)
    [[nodiscard]] constexpr bool is_down(const mouse_state& m, const mouse_button btn) {
        const auto bit = static_cast<uint8>(btn);
        return bit > 0 && (m.buttons_down & (1u << (bit - 1u))) != 0;
    }

    [[nodiscard]] constexpr bool is_pressed(const mouse_state& m, const mouse_button btn) {
        const auto bit = static_cast<uint8>(btn);
        return bit > 0 && (m.buttons_pressed & (1u << (bit - 1u))) != 0;
    }

    [[nodiscard]] constexpr bool is_released(const mouse_state& m, const mouse_button btn) {
        const auto bit = static_cast<uint8>(btn);
        return bit > 0 && (m.buttons_released & (1u << (bit - 1u))) != 0;
    }

    [[nodiscard]] constexpr bool is_down(const gamepad_state& g, const gamepad_button btn) {
        return g.connected && (g.buttons_down & (1u << static_cast<uint16>(btn))) != 0;
    }

    [[nodiscard]] constexpr bool is_pressed(const gamepad_state& g, const gamepad_button btn) {
        return g.connected && (g.buttons_pressed & (1u << static_cast<uint16>(btn))) != 0;
    }

    [[nodiscard]] constexpr bool is_released(const gamepad_state& g, const gamepad_button btn) {
        return g.connected && (g.buttons_released & (1u << static_cast<uint16>(btn))) != 0;
    }

    // Applies UTF-8 frame text input and multi-byte-safe backspace to a text component.
    inline bool apply_text_input(text& dst, const text_input_state& ti) {
        bool changed = false;
        auto len = static_cast<uint32>(std::strlen(dst.content));

        if (ti.backspace && len > 0) {
            do {
                len--;
            } while (len > 0 && (static_cast<uint8>(dst.content[len]) & 0xC0u) == 0x80u);
            dst.content[len] = '\0';
            changed = true;
        }

        if (ti.length > 0) {
            const uint32 avail = text::MAX_LENGTH - 1 - len;
            uint32 to_copy = ti.length < avail ? ti.length : avail;
            if (to_copy < ti.length) {
                while (to_copy > 0 && (static_cast<uint8>(ti.buffer[to_copy]) & 0xC0u) == 0x80u) {
                    to_copy--;
                }
            }
            if (to_copy > 0) {
                std::memcpy(dst.content + len, ti.buffer, to_copy);
                dst.content[len + to_copy] = '\0';
                changed = true;
            }
        }
        return changed;
    }

}

#endif //SOUL_COMPONENTS_HPP