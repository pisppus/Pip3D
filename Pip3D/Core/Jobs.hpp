#pragma once

#include "Core/Platform.hpp"

namespace pip3D::detail
{
    using JobFunc = void (*)(void *userData);
    class JobSystem
    {
    public:
        static bool init();
        static void shutdown();
        static bool submit(JobFunc func, void *userData = nullptr);
        static bool waitAll();
        static void runTwo(void (*part)(void *userData, int index), void *userData);

        static uint32_t takeSpinCycles();

        PIP3D_FORCE_INLINE static bool isEnabled() { return s_running; }

    private:
        static volatile bool s_running;
        static void workerLoop(void *param);
    };
}
