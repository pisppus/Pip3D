#include "Player/Player.hpp"
#include "Common/Job.hpp"

#include <Host.hpp>

#include <cstdio>
#include <cstring>
#include <deque>

#if defined(_WIN32)
#include <fcntl.h>
#include <io.h>
#define PIPE(fds) _pipe(fds, 1 << 16, _O_BINARY)
#define DUP _dup
#define DUP2 _dup2
#define READ _read
#define WRITE _write
#define FILENO _fileno
#else
#include <unistd.h>
#define PIPE(fds) pipe(fds)
#define DUP dup
#define DUP2 dup2
#define READ read
#define WRITE write
#define FILENO fileno
#endif

namespace sim
{
    namespace
    {
        constexpr size_t kMaxLines = 4000;

        std::mutex g_lock;
        std::deque<Line> g_lines;
        size_t g_first = 0;
        std::string g_partial;
        int g_terminal = -1;

        LineKind kindOf(const std::string &s, Severity severity)
        {
            if (severity == Severity::Error || s.rfind("E (", 0) == 0)
                return LineKind::Error;
            if (severity == Severity::Warning || s.rfind("W (", 0) == 0)
                return LineKind::Warning;
            if (s.rfind("[Pip3D]", 0) == 0)
                return LineKind::System;
            return LineKind::Info;
        }

        std::string readable(std::string text)
        {
            size_t odd = 0;
            for (unsigned char c : text)
                odd += (c < 32 && c != '\t' && c != '\r' && c != '\n' && c != '\x1b') || c == 127;
            if (odd * 8 > text.size())
                return "[" + std::to_string(text.size()) + " bytes of binary data]";
            std::string clean;
            for (size_t i = 0; i < text.size(); ++i)
            {
                const char c = text[i];
                if (c == '\x1b')
                {
                    while (i + 1 < text.size() && text[i] != 'm')
                        ++i;
                }
                else if (c == '\t')
                    clean += "    ";
                else if (static_cast<unsigned char>(c) >= 32)
                    clean += c;
            }
            return clean;
        }

        void push(std::string text, LineKind kind)
        {
            std::lock_guard<std::mutex> hold(g_lock);
            g_lines.push_back({std::move(text), SDL_GetTicks(), kind});
            if (g_lines.size() > kMaxLines)
            {
                g_lines.pop_front();
                ++g_first;
            }
        }

        void output(const std::string &raw)
        {
            std::string text = readable(raw);
            const LineKind kind = kindOf(text, severityOf(raw));
            push(std::move(text), kind);
        }

        int SDLCALL reader(void *fd)
        {
            const int in = static_cast<int>(reinterpret_cast<intptr_t>(fd));
            char buf[4096];
            for (;;)
            {
                const int n = static_cast<int>(READ(in, buf, sizeof(buf)));
                if (n <= 0)
                    return 0;
                if (g_terminal >= 0)
                    (void)WRITE(g_terminal, buf, n);
                g_partial.append(buf, static_cast<size_t>(n));
                size_t at;
                while ((at = g_partial.find('\n')) != std::string::npos)
                {
                    output(g_partial.substr(0, at));
                    g_partial.erase(0, at + 1);
                }
                if (g_partial.size() > 8192)
                {
                    output(g_partial);
                    g_partial.clear();
                }
            }
        }
    }

    void logStart()
    {
        int fds[2];
        std::fflush(stdout);
        if (PIPE(fds) != 0)
            return;
        g_terminal = DUP(FILENO(stdout));
        DUP2(fds[1], FILENO(stdout));
#if defined(_WIN32)
        std::setvbuf(stdout, nullptr, _IONBF, 0);
#else
        std::setvbuf(stdout, nullptr, _IOLBF, 1 << 14);
#endif
        SDL_DetachThread(SDL_CreateThread(reader, "console", reinterpret_cast<void *>(static_cast<intptr_t>(fds[0]))));
    }

    void logStop()
    {
        std::fflush(stdout);
        if (g_terminal >= 0)
            DUP2(g_terminal, FILENO(stdout));
    }

    void logLines(std::vector<Line> &out, size_t &seen)
    {
        std::lock_guard<std::mutex> hold(g_lock);
        if (seen < g_first)
            seen = g_first;
        for (size_t i = seen - g_first; i < g_lines.size(); ++i)
            out.push_back(g_lines[i]);
        seen = g_first + g_lines.size();
    }

    void logClear()
    {
        std::lock_guard<std::mutex> hold(g_lock);
        g_first += g_lines.size();
        g_lines.clear();
    }

    void logAdd(const std::string &text, LineKind kind)
    {
        push(readable(text), kind);
    }

    void send(const std::string &line, bool echo)
    {
        const std::string text = line + "\n";
        pipcore::desktop::Runtime::instance().serialFeed(text.data(), text.size());
        if (echo)
            push(line, LineKind::Command);
    }
}
