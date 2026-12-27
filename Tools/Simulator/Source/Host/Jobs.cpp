#include "Core/Jobs.hpp"
#include "Core/Os.hpp"

#include <atomic>
#include <thread>

#if defined(__x86_64__) || defined(_M_X64)
#include <immintrin.h>
#endif

namespace pip3D::detail
{
    namespace
    {
        enum : uint32_t
        {
            kIdle,
            kPosted,
            kRunning,
            kCancelled,
            kDone
        };

        struct Fork
        {
            void (*part)(void *, int) = nullptr;
            void *data = nullptr;
            std::atomic<uint32_t> state{kIdle};
        };

        Fork g_fork;
        constexpr int kSpins = 4000;

        void relax()
        {
#if defined(__x86_64__) || defined(_M_X64)
            _mm_pause();
#else
            std::this_thread::yield();
#endif
        }

        template <class Ready>
        void waitFor(Ready ready)
        {
            for (int i = 0; i < kSpins; ++i)
            {
                if (ready(g_fork.state.load(std::memory_order_acquire)))
                    return;
                relax();
            }
            for (uint32_t s = g_fork.state.load(std::memory_order_acquire); !ready(s); s = g_fork.state.load(std::memory_order_acquire))
                g_fork.state.wait(s, std::memory_order_acquire);
        }

        void helperLoop()
        {
            os::g_coreId = 1;
            for (;;)
            {
                waitFor([](uint32_t s) { return s == kPosted; });
                uint32_t expected = kPosted;
                if (!g_fork.state.compare_exchange_strong(expected, kRunning, std::memory_order_acq_rel))
                    continue;
                g_fork.part(g_fork.data, 1);
                g_fork.state.store(kDone, std::memory_order_release);
                g_fork.state.notify_all();
            }
        }
    }

    volatile bool JobSystem::s_running = false;

    bool JobSystem::init()
    {
        if (std::thread::hardware_concurrency() < 2)
            return false;
        static const bool started = [] {
            std::thread(helperLoop).detach();
            return true;
        }();
        s_running = started;
        return true;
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
        if (!s_running)
        {
            part(userData, 0);
            part(userData, 1);
            return;
        }
        g_fork.part = part;
        g_fork.data = userData;
        g_fork.state.store(kPosted, std::memory_order_release);
        g_fork.state.notify_all();

        part(userData, 0);

        uint32_t expected = kPosted;
        if (g_fork.state.compare_exchange_strong(expected, kCancelled, std::memory_order_acq_rel))
            part(userData, 1);
        else
            waitFor([](uint32_t s) { return s == kDone; });
    }

    uint32_t JobSystem::takeSpinCycles() { return 0; }
}
