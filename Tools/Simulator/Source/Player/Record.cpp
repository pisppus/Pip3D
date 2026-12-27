#include "Player/Player.hpp"

#include <condition_variable>
#include <cstdio>
#include <deque>

namespace sim
{
    namespace
    {
        constexpr int kRecordFps = 30;
        constexpr size_t kQueueMax = 60;

        SDL_Process *g_process = nullptr;
        SDL_IOStream *g_input = nullptr;
        SDL_Thread *g_writer = nullptr;
        std::mutex g_lock;
        std::condition_variable g_wake;
        std::deque<std::vector<uint16_t>> g_queue;
        bool g_closing = false, g_broken = false;
        uint64_t g_started = 0, g_due = 0;
        int g_width = 0, g_height = 0;
        std::string g_path;

        bool writeAll(const uint16_t *data, size_t bytes)
        {
            const char *p = reinterpret_cast<const char *>(data);
            while (bytes)
            {
                const size_t n = SDL_WriteIO(g_input, p, bytes);
                p += n;
                bytes -= n;
                if (n)
                    continue;
                if (SDL_GetIOStatus(g_input) != SDL_IO_STATUS_NOT_READY)
                    return false;
                SDL_Delay(1);
            }
            return true;
        }

        int SDLCALL writer(void *)
        {
            for (;;)
            {
                std::vector<uint16_t> frame;
                {
                    std::unique_lock<std::mutex> hold(g_lock);
                    g_wake.wait(hold, [] { return g_closing || !g_queue.empty(); });
                    if (g_queue.empty())
                        return 0;
                    frame = std::move(g_queue.front());
                    g_queue.pop_front();
                }
                if (!g_broken && !writeAll(frame.data(), frame.size() * sizeof(uint16_t)))
                    g_broken = true;
            }
        }

        void start()
        {
            State &g = state();
            if (g.shown.empty() || !g.texture)
                return;
            const char *ffmpeg = SDL_getenv("PIP3D_SIM_FFMPEG");
            if (!ffmpeg || !*ffmpeg)
            {
                notify("Recording needs ffmpeg: start the app through Sim.py");
                return;
            }
            g_width = g.shownW;
            g_height = g.shownH;
            g_path = capturePath(".mp4");
            const std::string size = std::to_string(g_width) + "x" + std::to_string(g_height);
            const std::string rate = std::to_string(kRecordFps);
            const std::string zoom = g_width < 640 ? "2" : "1";
            const std::string filter = "scale=iw*" + zoom + ":ih*" + zoom + ":flags=neighbor,pad=ceil(iw/2)*2:ceil(ih/2)*2";
            const char *args[] = {ffmpeg, "-hide_banner", "-loglevel", "error", "-y", "-f", "rawvideo",
                                  "-pix_fmt", "rgb565le", "-s", size.c_str(), "-r", rate.c_str(), "-i",
                                  "-", "-vf", filter.c_str(), "-c:v", "libx264", "-preset", "veryfast",
                                  "-crf", "18", "-pix_fmt", "yuv420p", "-movflags", "+faststart",
                                  g_path.c_str(), nullptr};
            SDL_PropertiesID props = SDL_CreateProperties();
            SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, args);
            SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_APP);
            g_process = SDL_CreateProcessWithProperties(props);
            SDL_DestroyProperties(props);
            g_input = g_process ? SDL_GetProcessInput(g_process) : nullptr;
            if (!g_input)
            {
                notify("Recording could not start");
                return;
            }
            g_closing = g_broken = false;
            g_started = g_due = SDL_GetTicksNS();
            g_writer = SDL_CreateThread(writer, "record", nullptr);
            notify("Recording, F10 to stop");
        }
    }

    bool recording()
    {
        return g_process != nullptr;
    }

    float recordSeconds()
    {
        return recording() ? static_cast<float>(SDL_GetTicksNS() - g_started) * 1e-9f : 0.0f;
    }

    void recordToggle()
    {
        if (recording())
            recordStop();
        else
            start();
    }

    void recordTick()
    {
        if (!recording())
            return;
        State &g = state();
        const uint64_t now = SDL_GetTicksNS(), step = 1000000000ull / kRecordFps;
        if (g.paused || g.shownW != g_width || g.shownH != g_height || now > g_due + 1000000000ull)
        {
            g_due = now;
            return;
        }
        std::lock_guard<std::mutex> hold(g_lock);
        for (; g_due <= now; g_due += step)
            if (g_queue.size() < kQueueMax)
                g_queue.push_back(g.shown);
        g_wake.notify_one();
    }

    void recordStop()
    {
        if (!recording())
            return;
        {
            std::lock_guard<std::mutex> hold(g_lock);
            g_closing = true;
        }
        g_wake.notify_one();
        SDL_WaitThread(g_writer, nullptr);
        SDL_CloseIO(g_input);
        int code = -1;
        SDL_WaitProcess(g_process, true, &code);
        SDL_DestroyProcess(g_process);
        g_process = nullptr;
        g_input = nullptr;
        g_writer = nullptr;
        const bool ok = code == 0 && !g_broken;
        notify(ok ? "Video saved" : "Recording failed, see the terminal");
        if (ok)
            std::printf("[Pip3D] video %s\n", g_path.c_str());
    }
}
