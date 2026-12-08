#ifndef SOUL_HPP
#define SOUL_HPP

#include <array>
#include <type_traits>
#include <string_view>
#include "souldef.hpp"
#include "math.hpp"
#include "random.hpp"
#include "storage.hpp"

// ============================================================================
// SYMBOL VISIBILITY & BUILD PROFILE MACROS
// ============================================================================

#if defined(_WIN32) || defined(__CYGWIN__)
    #define SOUL_EXPORT __declspec(dllexport)
    #define SOUL_IMPORT __declspec(dllimport)
#elif defined(__GNUC__) && (__GNUC__ >= 4)
    #define SOUL_EXPORT __attribute__((visibility("default")))
    #define SOUL_IMPORT __attribute__((visibility("default")))
#else
    #define SOUL_EXPORT
    #define SOUL_IMPORT
#endif

#if defined(SOUL_STATIC)
    #define SOUL_API
#elif defined(SOUL_BUILD_DLL)
    #define SOUL_API SOUL_EXPORT
#else
    #define SOUL_API SOUL_IMPORT
#endif

// Dissociates developer tools (overlay, memory gauges, dev controls) from NDEBUG.
// Build profiles:
//   Debug   : -Og -g                          (SOUL_DEVTOOLS=1)
//   Profile : -O2 -g -DNDEBUG -DSOUL_DEVTOOLS=1
//   Release : -O2 -g -DNDEBUG -DSOUL_DEVTOOLS=0
#ifndef SOUL_DEVTOOLS
    #ifdef NDEBUG
        #define SOUL_DEVTOOLS 0
    #else
        #define SOUL_DEVTOOLS 1
    #endif
#endif

namespace soul {

    // ========================================================================
    // INTERNAL ABI BRIDGES
    // ========================================================================

    namespace internal {
        SOUL_API void* arena_alloc(arena* target, uint64 size, uint32 alignment);
        SOUL_API void log_push(log_level level, const char* file, int line, const char* fmt, ...);
        [[noreturn]] SOUL_API void assert_fail(const char* condition, const char* file, int line);

        SOUL_API component get_component_id_for_type(const char* type_name);
        SOUL_API uint32 get_context_id_for_type(const char* type_name);
        SOUL_API event_type get_event_id_for_type(const char* type_name);
        SOUL_API record_type get_record_id_for_type(const char* type_name);

        template <typename T>
        constexpr const char* raw_type_sig() {
#if defined(_MSC_VER)
            return __FUNCSIG__;
#else
            return __PRETTY_FUNCTION__;
#endif
        }

        template <typename T>
        constexpr std::string_view clean_type_view() {
            std::string_view sv = raw_type_sig<T>();
#if defined(_MSC_VER)
            constexpr std::string_view prefix = "raw_type_sig<";
            constexpr std::string_view suffix = ">(void)";
            if (const std::size_t start = sv.find(prefix); start != std::string_view::npos) {
                sv.remove_prefix(start + prefix.size());
            }
            if (const std::size_t end = sv.rfind(suffix); end != std::string_view::npos) {
                sv = sv.substr(0, end);
            }
            if (sv.starts_with("struct ")) sv.remove_prefix(7);
            else if (sv.starts_with("class ")) sv.remove_prefix(6);
            else if (sv.starts_with("enum ")) sv.remove_prefix(5);
#else
            constexpr std::string_view marker = "T = ";
            if (const std::size_t start = sv.find(marker); start != std::string_view::npos) {
                sv.remove_prefix(start + marker.size());
            }
            if (const std::size_t end = sv.find_first_of(";]"); end != std::string_view::npos) {
                sv = sv.substr(0, end);
            }
#endif
            while (!sv.empty() && sv.front() == ' ') sv.remove_prefix(1);
            while (!sv.empty() && sv.back() == ' ') sv.remove_suffix(1);
            return sv;
        }

        template <typename T>
        struct normalized_type_name {
            static constexpr std::string_view view = clean_type_view<T>();
            static constexpr auto storage = [] {
                std::array<char, view.size() + 1> arr{};
                for (std::size_t i = 0; i < view.size(); ++i) arr[i] = view[i];
                arr[view.size()] = '\0';
                return arr;
            }();
            static constexpr const char* c_str = storage.data();
        };
    }

    template <typename T>
    component get_component_type() {
        static const component type = internal::get_component_id_for_type(internal::normalized_type_name<T>::c_str);
        return type;
    }

    template <typename T>
    uint32 get_context_type_id() {
        static const uint32 id = internal::get_context_id_for_type(internal::normalized_type_name<T>::c_str);
        return id;
    }

    template <typename T>
    event_type get_event_type() {
        static const event_type id = internal::get_event_id_for_type(internal::normalized_type_name<T>::c_str);
        return id;
    }

    template <typename T>
    record_type get_record_type() {
        static const record_type id = internal::get_record_id_for_type(internal::normalized_type_name<T>::c_str);
        return id;
    }

    // ========================================================================
    // ECS REGISTRY
    // ========================================================================

    class SOUL_API registry {
        friend class vessel;

        struct impl;
        impl* m_impl = nullptr;

        void init(uint32 max_entities, arena* target_arena = nullptr);

        void register_component_raw(component type, uint64 elem_size, uint32 elem_align);
        void add_component_raw(entity e, component type, const void* data);
        void remove_component_raw(entity e, component type);
        [[nodiscard]] void* get_component_raw(entity e, component type);
        [[nodiscard]] const void* get_component_raw(entity e, component type) const;
        [[nodiscard]] bool has_component_raw(entity e, component type) const;

        void set_context_raw(uint32 id, const void* data, uint64 size, uint32 align, bool snapshottable);
        [[nodiscard]] bool has_context_raw(uint32 id) const;
        [[nodiscard]] void* get_context_raw(uint32 id);
        [[nodiscard]] const void* get_context_raw(uint32 id) const;

        [[nodiscard]] const signature* get_signatures_raw() const;
        [[nodiscard]] uint32 get_max_entities_raw() const;

    public:
        [[nodiscard]] entity create_entity();
        void destroy_entity(entity e);
        void queue_destroy(entity e);
        [[nodiscard]] bool is_pending_destroy(entity e) const;
        void flush_destroyed();
        void clear_entities();

        [[nodiscard]] bool is_alive(entity e) const;
        [[nodiscard]] uint32 get_alive_count() const;

        [[nodiscard]] uint64 get_snapshot_size() const;
        [[nodiscard]] uint64 get_snapshot_schema() const;
        void save_snapshot(void* dst) const;
        void load_snapshot(const void* src);

        template <typename T>
        void register_component() {
            static_assert(std::is_trivially_copyable_v<T>,
                          "SOUL ECS components must be trivially copyable PODs.");
            register_component_raw(get_component_type<T>(), sizeof(T), static_cast<uint32>(alignof(T)));
        }

        template <typename T>
        void add_component(const entity e, const T& comp) {
            static_assert(std::is_trivially_copyable_v<T>,
                          "SOUL ECS components must be trivially copyable PODs.");
            add_component_raw(e, get_component_type<T>(), &comp);
        }

        template <typename T>
        void remove_component(const entity e) {
            remove_component_raw(e, get_component_type<T>());
        }

        template <typename T>
        [[nodiscard]] T& get_component(const entity e) {
            return *static_cast<T*>(get_component_raw(e, get_component_type<T>()));
        }

        template <typename T>
        [[nodiscard]] const T& get_component(const entity e) const {
            return *static_cast<const T*>(get_component_raw(e, get_component_type<T>()));
        }

        template <typename T>
        [[nodiscard]] bool has_component(const entity e) const {
            return has_component_raw(e, get_component_type<T>());
        }

        template <typename T>
        void set_context(const T& data, const bool snapshottable = false) {
            static_assert(std::is_trivially_copyable_v<T>,
                          "SOUL registry contexts must be trivially copyable.");
            set_context_raw(get_context_type_id<T>(), &data, sizeof(T), static_cast<uint32>(alignof(T)), snapshottable);
        }

        template <typename T>
        [[nodiscard]] bool has_context() const {
            return has_context_raw(get_context_type_id<T>());
        }

        template <typename T>
        [[nodiscard]] T& get_context() {
            return *static_cast<T*>(get_context_raw(get_context_type_id<T>()));
        }

        template <typename T>
        [[nodiscard]] const T& get_context() const {
            return *static_cast<const T*>(get_context_raw(get_context_type_id<T>()));
        }

        template <typename...>
        class view {
            const signature* m_signatures;
            uint32 m_max_entities;
            signature m_mask;

        public:
            view(const signature* sigs, const uint32 max_e, const signature mask)
                : m_signatures(sigs), m_max_entities(max_e), m_mask(mask) {}

            struct iterator {
                const signature* signatures;
                uint32 max_entities;
                signature mask;
                entity current;

                iterator(const signature* sigs, const uint32 max_e, const signature m, const entity start)
                    : signatures(sigs), max_entities(max_e), mask(m), current(start) {
                    while (current < max_entities && (signatures[current] & mask) != mask) ++current;
                }

                entity operator*() const { return current; }
                iterator& operator++() {
                    ++current;
                    while (current < max_entities && (signatures[current] & mask) != mask) ++current;
                    return *this;
                }
                bool operator!=(const iterator& other) const { return current != other.current; }
            };

            iterator begin() const { return iterator(m_signatures, m_max_entities, m_mask, 0); }
            iterator end() const { return iterator(m_signatures, m_max_entities, m_mask, m_max_entities); }
        };

        template <typename... ComponentTypes>
        [[nodiscard]] view<ComponentTypes...> get_view() const {
            signature mask = 0;
            ((mask |= signature{1ULL} << get_component_type<ComponentTypes>()), ...);
            return view<ComponentTypes...>(get_signatures_raw(), get_max_entities_raw(), mask);
        }
    };

    // ========================================================================
    // EVENT BUS
    // ========================================================================

    class SOUL_API event_bus {
        friend class vessel;
        friend struct shards;

        using erased_fn = void (*)();
        using trampoline_fn = void (*)(registry& world, const void* payload, erased_fn fn);

        struct impl;
        impl* m_impl = nullptr;

        void init(uint32 capacity, arena* target_arena = nullptr);

        bool publish_raw(event_type type, const void* data, uint64 size);
        void subscribe_raw(event_type type, trampoline_fn trampoline, erased_fn fn);
        void unsubscribe_raw(event_type type, erased_fn fn);

        void set_subscriber_owner(uint32 owner_id);
        void unsubscribe_owner(uint32 owner_id);

    public:
        void dispatch(registry& world);
        void clear_subscribers();
        void clear();

        template <typename T>
        bool publish(const T& ev) {
            static_assert(std::is_trivially_copyable_v<T>,
                          "SOUL events must be trivially copyable PODs.");
            static_assert(sizeof(T) <= MAX_EVENT_PAYLOAD,
                          "SOUL event exceeds MAX_EVENT_PAYLOAD (56 bytes).");
            return publish_raw(get_event_type<T>(), &ev, sizeof(T));
        }

        template <typename T>
        void subscribe(void (*callback)(registry&, const T&)) {
            static_assert(std::is_trivially_copyable_v<T>,
                          "SOUL events must be trivially copyable PODs.");
            static_assert(sizeof(T) <= MAX_EVENT_PAYLOAD,
                          "SOUL event exceeds MAX_EVENT_PAYLOAD (56 bytes).");
            constexpr trampoline_fn trampoline = [](registry& world, const void* payload, const erased_fn fn) {
                reinterpret_cast<void (*)(registry&, const T&)>(fn)(world, *static_cast<const T*>(payload));
            };
            subscribe_raw(get_event_type<T>(), trampoline, reinterpret_cast<erased_fn>(callback));
        }

        template <typename T>
        void unsubscribe(void (*callback)(registry&, const T&)) {
            unsubscribe_raw(get_event_type<T>(), reinterpret_cast<erased_fn>(callback));
        }
    };

    // ========================================================================
    // TIMELINE LOG (Tick-stamped POD History)
    // ========================================================================

    class SOUL_API timeline_log {
        friend class vessel;
        friend struct rewind;

        using erased_fn = void (*)();
        using trampoline_fn = void (*)(uint64 tick, const void* payload, void* user_data, erased_fn fn);

        struct impl;
        impl* m_impl = nullptr;

        void init(uint32 capacity, const uint64* tick_source, arena* target_arena = nullptr);
        bool push_raw(record_type type, const void* data, uint64 size);
        void for_each_raw(record_type type, trampoline_fn trampoline, erased_fn fn, void* user_data) const;
        [[nodiscard]] uint32 count_raw(record_type type) const;
        void truncate_after(uint64 tick);

        [[nodiscard]] uint64 get_serialized_size() const;
        void save_raw(void* dst) const;
        bool load_raw(const void* src, uint32 entry_count);

    public:
        void clear();
        [[nodiscard]] uint32 total_count() const;

        template <typename T>
        bool push(const T& record) {
            static_assert(std::is_trivially_copyable_v<T>,
                          "SOUL timeline records must be trivially copyable PODs.");
            static_assert(sizeof(T) <= MAX_RECORD_PAYLOAD,
                          "SOUL timeline record exceeds MAX_RECORD_PAYLOAD (48 bytes).");
            return push_raw(get_record_type<T>(), &record, sizeof(T));
        }

        template <typename T>
        void for_each(void (*callback)(uint64 tick, const T&, void* user_data), void* user_data = nullptr) const {
            static_assert(std::is_trivially_copyable_v<T>,
                          "SOUL timeline records must be trivially copyable PODs.");
            static_assert(sizeof(T) <= MAX_RECORD_PAYLOAD,
                          "SOUL timeline record exceeds MAX_RECORD_PAYLOAD (48 bytes).");
            constexpr trampoline_fn trampoline = [](const uint64 tick, const void* payload, void* ud, const erased_fn fn) {
                reinterpret_cast<void (*)(uint64, const T&, void*)>(fn)(tick, *static_cast<const T*>(payload), ud);
            };
            for_each_raw(get_record_type<T>(), trampoline, reinterpret_cast<erased_fn>(callback), user_data);
        }

        template <typename T>
        [[nodiscard]] uint32 count() const {
            return count_raw(get_record_type<T>());
        }
    };

    // ========================================================================
    // HIGH-RESOLUTION CLOCK
    // ========================================================================

    class SOUL_API clock {
        uint64 m_start = 0;

    public:
        clock();

        void reset();
        double restart();
        [[nodiscard]] double elapsed() const;
    };

    // ========================================================================
    // DYNAMIC SHARDS (HOT-RELOADABLE GAMEPLAY & TOOLS CONTRACT)
    // ========================================================================

    inline constexpr uint32 SHARD_API_VERSION = 1;

    struct shard_api {
        uint32 api_version = SHARD_API_VERSION;
        const char* name = nullptr;
        shard_flags flags = shard_flags::hot_reload | shard_flags::simulation;

        void (*on_init)(registry& world) = nullptr;           // First load only
        void (*on_reload)(registry& world) = nullptr;         // After each hot-reload
        void (*on_unload)(registry& world) = nullptr;         // Just before library unload
        void (*on_fixed_update)(registry& world, float dt) = nullptr;
        void (*on_frame_update)(registry& world, float dt) = nullptr;
        void (*on_shutdown)(registry& world) = nullptr;       // Final shutdown / explicit unload
    };

    using shard_manifest_fn = const shard_api* (*)();

    // ========================================================================
    // UNIFIED COMMAND DISPATCHER (CLI / .cfg / In-Game / Terminal)
    // ========================================================================

    using command_fn = void (*)(registry& world, int argc, const char* const* argv);
    using script_eval_fn = bool (*)(registry& world, const char* code);

    // ========================================================================
    // ENGINE CONFIGURATION (Minimalist Defaults — Single Source of Truth)
    // ========================================================================

    struct config {
        // --- Configuration & Bootstrap ---
        const char* config_file = "settings.ini"; // nullptr = skip INI loading at boot

        // --- Window & Display ---
        const char* title = "SOUL ENGINE";
        uint32 window_width = 800;
        uint32 window_height = 600;
        uint32 logic_width = 800;
        uint32 logic_height = 600;
        window_flags win_flags = window_flags::shown;
        render_flags rnd_flags = render_flags::accelerated | render_flags::present_vsync | render_flags::target_texture;

        // --- Memory Arenas ---
        uint64 memory_size = 1 * MiB;
        uint64 engine_memory_size = 0; // 0 = auto (25% of remaining)
        uint64 world_memory_size = 0;  // 0 = auto (45% of remaining)
        uint64 stage_memory_size = 0;  // 0 = auto (20% of remaining)
        uint64 frame_memory_size = 64 * KiB;

        // --- World & Spatial Grid ---
        float world_width = 12.5f;
        float world_height = 9.375f;
        float ppu = 64.0f;
        uint32 grid_width = 0;         // 0 = auto from world_width / cell_size
        uint32 grid_height = 0;        // 0 = auto from world_height / cell_size
        float cell_size = 2.0f;

        // --- Engine Capacities ---
        uint32 max_entities = 128;
        uint32 max_assets = 32;
        uint32 max_render_commands = 256;
        uint32 max_jobs = 32;
        uint32 max_events = 128;
        uint32 max_audio_queue = 32;

        // --- Time, PRNG & Simulation ---
        uint64 random_seed = 0;        // 0 = hardware entropy via void_get_random_seed()
        uint32 target_fps = 0;         // 0 = uncapped (or vsync)
        uint32 tick_rate = 60;         // Fixed simulation frequency in Hz
        dt_mode dt_filter = dt_mode::raw;
        float dt_smoothing = 0.0f;     // EMA factor [0.0..0.95] when dt_filter == ema
        bool dt_snapping = false;      // Snap dt to standard refresh rates (60/120/144/240 Hz)
        float max_dt = 0.05f;
        float time_scale = 1.0f;

        // --- Rewind & Save States ---
        uint64 rewind_buffer_size = 0; // 0 = disabled
        uint32 rewind_snapshot_interval = 1;
        float rewind_speed = 1.0f;
        uint32 max_timeline_records = 128;
        uint32 save_state_slots = 0;   // 0 = disabled
        uint64 save_state_slot_size = 64 * KiB;

        // --- Audio ---
        float master_volume = 1.0f;
        float music_volume = 1.0f;

        // --- Input (HID) ---
        float gamepad_deadzone = 0.15f;

        // --- DevTools & Console ---
        bool debug_overlay = false;
        bool enable_terminal_console = false;
    };

    // ========================================================================
    // ENGINE FACADE (VESSEL)
    // ========================================================================

    using vessel_update_fn = void (*)(registry& world, float dt);

    class SOUL_API vessel {
        vessel_update_fn m_update = nullptr;
        vessel_update_fn m_frame_update = nullptr;

        static bool save_data_raw(const char* filepath, const void* data, uint64 size, uint32 version);
        static bool load_data_raw(const char* filepath, void* out_data, uint64 expected_size, uint32 expected_version);

    public:
        // --- 1. Lifecycle & World ---
        vessel(int argc, char* argv[], config config);
        ~vessel();

        vessel(const vessel&) = delete;
        vessel& operator=(const vessel&) = delete;

        void set_update(const vessel_update_fn func) { m_update = func; }
        void set_frame_update(const vessel_update_fn func) { m_frame_update = func; }
        void run() const;

        static registry& get_world();
        static const window* get_window();
        static void reset_stage();
        static void reset_world(bool clear_subscribers = false);
        static void exit();

        // --- 2. Memory (Arenas) ---
        static arena* get_world_arena();
        static arena* get_stage_arena();
        static arena* get_frame_arena();
        static arena* create_arena(const char* name, uint64 capacity, arena* parent = nullptr);
        static void reset_arena(arena* target);
        static void print_memory();

        // --- 3. Time & PRNG ---
        static void set_target_fps(uint32 fps);
        static void set_time_scale(float scale);
        static float get_time_scale();
        static uint64 get_current_tick();
        static uint64 get_random_seed();

        // --- 4. Events & Timeline ---
        static event_bus& get_events();
        static timeline_log& get_timeline();

        // --- 5. Rewind & RAM Save States ---
        static void set_rewinding(bool active);
        static bool is_rewinding();
        static void set_rewind_speed(float speed);
        static float get_rewind_speed();
        static uint32 get_rewind_count();
        static void clear_rewind_history();

        static bool save_state(uint32 slot = 0);
        static bool load_state(uint32 slot = 0);
        static bool has_state(uint32 slot = 0);
        static void clear_states();

        // --- 6. Persistence (Disk I/O) ---
        static bool file_exists(const char* filepath);
        static bool save_state_file(const char* filepath);
        static bool load_state_file(const char* filepath);

        template <typename T>
        static bool save_data(const char* filepath, const T& data, const uint32 version = 1) {
            static_assert(std::is_trivially_copyable_v<T>,
                          "SOUL persistent data must be a trivially copyable POD.");
            return save_data_raw(filepath, &data, sizeof(T), version);
        }

        template <typename T>
        static bool load_data(const char* filepath, T& out_data, const uint32 expected_version = 1) {
            static_assert(std::is_trivially_copyable_v<T>,
                          "SOUL persistent data must be a trivially copyable POD.");
            return load_data_raw(filepath, &out_data, sizeof(T), expected_version);
        }

        static bool save_config(const char* filepath, const config_store& store);
        static bool load_config(const char* filepath, config_store& out_store);
        static bool save_default_config(const char* filepath, const config& cfg = {});

        // --- 7. Hierarchy (Scene Graph) ---
        static bool attach(entity child, entity parent,
                           hierarchy_flags flags = hierarchy_flags::all,
                           bool keep_world_transform = false);
        static void detach(entity child);
        static entity get_parent(entity child);

        // --- 8. Input (HID) ---
        static bool is_key_down(key_code key);
        static bool is_key_pressed(key_code key);
        static bool is_key_released(key_code key);

        static void set_cursor_visible(bool visible);
        static bool is_cursor_visible();

        static void set_gamepad_deadzone(float deadzone);
        static bool rumble_gamepad(int32 gamepad_index, float low_freq, float high_freq, uint32 duration_ms);

        static void start_text_input();
        static void stop_text_input();
        static bool is_text_input_active();

        // --- 9. Assets & Render (Textures / FBO) ---
        static asset load_texture(const char* name);
        static void release_texture(asset handle);
        static asset create_texture(int32 width, int32 height, const void* pixels);
        static void update_texture(asset handle, const void* pixels);
        static void update_texture_rect(asset handle, vec4i rect, const void* pixels);
        static vec2i get_texture_size(asset handle);

        static asset create_render_target(int32 width, int32 height);
        static void configure_render_target(asset target, color clear_color, bool auto_clear = true);
        static void clear_render_target(asset target, color clear_color = {.r = 0.0f, .g = 0.0f, .b = 0.0f, .a = 0.0f});

        // --- 10. Audio ---
        static asset load_sound(const char* name);
        static void release_sound(asset handle);
        static asset load_music(const char* name);
        static void release_music(asset handle);

        static void play_music(asset handle, bool loop = true);
        static void stop_music();
        static void pause_music();
        static void resume_music();
        static void set_master_volume(float volume);
        static void set_music_volume(float volume);
        static void fade_music(float target_volume, float duration);

        // --- 11. DevTools / Debug ---
        static void set_debug_overlay(bool enabled);
        static bool is_debug_overlay_enabled();

        // --- 12. Shards (Dynamic DLL/SO & Hot-Reload) ---
        static shard bind_shard(const char* filepath);
        static void unbind_shard(shard handle);
        static void set_shard_dormant(shard handle, bool paused);
        static bool is_shard_dormant(shard handle);

        // --- 13. Command Console (Unified Dispatcher) ---
        static bool register_command(const char* name, command_fn callback, const char* help = "");
        static void unregister_command(const char* name);
        static void set_script_handler(script_eval_fn handler);
        static bool exec(const char* command_line);
        static bool exec_file(const char* filepath);
    };

    inline vessel init(const int argc, char* argv[], const config& config = {}) {
        return {argc, argv, config};
    }

}

// NOLINTBEGIN(bugprone-macro-parentheses)
#define SOUL_SHARD_DEFINE(...) \
    extern "C" SOUL_EXPORT const ::soul::shard_api* soul_shard_manifest() { \
        static constexpr ::soul::shard_api api __VA_ARGS__; \
        return &api; \
    }
// NOLINTEND(bugprone-macro-parentheses)

// ============================================================================
// LOGGING & ASSERTION MACROS
// ============================================================================

#define SOUL_LOG_DEBUG(...) ::soul::internal::log_push(::soul::log_level::debug, __FILE__, __LINE__, __VA_ARGS__)
#define SOUL_LOG_OK(...)    ::soul::internal::log_push(::soul::log_level::ok,    __FILE__, __LINE__, __VA_ARGS__)
#define SOUL_LOG_INFO(...)  ::soul::internal::log_push(::soul::log_level::info,  __FILE__, __LINE__, __VA_ARGS__)
#define SOUL_LOG_WARN(...)  ::soul::internal::log_push(::soul::log_level::warn,  __FILE__, __LINE__, __VA_ARGS__)
#define SOUL_LOG_ERROR(...) ::soul::internal::log_push(::soul::log_level::error, __FILE__, __LINE__, __VA_ARGS__)
#define SOUL_LOG_FATAL(...) ::soul::internal::log_push(::soul::log_level::fatal, __FILE__, __LINE__, __VA_ARGS__)

#ifdef NDEBUG
    #define SOUL_ASSERT(condition) ((void)0)
#else
    #define SOUL_ASSERT(condition) \
        do { \
            if (!(condition)) { \
                ::soul::internal::assert_fail(#condition, __FILE__, __LINE__); \
            } \
        } while (0)
#endif

#endif //SOUL_HPP