#pragma once

#include <cstdio>

namespace pip3D
{
    namespace Bake
    {
        inline int g_bakeResult = 0;

        void restoreConsole() noexcept;

        template <typename... Args>
        void say(const char *format, Args... args)
        {
            std::printf("\033[36m[Pip3D]\033[0m ");
            std::printf(format, args...);
            std::printf("\n");
            std::fflush(stdout);
        }

        template <typename... Args>
        void warn(const char *format, Args... args)
        {
            std::printf("\033[33m[Pip3D] ");
            std::printf(format, args...);
            std::printf("\033[0m\n");
        }

        template <typename... Args>
        void complain(const char *format, Args... args)
        {
            std::printf("\033[91m[Pip3D] ");
            std::printf(format, args...);
            std::printf("\033[0m\n");
        }
    }
}
