#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "console.hpp"
#include "memory.hpp"

namespace soul {

    namespace {
        constexpr uint32 MAX_LINE_LEN = 256;
        constexpr uint32 MAX_ARGS = 16;
        constexpr uint32 FIFO_SLOTS = 16; // Power of two

        struct command_entry {
            char name[32] = {};
            char help[96] = {};
            command_fn callback = nullptr;
            uint32 owner = 0;
        };

        command_entry s_commands[MAX_COMMANDS] = {};
        uint32 s_command_count = 0;
        uint32 s_active_owner = 0;
        script_eval_fn s_script_handler = nullptr;

        // Built-in engine commands (fast C++ path)
        void cmd_help(registry&, int, const char* const*) {
            SOUL_LOG_INFO("--- Registered Commands (%" PRIu32 ") ---", s_command_count);
            for (uint32 i = 0; i < s_command_count; ++i) {
                SOUL_LOG_INFO("  %-16s %s", s_commands[i].name, s_commands[i].help);
            }
        }

        void cmd_exit(registry&, int, const char* const*) {
            vessel::exit();
        }

        void cmd_mem(registry&, int, const char* const*) {
            vessel::print_memory();
        }

        void cmd_exec(registry&, const int argc, const char* const* argv) {
            if (argc < 2) {
                SOUL_LOG_WARN("Usage: exec <filepath.cfg>");
                return;
            }
            vessel::exec_file(argv[1]);
        }

        void cmd_debug(registry&, const int argc, const char* const* argv) {
            const bool next = argc >= 2 ? (std::atoi(argv[1]) != 0) : !vessel::is_debug_overlay_enabled();
            vessel::set_debug_overlay(next);
            SOUL_LOG_INFO("debug_overlay = %d", next ? 1 : 0);
        }

        void cmd_time_scale(registry&, const int argc, const char* const* argv) {
            if (argc < 2) {
                SOUL_LOG_INFO("time_scale = %.2f", vessel::get_time_scale());
                return;
            }
            vessel::set_time_scale(std::strtof(argv[1], nullptr));
            SOUL_LOG_INFO("time_scale = %.2f", vessel::get_time_scale());
        }

        void cmd_rewind_speed(registry&, const int argc, const char* const* argv) {
            if (argc < 2) {
                SOUL_LOG_INFO("rewind_speed = %.2f", vessel::get_rewind_speed());
                return;
            }
            vessel::set_rewind_speed(std::strtof(argv[1], nullptr));
            SOUL_LOG_INFO("rewind_speed = %.2f", vessel::get_rewind_speed());
        }

        void cmd_target_fps(registry&, const int argc, const char* const* argv) {
            if (argc < 2) return;
            vessel::set_target_fps(static_cast<uint32>(std::strtoul(argv[1], nullptr, 10)));
        }

        void cmd_volume(registry&, const int argc, const char* const* argv) {
            if (argc < 2) return;
            vessel::set_master_volume(std::strtof(argv[1], nullptr));
        }

        void cmd_music_volume(registry&, const int argc, const char* const* argv) {
            if (argc < 2) return;
            vessel::set_music_volume(std::strtof(argv[1], nullptr));
        }

        void cmd_deadzone(registry&, const int argc, const char* const* argv) {
            if (argc < 2) return;
            vessel::set_gamepad_deadzone(std::strtof(argv[1], nullptr));
        }

        void cmd_load_module(registry&, const int argc, const char* const* argv) {
            if (argc < 2) {
                SOUL_LOG_WARN("Usage: load_module <path>");
                return;
            }
            vessel::load_module(argv[1]);
        }

        void cmd_unload_module(registry&, const int argc, const char* const* argv) {
            if (argc < 2) {
                SOUL_LOG_WARN("Usage: unload_module <id>");
                return;
            }
            vessel::unload_module({ .id = static_cast<uint32>(std::strtoul(argv[1], nullptr, 10)) });
        }

        void cmd_save_state(registry&, const int argc, const char* const* argv) {
            if (argc >= 2 && (argv[1][0] < '0' || argv[1][0] > '9')) {
                vessel::save_state_file(argv[1]);
            } else {
                const uint32 slot = argc >= 2 ? static_cast<uint32>(std::strtoul(argv[1], nullptr, 10)) : 0u;
                vessel::save_state(slot);
            }
        }

        void cmd_load_state(registry&, const int argc, const char* const* argv) {
            if (argc >= 2 && (argv[1][0] < '0' || argv[1][0] > '9')) {
                vessel::load_state_file(argv[1]);
            } else {
                const uint32 slot = argc >= 2 ? static_cast<uint32>(std::strtoul(argv[1], nullptr, 10)) : 0u;
                vessel::load_state(slot);
            }
        }

        void cmd_reset_stage(registry&, int, const char* const*) { vessel::reset_stage(); }
        void cmd_reset_world(registry&, int, const char* const*) { vessel::reset_world(false); }
    }

    void console::init(const bool enable_terminal_stdin) {
        s_command_count = 0;
        s_active_owner = 0;
        s_script_handler = nullptr;

        register_command("help",          cmd_help,          "List available commands");
        register_command("quit",          cmd_exit,          "Close the engine");
        register_command("exit",          cmd_exit,          "Close the engine");
        register_command("exec",          cmd_exec,          "Execute a .cfg command script");
        register_command("mem",           cmd_mem,           "Print VOID memory arena telemetry");
        register_command("debug",         cmd_debug,         "Toggle or set debug overlay (0/1)");
        register_command("time_scale",    cmd_time_scale,    "Get/set simulation time scale");
        register_command("rewind_speed",  cmd_rewind_speed,  "Get/set time rewind speed");
        register_command("target_fps",    cmd_target_fps,    "Set target FPS cap (0 = uncapped)");
        register_command("volume",        cmd_volume,        "Set master audio volume [0..1]");
        register_command("music_volume",  cmd_music_volume,  "Set music volume [0..1]");
        register_command("deadzone",      cmd_deadzone,      "Set gamepad radial deadzone");
        register_command("load_module",   cmd_load_module,   "Load a dynamic gameplay/tool module");
        register_command("unload_module", cmd_unload_module, "Unload a module by handle ID");
        register_command("save_state",    cmd_save_state,    "Save state to RAM slot or filepath");
        register_command("load_state",    cmd_load_state,    "Load state from RAM slot or filepath");
        register_command("reset_stage",   cmd_reset_stage,   "Clear entities & reset STAGE arena");
        register_command("reset_world",   cmd_reset_world,   "Reset WORLD & STAGE arenas");

#if SOUL_DEVTOOLS
        if (enable_terminal_stdin && void_console_enable_input(true)) {
            SOUL_LOG_INFO("[CONSOLE] Interactive terminal dispatcher active (type 'help').");
        }
#else
        (void)enable_terminal_stdin;
#endif
    }

    void console::exit() {
        void_console_enable_input(false);
        s_command_count = 0;
        s_script_handler = nullptr;
    }

    void console::set_command_owner(const uint32 owner_id) {
        s_active_owner = owner_id;
    }

    void console::unregister_owner(const uint32 owner_id) {
        if (owner_id == 0) return;
        uint32 i = 0;
        while (i < s_command_count) {
            if (s_commands[i].owner == owner_id) {
                s_commands[i] = s_commands[s_command_count - 1];
                s_commands[s_command_count - 1] = {};
                s_command_count--;
            } else {
                i++;
            }
        }
    }

    bool console::register_command(const char* name, const command_fn callback, const char* help) {
        if (name == nullptr || name[0] == '\0' || callback == nullptr) return false;
        for (uint32 i = 0; i < s_command_count; ++i) {
            if (std::strcmp(s_commands[i].name, name) == 0) {
                s_commands[i].callback = callback;
                s_commands[i].owner = s_active_owner;
                if (help != nullptr) {
                    std::strncpy(s_commands[i].help, help, sizeof(s_commands[i].help) - 1);
                }
                return true;
            }
        }
        if (s_command_count >= MAX_COMMANDS) {
            SOUL_LOG_WARN("[CONSOLE] Command registry full (MAX_COMMANDS = %" PRIu32 ").", MAX_COMMANDS);
            return false;
        }
        command_entry& dst = s_commands[s_command_count++];
        std::strncpy(dst.name, name, sizeof(dst.name) - 1);
        if (help != nullptr) {
            std::strncpy(dst.help, help, sizeof(dst.help) - 1);
        }
        dst.callback = callback;
        dst.owner = s_active_owner;
        return true;
    }

    void console::unregister_command(const char* name) {
        if (name == nullptr) return;
        for (uint32 i = 0; i < s_command_count; ++i) {
            if (std::strcmp(s_commands[i].name, name) == 0) {
                s_commands[i] = s_commands[s_command_count - 1];
                s_commands[s_command_count - 1] = {};
                s_command_count--;
                return;
            }
        }
    }

    void console::set_script_handler(const script_eval_fn handler) {
        s_script_handler = handler;
    }

    bool console::exec(registry& world, const char* line) {
        if (line == nullptr) return false;

        while (*line == ' ' || *line == '\t') line++;
        if (*line == '\0' || *line == '#' || *line == ';' || (line[0] == '/' && line[1] == '/')) {
            return true; // Blank or comment
        }

        // Route 2: Explicit scripting prefix ('!') — ready for future Lua VM
        if (*line == '!') {
            const char* script = line + 1;
            while (*script == ' ' || *script == '\t') script++;
            if (s_script_handler != nullptr) {
                return s_script_handler(world, script);
            }
            SOUL_LOG_WARN("[CONSOLE] Scripting backend not attached (ignored: '!%s').", script);
            return false;
        }

        // Route 1: Zero-alloc fast C++ command tokenizer (supports "quoted args")
        char buf[MAX_LINE_LEN];
        std::strncpy(buf, line, sizeof(buf) - 1);
        buf[sizeof(buf) - 1] = '\0';

        const char* argv[MAX_ARGS] = {};
        int argc = 0;
        char* p = buf;

        while (*p != '\0' && argc < static_cast<int>(MAX_ARGS)) {
            while (*p == ' ' || *p == '\t') p++;
            if (*p == '\0' || *p == '#' || *p == ';' || (p[0] == '/' && p[1] == '/')) break;

            if (*p == '"') {
                p++;
                argv[argc++] = p;
                while (*p != '\0' && *p != '"') p++;
                if (*p == '"') *p++ = '\0';
            } else {
                argv[argc++] = p;
                while (*p != '\0' && *p != ' ' && *p != '\t') p++;
                if (*p != '\0') *p++ = '\0';
            }
        }

        if (argc == 0) return true;

        for (uint32 i = 0; i < s_command_count; ++i) {
            if (std::strcmp(s_commands[i].name, argv[0]) == 0) {
                s_commands[i].callback(world, argc, argv);
                return true;
            }
        }

        SOUL_LOG_WARN("[CONSOLE] Unknown command: '%s' (type 'help').", argv[0]);
        return false;
    }

    bool console::exec_file(registry& world, const char* filepath, VoidArena* scratch_arena) {
        if (filepath == nullptr || filepath[0] == '\0' || scratch_arena == nullptr) return false;
        if (!void_file_exists(filepath)) {
            SOUL_LOG_WARN("[CONSOLE] Script not found: %s", filepath);
            return false;
        }

        const arena_scope scratch(scratch_arena);
        VoidArena* prev = void_memory_get_default_arena();
        void_memory_set_default_arena(scratch_arena);

        uint64 size = 0;
        const auto* raw = static_cast<const char*>(void_file_read(filepath, &size));
        void_memory_set_default_arena(prev);

        if (raw == nullptr) return false;

        uint64 pos = 0;
        while (pos < size) {
            uint64 end = pos;
            while (end < size && raw[end] != '\n') end++;

            uint64 len = end - pos;
            if (len > 0 && raw[pos + len - 1] == '\r') len--;
            if (len >= MAX_LINE_LEN) len = MAX_LINE_LEN - 1;

            char line[MAX_LINE_LEN];
            std::memcpy(line, raw + pos, len);
            line[len] = '\0';
            exec(world, line);

            pos = end + 1;
        }

        SOUL_LOG_OK("[CONSOLE] Executed script '%s'.", filepath);
        return true;
    }

    void console::poll_terminal(registry& world) {
#if SOUL_DEVTOOLS
        char line[MAX_LINE_LEN];
        while (void_console_poll_line(line, sizeof(line))) {
            exec(world, line);
        }
#else
        (void)world;
#endif
    }

}