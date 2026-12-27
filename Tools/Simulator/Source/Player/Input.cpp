#include "Player/Player.hpp"

#include <Host.hpp>
#include <imgui_impl_sdl3.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>

namespace sim
{
    namespace
    {
        using pipcore::desktop::Runtime;

        constexpr float kFlySpeed = 6.0f;
        constexpr float kMouseLook = 0.18f;
        constexpr float kStickLook = 140.0f;
        constexpr float kDeadZone = 0.18f;
        constexpr uint64_t kGrabQuietNs = 80000000;

        uint64_t g_grabbedAt = 0;

        bool inScreen(float x, float y)
        {
            const SDL_FRect &r = state().screen;
            return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h;
        }

        void touch(float x, float y, bool down)
        {
            State &g = state();
            const float sx = (x - g.screen.x) * static_cast<float>(g.texture ? g.texture->w : 1) / std::max(g.screen.w, 1.0f);
            const float sy = (y - g.screen.y) * static_cast<float>(g.texture ? g.texture->h : 1) / std::max(g.screen.h, 1.0f);
            Runtime::instance().setTouch(down, static_cast<int16_t>(sx), static_cast<int16_t>(sy));
        }

        void setFlying(bool on)
        {
            State &g = state();
            if (on && !g.flying)
                g_grabbedAt = SDL_GetTicksNS();
            g.flying = on;
            if (!on)
                g.latched = false;
            SDL_SetWindowRelativeMouseMode(g.window, on);
        }

        float stick(SDL_GamepadAxis axis)
        {
            State &g = state();
            if (!g.pad)
                return 0.0f;
            const float v = static_cast<float>(SDL_GetGamepadAxis(g.pad, axis)) / 32767.0f;
            return std::fabs(v) < kDeadZone ? 0.0f : (v - std::copysign(kDeadZone, v)) / (1.0f - kDeadZone);
        }

        void key(const SDL_KeyboardEvent &k)
        {
            State &g = state();
            const bool typing = ImGui::GetIO().WantTextInput;
            switch (k.key)
            {
            case SDLK_F1:
                toggleStats();
                break;
            case SDLK_F2:
                toggleConsole();
                break;
            case SDLK_F5:
                restart();
                break;
            case SDLK_F6:
                setPaused(!g.paused);
                break;
            case SDLK_F7:
                stepBack();
                break;
            case SDLK_F8:
                step();
                break;
            case SDLK_F9:
                rebuild();
                break;
            case SDLK_F10:
                recordToggle();
                break;
            case SDLK_F11:
                setFullscreen(!g.fullscreen);
                break;
            case SDLK_F12:
                screenshot();
                break;
            case SDLK_ESCAPE:
                if (g.flying)
                    setFlying(false);
                else if (g.fullscreen)
                    setFullscreen(false);
                break;
            case SDLK_RETURN:
                if (k.mod & SDL_KMOD_ALT)
                    setFullscreen(!g.fullscreen);
                else if (!typing && !g.flying)
                    Runtime::instance().serialFeed("\n", 1);
                break;
            default:
                break;
            }
        }
    }

    static void letter(const SDL_KeyboardEvent &k)
    {
        if (!state().latched || ImGui::GetIO().WantTextInput || (k.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI)))
            return;
        char c = 0;
        if (k.scancode >= SDL_SCANCODE_A && k.scancode <= SDL_SCANCODE_Z)
            c = static_cast<char>((k.mod & SDL_KMOD_SHIFT ? 'A' : 'a') + (k.scancode - SDL_SCANCODE_A));
        else if (k.scancode >= SDL_SCANCODE_1 && k.scancode <= SDL_SCANCODE_0)
            c = "1234567890"[k.scancode - SDL_SCANCODE_1];
        if (c && !std::strchr("wasdqeWASDQE", c))
            Runtime::instance().serialFeed(&c, 1);
    }

    bool handleEvent(const SDL_Event &e, float &lookX, float &lookY)
    {
        State &g = state();
        ImGui_ImplSDL3_ProcessEvent(&e);
        const ImGuiIO &io = ImGui::GetIO();
        switch (e.type)
        {
        case SDL_EVENT_QUIT:
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
            return false;
        case SDL_EVENT_GAMEPAD_ADDED:
            if (!g.pad)
                g.pad = SDL_OpenGamepad(e.gdevice.which);
            break;
        case SDL_EVENT_GAMEPAD_REMOVED:
            if (g.pad && SDL_GetGamepadID(g.pad) == e.gdevice.which)
            {
                SDL_CloseGamepad(g.pad);
                g.pad = nullptr;
            }
            break;
        case SDL_EVENT_KEY_DOWN:
            if (!e.key.repeat)
            {
                key(e.key);
                letter(e.key);
            }
            break;
        case SDL_EVENT_TEXT_INPUT:
            if (io.WantTextInput)
                break;
            if (!g.latched && !g.flying)
                Runtime::instance().serialFeed(e.text.text, std::strlen(e.text.text));
            break;
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            if (g.flying)
                setFlying(false);
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            if (io.WantCaptureMouse || !inScreen(e.button.x, e.button.y))
                break;
            if (e.button.button == SDL_BUTTON_RIGHT)
                setFlying(true);
            else if (e.button.button == SDL_BUTTON_LEFT && !g.flying)
            {
                setFlying(true);
                g.latched = true;
                notify("Mouse and keys go to the app, Esc releases them");
            }
            else if (e.button.button == SDL_BUTTON_LEFT && g.latched)
            {
                g.touching = true;
                touch(g.screen.x + g.screen.w * 0.5f, g.screen.y + g.screen.h * 0.5f, true);
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (e.button.button == SDL_BUTTON_RIGHT && g.flying && !g.latched)
                setFlying(false);
            else if (e.button.button == SDL_BUTTON_LEFT && g.touching)
            {
                g.touching = false;
                touch(g.screen.x + g.screen.w * 0.5f, g.screen.y + g.screen.h * 0.5f, false);
            }
            break;
        case SDL_EVENT_MOUSE_MOTION:
            if (g.flying && SDL_GetTicksNS() - g_grabbedAt > kGrabQuietNs)
                lookX += e.motion.xrel, lookY += e.motion.yrel;
            break;
        default:
            break;
        }
        return true;
    }

    void readControls(float dt, float lookX, float lookY)
    {
        State &g = state();
        const bool *keys = SDL_GetKeyboardState(nullptr);
        float fwd = 0, right = 0, up = 0, yaw = 0, pitch = 0;
        int flags = 0;
        if (g.flying)
        {
            fwd = static_cast<float>(keys[SDL_SCANCODE_W] - keys[SDL_SCANCODE_S]);
            right = static_cast<float>(keys[SDL_SCANCODE_D] - keys[SDL_SCANCODE_A]);
            up = static_cast<float>(keys[SDL_SCANCODE_E] + keys[SDL_SCANCODE_SPACE] - keys[SDL_SCANCODE_Q] - keys[SDL_SCANCODE_LSHIFT]);
            yaw = -lookX * kMouseLook;
            pitch = -lookY * kMouseLook;
            flags = (keys[SDL_SCANCODE_SPACE] ? 1 : 0) | (keys[SDL_SCANCODE_LSHIFT] ? 2 : 0) | (keys[SDL_SCANCODE_LCTRL] ? 4 : 0);
        }
        if (g.pad)
        {
            fwd -= stick(SDL_GAMEPAD_AXIS_LEFTY);
            right += stick(SDL_GAMEPAD_AXIS_LEFTX);
            up += stick(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) - stick(SDL_GAMEPAD_AXIS_LEFT_TRIGGER);
            yaw -= stick(SDL_GAMEPAD_AXIS_RIGHTX) * kStickLook * dt;
            pitch -= stick(SDL_GAMEPAD_AXIS_RIGHTY) * kStickLook * dt;
            flags |= (SDL_GetGamepadButton(g.pad, SDL_GAMEPAD_BUTTON_SOUTH) ? 1 : 0) |
                     (SDL_GetGamepadButton(g.pad, SDL_GAMEPAD_BUTTON_LEFT_STICK) ? 2 : 0) |
                     (SDL_GetGamepadButton(g.pad, SDL_GAMEPAD_BUTTON_EAST) ? 4 : 0);
        }
        std::lock_guard<std::mutex> hold(g.controls.lock);
        Controls &c = g.controls;
        c.forward = fwd, c.right = right, c.up = up;
        c.flags = flags;
        c.taps |= flags;
        constexpr uint32_t n = kLookSamples;
        const LookSample last = c.samples ? c.path[(c.samples - 1) % n] : LookSample{};
        const uint64_t sampleAt = SDL_GetTicksNS();
        c.path[c.samples++ % n] = {sampleAt, last.yaw + yaw, last.pitch + pitch};
        c.delay += (std::min(dt, 0.05f) * 1.2f - c.delay) * 0.1f;
        if (std::getenv("PIP3D_TRACE"))
            std::fprintf(stderr, "[win] t=%llu dt=%.4f lookX=%.1f yaw=%.4f delay=%.4f\n", static_cast<unsigned long long>(sampleAt), dt, lookX, yaw, c.delay);
    }

    void feedControls()
    {
        static uint64_t last = 0;
        static LookSample done;
        const uint64_t now = SDL_GetTicksNS();
        const float dt = last ? std::min(static_cast<float>(now - last) * 1e-9f, 0.1f) : 0.0f;
        last = now;
        Controls &c = state().controls;
        float fwd, right, up, yaw, pitch;
        int flags;
        {
            std::lock_guard<std::mutex> hold(c.lock);
            const float move = kFlySpeed * dt;
            fwd = c.forward * move, right = c.right * move, up = c.up * move;
            constexpr uint32_t n = kLookSamples;
            const uint64_t at = now - static_cast<uint64_t>(c.delay * 1e9f);
            LookSample to = done;
            for (uint32_t k = c.samples, left = std::min(c.samples, n); left > 0; --k, --left)
            {
                const LookSample &b = c.path[(k - 1) % n];
                if (b.at <= at || left == 1)
                {
                    to = b;
                    if (k < c.samples && b.at <= at)
                    {
                        const LookSample &e = c.path[k % n];
                        const double t = static_cast<double>(at - b.at) / static_cast<double>(std::max<uint64_t>(e.at - b.at, 1));
                        to.yaw += (e.yaw - b.yaw) * t;
                        to.pitch += (e.pitch - b.pitch) * t;
                    }
                    break;
                }
            }
            yaw = static_cast<float>(to.yaw - done.yaw), pitch = static_cast<float>(to.pitch - done.pitch);
            done = to;
            if (std::getenv("PIP3D_TRACE"))
                std::fprintf(stderr, "[feed] t=%llu delay=%.4f dy=%.4f dp=%.4f dt=%.4f samples=%u\n", static_cast<unsigned long long>(now), c.delay, yaw, pitch, dt, c.samples);
            flags = c.flags | c.taps;
            c.taps = 0;
        }
        if (std::fabs(fwd) + std::fabs(right) + std::fabs(up) + std::fabs(yaw) + std::fabs(pitch) < 1e-6f && !flags)
            return;
        char line[128];
        std::snprintf(line, sizeof(line), "M:%.4f,%.4f,%.4f,%.4f,%.4f,%d", fwd, right, up, yaw, pitch, flags);
        send(line, false);
    }
}
