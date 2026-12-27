#include <cstdio>

#include "Common/Console.hpp"
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <io.h>
#include <windows.h>
#define dup _dup
#define dup2 _dup2
#define fileno _fileno
constexpr const char *kNowhere = "NUL";
#else
#include <unistd.h>
constexpr const char *kNowhere = "/dev/null";
#endif

extern "C" void app_main(void);

namespace
{
    int g_console = -1;
}

void pip3D::Bake::restoreConsole() noexcept
{
    if (g_console < 0)
        return;
    std::fflush(stdout);
    dup2(g_console, fileno(stdout));
}

int main()
{
#if defined(_WIN32)
    SetConsoleOutputCP(CP_UTF8);
    const HANDLE console = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    if (GetConsoleMode(console, &mode))
        SetConsoleMode(console, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
#endif
    g_console = dup(fileno(stdout));
    if (!std::freopen(kNowhere, "w", stdout))
        return 1;
    app_main();
    return pip3D::Bake::g_bakeResult;
}
