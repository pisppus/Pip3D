#include "Player/Player.hpp"

#include <Host.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>

namespace sim
{
    namespace
    {
        using pipcore::desktop::Runtime;
    }

    void present(void *)
    {
        State &g = state();
        Runtime &rt = Runtime::instance();
        const std::vector<uint16_t> &src = rt.frame565();
        std::unique_lock<std::mutex> hold(g.lock);
        g.frame.resize(src.size());
        for (size_t i = 0; i < src.size(); ++i)
            g.frame[i] = static_cast<uint16_t>((src[i] << 8) | (src[i] >> 8));
        g.width = rt.width();
        g.height = rt.height();
        if (g.history.size() != static_cast<size_t>(kHistory))
            g.history.assign(kHistory, {});
        g.history[g.histHead] = g.frame;
        g.histHead = (g.histHead + 1) % kHistory;
        g.histCount = std::min(g.histCount + 1, kHistory);
        if (g.view > 0)
            g.view = std::min(g.view + 1, g.histCount - 1);
        g.fresh = true;
        g.frames.fetch_add(1);
        if (g.paused)
        {
            if (g.steps > 0)
                --g.steps;
            if (g.steps == 0)
                rt.setClockStopped(true);
        }
        g.resume.wait(hold, [&g] { return (!g.paused || g.steps > 0) || Runtime::instance().shouldQuit(); });
        if (g.paused && g.steps > 0)
            rt.setClockStopped(false);
        hold.unlock();
        feedControls();
    }

    void resizeFor(float k)
    {
        State &g = state();
        if (!g.shownW || g.fullscreen)
            return;
        const float share = g.set.console ? g.set.consoleShare : 0.0f;
        const float w = g.shownW * k + (g.set.stats ? sideWidth() : 0.0f);
        const float h = (barHeight() + g.shownH * k) / (1.0f - share);
        SDL_SetWindowSize(g.window, static_cast<int>(std::ceil(w)), static_cast<int>(std::ceil(h)));
    }

    void fitWindow()
    {
        State &g = state();
        SDL_Rect usable{0, 0, 1280, 720};
        SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(g.window), &usable);
        float k = kScales[g.set.scale];
        if (k == 0.0f)
        {
            k = 1.0f;
            while (g.shownW * (k + 1) + sideWidth() <= usable.w * 0.8f && g.shownH * (k + 1) + barHeight() <= usable.h * 0.8f)
                k += 1.0f;
        }
        resizeFor(k);
        SDL_SetWindowPosition(g.window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    }

    void upload()
    {
        State &g = state();
        bool changed = g.textureDirty;
        {
            std::lock_guard<std::mutex> hold(g.lock);
            if (g.view > 0 && (g.viewDirty || g.fresh))
            {
                const int slot = ((g.histHead - 1 - g.view) % kHistory + kHistory) % kHistory;
                g.shown = g.history[slot];
                changed = true;
            }
            else if (g.view == 0 && (g.fresh || g.viewDirty))
            {
                g.shown = g.frame;
                changed = true;
            }
            g.fresh = g.viewDirty = false;
            if (changed)
                g.shownW = g.width, g.shownH = g.height;
        }
        if (!changed || g.shown.empty())
            return;
        g.textureDirty = false;
        const int w = g.shownW, h = g.shownH;
        const SDL_PixelFormat format = g.set.smooth ? SDL_PIXELFORMAT_XRGB8888 : SDL_PIXELFORMAT_RGB565;
        const bool first = !g.texture;
        if (!g.texture || g.texture->w != w || g.texture->h != h || g.texture->format != format)
        {
            if (g.texture)
                SDL_DestroyTexture(g.texture);
            g.texture = SDL_CreateTexture(g.renderer, format, SDL_TEXTUREACCESS_STREAMING, w, h);
            if (first)
                fitWindow();
        }
        if (g.set.smooth)
        {
            g.smoothed.resize(static_cast<size_t>(w) * h);
            smoothFrame(g.shown.data(), w, h, g.smoothed.data());
            SDL_SetTextureScaleMode(g.texture, SDL_SCALEMODE_NEAREST);
            SDL_UpdateTexture(g.texture, nullptr, g.smoothed.data(), w * 4);
        }
        else
        {
            SDL_SetTextureScaleMode(g.texture, SDL_SCALEMODE_PIXELART);
            SDL_UpdateTexture(g.texture, nullptr, g.shown.data(), w * 2);
        }
    }

    void layout(float winW, float winH)
    {
        State &g = state();
        if (!g.texture)
            return;
        const float top = g.fullscreen ? 0.0f : barHeight();
        const float bottom = std::floor(winH * g.set.consoleShare * g.consoleT);
        const float side = std::floor(sideWidth() * g.statsT);
        const float areaW = std::max(winW - side, 16.0f), areaH = std::max(winH - top - bottom, 16.0f);
        const float tw = static_cast<float>(g.texture->w), th = static_cast<float>(g.texture->h);
        const float fit = std::min(areaW / tw, areaH / th);
        const float want = kScales[g.set.scale];
        float k = want > 0.0f ? std::min(want, fit) : fit;
        if (want == 0.0f && !g.set.smooth && k >= 1.0f)
            k = std::floor(k);
        g.screen = {std::floor((areaW - tw * k) * 0.5f), top + std::floor((areaH - th * k) * 0.5f), std::floor(tw * k), std::floor(th * k)};
    }

    void drawScreen(float density)
    {
        State &g = state();
        if (!g.texture)
            return;
        if (!g.set.smooth)
        {
            SDL_RenderTexture(g.renderer, g.texture, nullptr, &g.screen);
            return;
        }
        const int n = std::max(1, static_cast<int>(g.screen.w * density / static_cast<float>(g.texture->w)));
        const int tw = g.texture->w * n, th = g.texture->h * n;
        if (n == 1)
        {
            SDL_SetTextureScaleMode(g.texture, SDL_SCALEMODE_LINEAR);
            SDL_RenderTexture(g.renderer, g.texture, nullptr, &g.screen);
            return;
        }
        if (!g.target || g.target->w != tw || g.target->h != th)
        {
            if (g.target)
                SDL_DestroyTexture(g.target);
            g.target = SDL_CreateTexture(g.renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_TARGET, tw, th);
            SDL_SetTextureScaleMode(g.target, SDL_SCALEMODE_LINEAR);
        }
        SDL_SetTextureScaleMode(g.texture, SDL_SCALEMODE_NEAREST);
        SDL_SetRenderTarget(g.renderer, g.target);
        SDL_SetRenderScale(g.renderer, 1.0f, 1.0f);
        SDL_RenderTexture(g.renderer, g.texture, nullptr, nullptr);
        SDL_SetRenderTarget(g.renderer, nullptr);
        SDL_SetRenderScale(g.renderer, density, density);
        SDL_RenderTexture(g.renderer, g.target, nullptr, &g.screen);
    }

    void saveCover()
    {
        State &g = state();
        const char *path = SDL_getenv("PIP3D_SIM_COVER");
        if (!path || !*path || g.shown.empty() || !g.texture)
            return;
        if (SDL_Surface *s = SDL_CreateSurfaceFrom(g.shownW, g.shownH, SDL_PIXELFORMAT_RGB565, g.shown.data(), g.shownW * 2))
        {
            SDL_SavePNG(s, path);
            SDL_DestroySurface(s);
        }
    }

    std::string capturePath(const char *extension)
    {
        const char *dir = SDL_getenv("PIP3D_SIM_SHOTS");
        const std::string folder = dir && *dir ? dir : ".";
        SDL_CreateDirectory(folder.c_str());
        char name[64];
        const std::time_t t = std::time(nullptr);
        std::strftime(name, sizeof(name), "%Y%m%d-%H%M%S", std::localtime(&t));
        return folder + "/" + PIP3D_APP_NAME + "-" + name + extension;
    }

    void screenshot()
    {
        State &g = state();
        if (g.shown.empty() || !g.texture)
            return;
        const std::string path = capturePath(".png");
        SDL_Surface *s = SDL_CreateSurfaceFrom(g.shownW, g.shownH, SDL_PIXELFORMAT_RGB565, g.shown.data(), g.shownW * 2);
        const bool ok = s && SDL_SavePNG(s, path.c_str());
        SDL_DestroySurface(s);
        notify(ok ? "Screenshot saved" : "Screenshot failed");
        if (ok)
            std::printf("[Pip3D] screenshot %s\n", path.c_str());
    }
}
