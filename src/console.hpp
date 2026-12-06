#ifndef SOUL_CONSOLE_HPP
#define SOUL_CONSOLE_HPP

#include "void.h"
#include "soul.hpp"

namespace soul {

    struct console {
        static void init(bool enable_terminal_stdin);
        static void exit();

        static void set_command_owner(uint32 owner_id);
        static void unregister_owner(uint32 owner_id);

        static bool register_command(const char* name, command_fn callback, const char* help);
        static void unregister_command(const char* name);
        static void set_script_handler(script_eval_fn handler);

        static bool exec(registry& world, const char* line);
        static bool exec_file(registry& world, const char* filepath, VoidArena* scratch_arena);
        static void poll_terminal(registry& world);
    };

}

#endif //SOUL_CONSOLE_HPP