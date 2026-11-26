#include "void.h"
#include "soul.hpp"
#include "job.hpp"
#include "memory.hpp"

namespace soul {

    namespace {
        struct job_slot {
            volatile uint32 seq  = 0;
            job_function func = nullptr;
            void* data = nullptr;
        };
    }

    static job_slot* s_job_queue = nullptr;
    static uint32 s_queue_mask = 0;
    static uint32 s_worker_count = 0;
    static volatile uint32 s_queue_head = 0;
    static volatile uint32 s_queue_tail = 0;
    static volatile uint32 s_jobs_in_flight = 0;
    static volatile uint32 s_active_workers = 0;
    static volatile uint32 s_is_running = 0;

    static uint32 next_power_of_two(uint32 v) {
        if (v < 2) return 2;
        v--;
        v |= v >> 1;
        v |= v >> 2;
        v |= v >> 4;
        v |= v >> 8;
        v |= v >> 16;
        return v + 1;
    }

    static bool try_execute_one() {
        uint32 pos = void_atomic_load(&s_queue_tail);
        for (;;) {
            job_slot& slot = s_job_queue[pos & s_queue_mask];
            const uint32 seq  = void_atomic_load(&slot.seq);

            if (const auto diff = static_cast<int32>(seq - (pos + 1)); diff == 0) {
                if (void_atomic_compare(&s_queue_tail, pos, pos + 1)) {
                    const job_function fn = slot.func;
                    void* data = slot.data;
                    void_atomic_store(&slot.seq, pos + s_queue_mask + 1);
                    if (fn != nullptr) {
                        fn(data);
                    }
                    void_atomic_decrement(&s_jobs_in_flight);
                    return true;
                }
            } else if (diff < 0) {
                return false;
            }
            pos = void_atomic_load(&s_queue_tail);
        }
    }

    static void worker_thread(const void* user_data) {
        (void)user_data;
        uint32 idle_spins = 0;

        while (void_atomic_load(&s_is_running) != 0) {
            if (try_execute_one()) {
                idle_spins = 0;
            } else if (idle_spins < 64) {
                void_processor_pause();
                idle_spins++;
            } else {
                void_thread_sleep(1);
            }
        }

        void_atomic_decrement(&s_active_workers);
    }

    void job::init(const uint32 max_jobs, VoidArena* arena) {
        const uint32 capacity = next_power_of_two(max_jobs);
        s_queue_mask = capacity - 1;
        s_job_queue = arena_make_array<job_slot>(capacity, arena);
        SOUL_ASSERT(s_job_queue != nullptr);

        for (uint32 i = 0; i < capacity; ++i) {
            s_job_queue[i].seq  = i;
            s_job_queue[i].func = nullptr;
            s_job_queue[i].data = nullptr;
        }

        void_atomic_store(&s_queue_head, 0);
        void_atomic_store(&s_queue_tail, 0);
        void_atomic_store(&s_jobs_in_flight, 0);
        void_atomic_store(&s_is_running, 1);

        uint32 cores = void_get_core_count();
        if (cores < 2) cores = 2;
        s_worker_count = cores - 1;

        void_atomic_store(&s_active_workers, s_worker_count);
        for (uint32 i = 0; i < s_worker_count; ++i) {
            void_thread_create(reinterpret_cast<VoidThreadFunc>(worker_thread), nullptr);
        }
    }

    void job::dispatch(const job_function func, void* data) {
        if (func == nullptr) return;
        void_atomic_increment(&s_jobs_in_flight);

        uint32 pos = void_atomic_load(&s_queue_head);
        for (;;) {
            job_slot& slot = s_job_queue[pos & s_queue_mask];
            const uint32 seq = void_atomic_load(&slot.seq);

            if (const auto diff = static_cast<int32>(seq - pos); diff == 0) {
                if (void_atomic_compare(&s_queue_head, pos, pos + 1)) {
                    slot.func = func;
                    slot.data = data;
                    void_atomic_store(&slot.seq, pos + 1);
                    return;
                }
            } else if (diff < 0) {
                if (!try_execute_one()) {
                    void_processor_pause();
                }
            }
            pos = void_atomic_load(&s_queue_head);
        }
    }

    void job::wait() {
        while (void_atomic_load(&s_jobs_in_flight) > 0) {
            if (!try_execute_one()) {
                void_processor_pause();
            }
        }
    }

    void job::exit() {
        if (s_job_queue == nullptr) return;
        wait();
        void_atomic_store(&s_is_running, 0);
        while (void_atomic_load(&s_active_workers) > 0) {
            void_thread_sleep(1);
        }
        s_job_queue    = nullptr;
        s_worker_count = 0;
    }

    uint32 job::get_worker_count() {
        return s_worker_count;
    }

}