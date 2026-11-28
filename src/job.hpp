#ifndef SOUL_JOB_HPP
#define SOUL_JOB_HPP

#include "void.h"
#include "soul.hpp"

namespace soul {

    using job_function = void (*)(void* data);

    struct job {
        static void init(uint32 max_jobs, VoidArena* arena = nullptr);
        static void dispatch(job_function func, void* data = nullptr);
        static void wait();
        static void exit();
        static uint32 get_worker_count();
    };

}

#endif //SOUL_JOB_HPP