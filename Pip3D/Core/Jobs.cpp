#include "Core/Jobs.hpp"

#include "Core/Display.hpp"
#include "Core/Os.hpp"
#include "Core/Logging.hpp"
#include "Core/Platform.hpp"

namespace pip3D::detail
{
#if PIP3D_TARGET_ESP32
    namespace
    {
        constexpr int MAX_JOBS = 16;
        constexpr int JOB_MASK = MAX_JOBS - 1;
        constexpr uint32_t STACK_SIZE = 3072;
        constexpr int WORKER_PRIORITY = 7;
        constexpr int WORKER_CORE = 0;

        struct Job
        {
            JobFunc func;
            void *userData;
        };

        Job s_jobQueue[MAX_JOBS];
        volatile int s_head = 0;
        volatile int s_tail = 0;

        constexpr uint32_t HELPER_STACK_SIZE = 8192 + (SURFACE_WIDTH > 512 ? static_cast<uint32_t>(SURFACE_WIDTH - 512) * 6u : 0u);
        constexpr int HELPER_PRIORITY = 6;

        os::Task s_workerTask;
        os::Task s_helperTask;
        os::Semaphore s_doneSemaphore;

        PIP3D_FORCE_INLINE void memFence() { __sync_synchronize(); }

        enum : uint32_t
        {
            FORK_IDLE,
            FORK_POSTED,
            FORK_RUNNING,
            FORK_CANCELLED,
            FORK_DONE
        };

        struct Fork
        {
            void (*part)(void *, int);
            void *userData;
            volatile uint32_t state;
        };

        Fork s_fork = {nullptr, nullptr, FORK_IDLE};
        volatile uint32_t s_helperAsleep = 0;
        uint32_t s_spinCycles = 0;

        constexpr uint32_t kSpinMicros = 2000;

        void helperLoop(void *)
        {
            for (;;)
            {
                const uint32_t spinCycles = kSpinMicros * cpuMHz();
                bool posted = false;
                const uint32_t start = cpuCycles();
                while (cpuCycles() - start < spinCycles)
                {
                    if (s_fork.state == FORK_POSTED)
                    {
                        posted = true;
                        break;
                    }
                }
                if (!posted)
                {
                    s_helperAsleep = 1;
                    memFence();
                    if (s_fork.state != FORK_POSTED)
                        os::waitNotify();
                    s_helperAsleep = 0;
                }
                if (!__sync_bool_compare_and_swap(&s_fork.state, FORK_POSTED, FORK_RUNNING))
                    continue;
                s_fork.part(s_fork.userData, 1);
                memFence();
                s_fork.state = FORK_DONE;
            }
        }
    }

    volatile bool JobSystem::s_running = false;
    bool JobSystem::init()
    {
        if (os::kCores < 2)
        {
            s_running = false;
            LOGW(::pip3D::LOG_MODULE_CORE,
                 "JobSystem disabled: the system has one core");
            return false;
        }
        if (s_running)
            return true;

        if (!s_doneSemaphore.create(MAX_JOBS, 0))
        {
            LOGE(::pip3D::LOG_MODULE_CORE,
                 "JobSystem::init: done counting semaphore failed");
            return false;
        }

        s_head = 0;
        s_tail = 0;

        if (!s_workerTask.start(workerLoop, nullptr, "Pip3DJobWorker", STACK_SIZE, WORKER_PRIORITY, WORKER_CORE))
        {
            s_doneSemaphore.destroy();
            LOGE(::pip3D::LOG_MODULE_CORE, "JobSystem::init: the worker task could not start");
            return false;
        }

        s_running = true;

        if (!s_helperTask.start(helperLoop, nullptr, "Pip3DHelper", HELPER_STACK_SIZE, HELPER_PRIORITY, os::coreId() == 0 ? 1 : 0))
            LOGW(::pip3D::LOG_MODULE_CORE, "JobSystem::init: the helper task could not start, one core only");

        return true;
    }

    void JobSystem::shutdown()
    {
        if (!s_running)
            return;

        waitAll();
        s_running = false;
        s_helperTask.kill();

        if (s_workerTask.valid())
        {
            s_workerTask.notify();
            os::delayMs(1);
            s_workerTask.kill();
        }

        s_doneSemaphore.destroy();

        s_head = 0;
        s_tail = 0;
    }

    bool JobSystem::submit(JobFunc func, void *userData)
    {
        if (unlikely(!s_running || !func))
        {
            LOGW(::pip3D::LOG_MODULE_CORE,
                 "JobSystem::submit rejected: running=%d func=%p",
                 (int)s_running, (void *)func);
            return false;
        }

        const int head = s_head;
        const int nextHead = (head + 1) & JOB_MASK;

        if (nextHead == s_tail)
        {
            LOGW(::pip3D::LOG_MODULE_CORE,
                 "JobSystem::submit: queue full, job rejected");
            return false;
        }

        s_jobQueue[head].func = func;
        s_jobQueue[head].userData = userData;
        memFence();
        s_head = nextHead;

        s_workerTask.notify();

        return true;
    }

    bool JobSystem::waitAll()
    {
        if (!s_running)
            return true;

        for (;;)
        {
            while (s_doneSemaphore.tryTake())
            {
            }

            memFence();
            const int pending = (s_head - s_tail + MAX_JOBS) & JOB_MASK;

            if (pending == 0)
                return true;

            s_doneSemaphore.take();
        }
    }

    void JobSystem::runTwo(void (*part)(void *, int), void *userData)
    {
        if (!s_running)
        {
            part(userData, 0);
            part(userData, 1);
            return;
        }

        if (!s_helperTask.valid())
        {
            part(userData, 0);
            part(userData, 1);
            return;
        }

        s_fork.part = part;
        s_fork.userData = userData;
        memFence();
        s_fork.state = FORK_POSTED;
        memFence();
        if (s_helperAsleep)
            s_helperTask.notify();

        part(userData, 0);

        if (__sync_bool_compare_and_swap(&s_fork.state, FORK_POSTED, FORK_CANCELLED))
        {
            part(userData, 1);
        }
        else
        {
            const uint32_t t0 = cpuCycles();
            while (s_fork.state != FORK_DONE)
            {
            }
            s_spinCycles += cpuCycles() - t0;
        }
        memFence();
    }

    uint32_t JobSystem::takeSpinCycles()
    {
        const uint32_t c = s_spinCycles;
        s_spinCycles = 0;
        return c;
    }

    void JobSystem::workerLoop(void *param)
    {
        (void)param;

        for (;;)
        {
            os::waitNotify();

            if (!s_running)
                return;

            for (;;)
            {
                const int tail = s_tail;
                if (tail == s_head)
                    break;

                memFence();
                const Job job = s_jobQueue[tail];
                s_tail = (tail + 1) & JOB_MASK;

                if (job.func)
                    job.func(job.userData);

                s_doneSemaphore.give();
            }
        }
    }

#else

    volatile bool JobSystem::s_running = false;

    bool JobSystem::init()
    {
        s_running = false;
        return false;
    }

    void JobSystem::shutdown() { s_running = false; }

    bool JobSystem::submit(JobFunc func, void *userData)
    {
        if (!func)
            return false;
        func(userData);
        return true;
    }

    bool JobSystem::waitAll() { return true; }

    void JobSystem::runTwo(void (*part)(void *, int), void *userData)
    {
        part(userData, 0);
        part(userData, 1);
    }

    uint32_t JobSystem::takeSpinCycles() { return 0; }

#endif
}
