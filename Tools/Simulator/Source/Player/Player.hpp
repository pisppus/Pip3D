#pragma once

#include "Ui/Ui.hpp"

#include <SDL3/SDL.h>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace sim
{
    inline constexpr float kSpeeds[] = {0.25f, 0.5f, 1.0f, 2.0f, 4.0f};
    inline constexpr const char *kSpeedNames[] = {"0.25x", "0.5x", "1x", "2x", "4x"};
    inline constexpr int kNormalSpeed = 2;
    inline constexpr float kScales[] = {0.0f, 1.0f, 1.5f, 2.0f, 2.5f, 3.0f, 4.0f};
    inline constexpr const char *kScaleNames[] = {"Fit", "1x", "1.5x", "2x", "2.5x", "3x", "4x"};
    inline constexpr int kHistory = 180;

    enum class LineKind : uint8_t
    {
        Info,
        Warning,
        Error,
        Command,
        System
    };

    struct Line
    {
        std::string text;
        uint64_t ms;
        LineKind kind;
    };

    struct Settings
    {
        int scale = 0;
        bool smooth = false;
        bool stats = true;
        bool console = false;
        float consoleShare = 0.32f;
        int speed = kNormalSpeed;
        bool autoBuild = true;
        char screen[16] = {};
    };

    struct LookSample
    {
        uint64_t at = 0;
        double yaw = 0.0, pitch = 0.0;
    };

    constexpr uint32_t kLookSamples = 32;

    struct Controls
    {
        std::mutex lock;
        float forward = 0.0f, right = 0.0f, up = 0.0f;
        int flags = 0, taps = 0;
        LookSample path[kLookSamples];
        uint32_t samples = 0;
        float delay = 0.0f;
    };

    struct State
    {
        SDL_Window *window = nullptr;
        SDL_Renderer *renderer = nullptr;
        SDL_Texture *texture = nullptr;
        SDL_Texture *target = nullptr;
        SDL_AudioStream *audio = nullptr;
        SDL_Gamepad *pad = nullptr;
        int audioRate = 44100;
        std::string exe;

        std::mutex lock;
        std::condition_variable resume;
        std::vector<uint16_t> frame, shown;
        std::vector<uint32_t> smoothed;
        std::vector<std::vector<uint16_t>> history;
        int histHead = 0, histCount = 0, view = 0;
        bool viewDirty = false, textureDirty = false;
        int width = 0, height = 0, shownW = 0, shownH = 0;
        bool fresh = false;
        bool paused = false;
        int steps = 0;
        std::atomic<uint32_t> frames{0};
        std::atomic<bool> appDone{false};

        Settings set;
        Controls controls;
        bool fullscreen = false;
        bool flying = false;
        bool latched = false;
        bool touching = false;
        bool barHover = false;
        SDL_FRect screen{};
        float appFps = 0.0f;
        float consoleT = 0.0f, statsT = 0.0f, barT = 1.0f;
        std::string notice;
        uint64_t noticeAt = 0, noticeUntil = 0;
    };

    State &state();

    void settingsLoad(const std::string &path);
    void settingsSave();
    void settingsFlush();

    void present(void *user);
    void upload();
    void layout(float width, float height);
    void drawScreen(float density);
    void fitWindow();
    void resizeFor(float scale);
    void saveCover();
    void screenshot();
    [[nodiscard]] std::string capturePath(const char *extension);

    void recordToggle();
    void recordTick();
    void recordStop();
    [[nodiscard]] bool recording();
    [[nodiscard]] float recordSeconds();

    bool handleEvent(const SDL_Event &e, float &lookX, float &lookY);
    void readControls(float dt, float lookX, float lookY);
    void feedControls();

    void setPaused(bool paused);
    void step();
    void stepBack();
    void setScale(int index);
    void setSpeed(int index);
    void toggleStats();
    void toggleConsole();
    void setFullscreen(bool on);
    void restart();
    void notify(const std::string &text);

    void logStart();
    void logStop();
    void logLines(std::vector<Line> &out, size_t &seen);
    void logClear();
    void logAdd(const std::string &text, LineKind kind);
    void send(const std::string &line, bool echo = true);

    [[nodiscard]] float barHeight();
    [[nodiscard]] float sideWidth();
    void drawUi();
    void drawToolbar(float width);
    void drawStats(float width, float height);
    void drawOverlays(float width);
    void drawConsole(float width, float height);
    void smoothFrame(const uint16_t *src, int w, int h, uint32_t *dst);

    void reloadStart();
    void reloadPoll();
    void rebuild();
    [[nodiscard]] bool reloadEnabled();
    [[nodiscard]] bool rebuilding();
    [[nodiscard]] float rebuildProgress();
}
