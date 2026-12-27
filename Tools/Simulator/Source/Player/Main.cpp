#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include "Player/Player.hpp"

#include <Host.hpp>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>

#if !defined(_WIN32)
#include <unistd.h>
#endif

extern "C" void app_main();

namespace sim
{
    namespace
    {
        using pipcore::desktop::Runtime;

        constexpr int kAppStack = 64 * 1024 * 1024;
        constexpr uint64_t kQuitGraceMs = 400;

        State g;

        int SDLCALL appThread(void *)
        {
            app_main();
            g.appDone = true;
            return 0;
        }

        int SDLCALL terminalThread(void *)
        {
            char line[512];
            while (std::fgets(line, sizeof(line), stdin))
                Runtime::instance().serialFeed(line, std::strlen(line));
            return 0;
        }

        void SDLCALL feedAudio(void *, SDL_AudioStream *stream, int need, int)
        {
            static std::vector<int16_t> buf;
            const size_t frames = static_cast<size_t>(need) / 4;
            if (!frames)
                return;
            buf.resize(frames * 2);
            if (g.paused)
                std::memset(buf.data(), 0, frames * 4);
            else
                pipcore::desktop::platform().soundOut().pull(buf.data(), frames);
            SDL_PutAudioStreamData(stream, buf.data(), static_cast<int>(frames * 4));
        }

        void openAudio()
        {
            const SDL_AudioSpec spec{SDL_AUDIO_S16, 2, g.audioRate};
            g.audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, feedAudio, nullptr);
            if (g.audio)
                SDL_ResumeAudioStreamDevice(g.audio);
            else
                std::printf("[Pip3D] no sound: %s\n", SDL_GetError());
        }

        void syncAudio()
        {
            const int rate = static_cast<int>(pipcore::desktop::platform().soundOut().sampleRate());
            if (!g.audio || rate == g.audioRate)
                return;
            g.audioRate = rate;
            const SDL_AudioSpec spec{SDL_AUDIO_S16, 2, rate};
            SDL_SetAudioStreamFormat(g.audio, &spec, nullptr);
        }

        void updateFps()
        {
            static uint64_t start = 0;
            static uint32_t counted = 0;
            const uint64_t now = SDL_GetTicks();
            const uint32_t frames = g.frames.load();
            if (!start)
                start = now, counted = frames;
            if (now - start < 1000)
                return;
            g.appFps = static_cast<float>(frames - counted) * 1000.0f / static_cast<float>(now - start);
            start = now;
            counted = frames;
        }

        [[noreturn]] void quit(int code, bool again = false)
        {
            recordStop();
            saveCover();
            Runtime::instance().requestQuit();
            {
                std::lock_guard<std::mutex> hold(g.lock);
                g.paused = false;
            }
            g.resume.notify_all();
            const uint64_t until = SDL_GetTicks() + kQuitGraceMs;
            while (!g.appDone && SDL_GetTicks() < until)
                SDL_Delay(5);
            settingsSave();
            ui::shutdown();
            if (g.audio)
                SDL_DestroyAudioStream(g.audio);
            SDL_Quit();
#if !defined(_WIN32)
            if (again)
            {
                logStop();
                char *const args[] = {g.exe.data(), nullptr};
                execv(g.exe.c_str(), args);
                code = 1;
            }
#else
            (void)again;
#endif
            std::fflush(stdout);
            std::_Exit(code);
        }

        bool start(const char *exe)
        {
            g.exe = exe;
            logStart();
            if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD))
            {
                std::printf("[Pip3D] SDL: %s\n", SDL_GetError());
                return false;
            }
            const std::string title = std::string("Pip3D  \xC2\xB7  ") + PIP3D_APP_NAME;
            if (!SDL_CreateWindowAndRenderer(title.c_str(), 960, 680,
                                             SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN, &g.window,
                                             &g.renderer))
            {
                std::printf("[Pip3D] window: %s\n", SDL_GetError());
                return false;
            }
            SDL_SetRenderVSync(g.renderer, 1);
            SDL_SetWindowMinimumSize(g.window, 420, 300);
            SDL_StartTextInput(g.window);
            ImGui::CreateContext();
            const char *ini = SDL_getenv("PIP3D_SIM_INI");
            settingsLoad(ini ? ini : "");
            ui::init(g.window, g.renderer);
            setSpeed(g.set.speed);
            reloadStart();
            openAudio();

            pipcore::desktop::platform().setHeap(256u * 1024u * 1024u, 64u * 1024u * 1024u);
            Runtime::instance().attach({present, nullptr});

            SDL_PropertiesID props = SDL_CreateProperties();
            SDL_SetPointerProperty(props, SDL_PROP_THREAD_CREATE_ENTRY_FUNCTION_POINTER, reinterpret_cast<void *>(appThread));
            SDL_SetStringProperty(props, SDL_PROP_THREAD_CREATE_NAME_STRING, "app_main");
            SDL_SetNumberProperty(props, SDL_PROP_THREAD_CREATE_STACKSIZE_NUMBER, kAppStack);
            SDL_Thread *app = SDL_CreateThreadWithProperties(props);
            SDL_DestroyProperties(props);
            if (!app)
            {
                std::printf("[Pip3D] app thread: %s\n", SDL_GetError());
                return false;
            }
            SDL_DetachThread(app);
            SDL_DetachThread(SDL_CreateThread(terminalThread, "terminal", nullptr));
            return true;
        }

        void frame(float dt, float lookX, float lookY)
        {
            upload();
            recordTick();
            static bool shown = false;
            if (!shown && (g.texture || SDL_GetTicks() > 2000))
            {
                SDL_ShowWindow(g.window);
                shown = true;
            }
            syncAudio();
            updateFps();
            reloadPoll();
            settingsFlush();
            if (!g.paused)
                readControls(dt, lookX, lookY);

            g.consoleT = ui::animate(1001, g.set.console && !g.fullscreen ? 1.0f : 0.0f, 16.0f);
            g.statsT = ui::animate(1002, g.set.stats && !g.fullscreen ? 1.0f : 0.0f, 16.0f);
            int w, h;
            SDL_GetWindowSize(g.window, &w, &h);
            layout(static_cast<float>(w), static_cast<float>(h));
            const float density = SDL_GetWindowPixelDensity(g.window);
            SDL_SetRenderScale(g.renderer, density, density);
            SDL_SetRenderDrawColor(g.renderer, 0, 0, 0, 255);
            SDL_RenderClear(g.renderer);
            drawScreen(density);
            drawUi();
        }
    }

    State &state()
    {
        return g;
    }

    void setPaused(bool paused)
    {
        {
            std::lock_guard<std::mutex> hold(g.lock);
            g.paused = paused;
            g.steps = 0;
            if (!paused && g.view)
            {
                g.view = 0;
                g.viewDirty = true;
            }
        }
        Runtime::instance().setClockStopped(paused);
        g.resume.notify_all();
    }

    void step()
    {
        {
            std::lock_guard<std::mutex> hold(g.lock);
            if (g.paused && g.view > 0)
            {
                --g.view;
                g.viewDirty = true;
                return;
            }
            g.paused = true;
            g.steps = 1;
        }
        g.resume.notify_all();
    }

    void stepBack()
    {
        if (!g.paused)
            setPaused(true);
        std::lock_guard<std::mutex> hold(g.lock);
        if (g.view + 1 < g.histCount)
        {
            ++g.view;
            g.viewDirty = true;
        }
    }

    void setScale(int index)
    {
        g.set.scale = std::clamp(index, 0, static_cast<int>(std::size(kScales)) - 1);
        if (g.set.scale > 0)
            resizeFor(kScales[g.set.scale]);
    }

    void setSpeed(int index)
    {
        g.set.speed = std::clamp(index, 0, static_cast<int>(std::size(kSpeeds)) - 1);
        Runtime::instance().setTimeScale(kSpeeds[g.set.speed]);
    }

    void toggleStats()
    {
        g.set.stats = !g.set.stats;
        setScale(g.set.scale);
    }

    void toggleConsole()
    {
        g.set.console = !g.set.console;
        setScale(g.set.scale);
    }

    void restart()
    {
#if !defined(_WIN32)
        if (access(g.exe.c_str(), X_OK) == 0)
            quit(0, true);
#endif
        const char *args[] = {g.exe.c_str(), nullptr};
        if (SDL_Process *p = SDL_CreateProcess(args, false))
        {
            SDL_DestroyProcess(p);
            quit(0);
        }
        notify("Restart failed");
    }

    void setFullscreen(bool on)
    {
        g.fullscreen = on;
        SDL_SetWindowFullscreen(g.window, on);
    }

    void notify(const std::string &text)
    {
        g.notice = text;
        g.noticeAt = SDL_GetTicks();
        g.noticeUntil = g.noticeAt + 1800;
    }
}

int main(int, char **argv)
{
    using namespace sim;
    if (!start(argv[0]))
        return 1;
    State &g = state();
    uint64_t last = SDL_GetTicksNS();
    for (;;)
    {
        float lookX = 0, lookY = 0;
        SDL_Event e;
        if (SDL_WaitEventTimeout(&e, 4))
        {
            do
            {
                if (!handleEvent(e, lookX, lookY))
                    quit(0);
            } while (SDL_PollEvent(&e));
        }
        if (pipcore::desktop::Runtime::instance().shouldQuit())
            quit(0);
        const uint64_t now = SDL_GetTicksNS();
        const float dt = std::min(static_cast<float>(now - last) * 1e-9f, 0.1f);
        last = now;
        frame(dt, lookX, lookY);
        SDL_RenderPresent(g.renderer);
    }
}
