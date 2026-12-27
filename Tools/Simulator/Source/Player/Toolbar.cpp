#include "Player/Player.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>

namespace sim
{
    namespace
    {
        namespace icon = ui::icon;
        constexpr const char *kScreens[] = {
            "128x128",
            "160x128",
            "240x135",
            "240x240",
            "320x240",
            "320x320",
            "320x480",
            "360x640",
            "400x240",
            "480x320",
            "480x480",
            "640x360",
            "640x480",
            "640x400",
            "800x480",
            "800x600",
            "854x480",
            "1024x600",
            "1024x768",
            "1280x720",
            "1280x800",
            "1920x1080"};
        ;
        std::vector<std::string> g_screenNames;
        std::vector<const char *> g_screenItems;

        void screens()
        {
            if (!g_screenNames.empty())
                return;
            const char *board = SDL_getenv("PIP3D_SIM_BOARD");
            g_screenNames.push_back(std::string("Board ") + (board && *board ? board : "?"));
            for (const char *s : kScreens)
                g_screenNames.emplace_back(s);
            for (const std::string &n : g_screenNames)
                g_screenItems.push_back(n.c_str());
        }

        int screenIndex()
        {
            const char *s = state().set.screen;
            for (size_t i = 0; i < std::size(kScreens); ++i)
                if (std::strcmp(s, kScreens[i]) == 0)
                    return static_cast<int>(i) + 1;
            return 0;
        }

        void setScreen(int index)
        {
            State &g = state();
            if (!reloadEnabled())
            {
                notify("Start the app through Sim.py to change the resolution");
                return;
            }
            SDL_strlcpy(g.set.screen, index > 0 ? kScreens[index - 1] : "", sizeof(g.set.screen));
            settingsSave();
            notify(std::string("Building for ") + g_screenNames[index]);
            rebuild();
        }

        void toggleSmooth()
        {
            state().set.smooth = !state().set.smooth;
            state().textureDirty = true;
        }

        ui::Kind toggle(bool on)
        {
            return on ? ui::Kind::On : ui::Kind::Off;
        }

        float gap()
        {
            return ui::px(7);
        }

        float groupGap()
        {
            return ui::px(17);
        }

        void next()
        {
            ImGui::SameLine(0, gap());
        }

        void group()
        {
            ImGui::SameLine(0, ui::px(8));
            const ImVec2 at = ImGui::GetCursorScreenPos();
            const float h = ui::buttonHeight();
            ImGui::GetWindowDrawList()->AddLine({at.x, at.y + ui::px(8)}, {at.x, at.y + h - ui::px(8)}, ui::kLine, 1.0f);
            ImGui::Dummy({1, h});
            ImGui::SameLine(0, ui::px(8));
        }

        void buildButton()
        {
            if (!rebuilding())
            {
                if (ui::iconButton(icon::Build, "Build", "Build the changed sources and restart (F9)"))
                    rebuild();
                return;
            }
            char text[16];
            std::snprintf(text, sizeof(text), "%d%%", static_cast<int>(rebuildProgress() * 100.0f));
            ui::progress(rebuildProgress(), {ui::px(72), ui::buttonHeight()}, text);
            ui::tooltip("Building");
        }

        void overflow(float below)
        {
            State &g = state();
            if (ui::iconButton(icon::More, "More", "More"))
                ImGui::OpenPopup("##more");
            const ImVec2 lo = ImGui::GetItemRectMin();
            if (!ui::beginMenu("##more", {lo.x - ui::px(190), below}, ui::px(220)))
                return;
            if (ui::menuItem("Screenshot", false, "F12"))
                screenshot();
            if (ui::menuItem("Record video", recording(), "F10"))
                recordToggle();
            if (ui::menuItem("Smooth edges", g.set.smooth))
                toggleSmooth();
            ui::menuSeparator();
            if (ui::menuItem("Statistics", g.set.stats, "F1"))
                toggleStats();
            if (ui::menuItem("Console", g.set.console, "F2"))
                toggleConsole();
            if (ui::menuItem("Full screen", false, "F11"))
                setFullscreen(true);
            ui::menuSeparator();
            ui::menuLabel("SCALE");
            for (int i = 0; i < static_cast<int>(std::size(kScaleNames)); ++i)
                if (ui::menuItem(kScaleNames[i], i == g.set.scale))
                    setScale(i);
            ui::menuSeparator();
            ui::menuLabel("RESOLUTION");
            const int screen = screenIndex();
            for (int i = 0; i < static_cast<int>(g_screenItems.size()); ++i)
                if (ui::menuItem(g_screenItems[i], i == screen) && i != screen)
                    setScreen(i);
            ui::endMenu();
        }

        void views(bool compact, float below)
        {
            State &g = state();
            if (ui::iconButton(icon::Camera, "Shot", "Screenshot of the frame on screen (F12)"))
                screenshot();
            next();
            if (ui::iconButton(recording() ? icon::Stop : icon::Video, "Rec",
                               recording() ? "Stop recording (F10)" : "Record a video of the frame (F10)", toggle(recording())))
                recordToggle();
            next();
            int screen = screenIndex();
            if (ui::dropdown("##screen", icon::Monitor, screen, g_screenItems.data(), static_cast<int>(g_screenItems.size()),
                             "Resolution of the render (rebuilds the app)", compact, below))
                setScreen(screen);
            next();
            int scale = g.set.scale;
            if (ui::dropdown("##scale", icon::Scale, scale, kScaleNames, static_cast<int>(std::size(kScaleNames)),
                             "Size on screen. Fit: as large as the window; 1x to 4x: exactly that", compact, below))
                setScale(scale);
            next();
            if (ui::iconButton(g.set.smooth ? icon::Smooth : icon::Pixels, "Smooth",
                               g.set.smooth ? "Smooth edges are on" : "Sharp pixels", toggle(g.set.smooth)))
                toggleSmooth();
            group();
            if (ui::iconButton(icon::Stats, "Stats", "Statistics (F1)", toggle(g.set.stats)))
                toggleStats();
            next();
            if (ui::iconButton(icon::Console, "Console", "Console (F2)", toggle(g.set.console)))
                toggleConsole();
            next();
            if (ui::iconButton(icon::Full, "Full", "Full screen (F11, Esc to leave)"))
                setFullscreen(true);
        }
    }

    float barHeight()
    {
        return ui::px(52);
    }

    void drawToolbar(float width)
    {
        State &g = state();
        screens();
        ImGui::SetNextWindowPos({0, -std::floor((1.0f - g.barT) * barHeight())});
        ImGui::SetNextWindowSize({width, barHeight()});
        const float h = ui::buttonHeight(), pad = ui::px(10);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(pad, (barHeight() - h) * 0.5f));
        ImGui::Begin("##bar", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                         ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse);
        g.barHover = ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByPopup);
        const float below = barHeight() + ui::px(6);

        char fps[32] = "";
        if (!g.set.stats)
        {
            if (g.paused)
                std::snprintf(fps, sizeof(fps), "paused");
            else
                std::snprintf(fps, sizeof(fps), "%.0f fps", g.appFps);
        }
        const float fpsW = fps[0] ? ui::textWidth(fps) + pad : 0.0f;
        const int screen = screenIndex();
        auto need = [&](bool compact, bool more) {
            float w = pad * 2 + fpsW + h * 3 + gap() * 2 + groupGap() + ui::dropdownWidth(icon::Speed, kSpeedNames[g.set.speed], compact);
            w += groupGap() + h * (reloadEnabled() ? 3 : 1) + gap() * 2 + groupGap();
            if (more)
                return w + h;
            return w + h * 2 + gap() * 2 + ui::dropdownWidth(icon::Monitor, g_screenItems[screen], compact) + gap() +
                   ui::dropdownWidth(icon::Scale, kScaleNames[g.set.scale], compact) + gap() + h + groupGap() + h * 3 + gap() * 2;
        };
        const bool compact = ui::icons() && need(false, false) > width;
        const bool more = ui::icons() && need(true, false) > width;

        if (ui::transportButton(g.paused ? ui::Transport::Play : ui::Transport::Pause, g.paused ? "Resume (F6)" : "Pause (F6)",
                                g.paused ? ui::Kind::On : ui::Kind::Action))
            setPaused(!g.paused);
        next();
        if (ui::transportButton(ui::Transport::Back, "Frame back (F7)", ui::Kind::Action, g.histCount > 1))
            stepBack();
        next();
        if (ui::transportButton(ui::Transport::Forward, "Frame forward (F8)"))
            step();
        group();
        int speed = g.set.speed;
        if (ui::dropdown("##speed", icon::Speed, speed, kSpeedNames, static_cast<int>(std::size(kSpeedNames)), "Speed of the app's clock",
                         compact, below))
            setSpeed(speed);
        group();
        if (ui::iconButton(icon::Restart, "Restart", "Start the app again (F5)"))
            restart();
        if (reloadEnabled())
        {
            next();
            buildButton();
            next();
            if (ui::iconButton(icon::Auto, "Auto", g.set.autoBuild ? "Rebuild on save is on" : "Rebuild on save is off",
                               toggle(g.set.autoBuild)))
            {
                g.set.autoBuild = !g.set.autoBuild;
                notify(g.set.autoBuild ? "Rebuild on save: on" : "Rebuild on save: off");
            }
        }
        group();
        if (more)
            overflow(below);
        else
            views(compact, below);

        ImGui::SameLine();
        const float at = width - ui::textWidth(fps) - pad - ui::px(4);
        if (fps[0] && at > ImGui::GetCursorScreenPos().x)
            ui::label(ImGui::GetWindowDrawList(), fps, at, barHeight() * 0.5f, ui::kDim);
        ImGui::NewLine();
        ImGui::End();
        ImGui::PopStyleVar();
    }

    void drawUi()
    {
        State &g = state();
        ui::beginFrame();
        const ImVec2 size = ImGui::GetIO().DisplaySize;
        float mx, my;
        SDL_GetMouseState(&mx, &my);
        const bool popup = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId);
        const bool bar = !g.fullscreen || ((my < barHeight() || g.barHover || popup) && !g.flying);
        g.barT = ui::animate(1003, bar ? 1.0f : 0.0f, 16.0f);
        if (g.barT > 0.01f)
            drawToolbar(size.x);
        else
            g.barHover = false;
        if (g.statsT > 0.01f)
            drawStats(size.x, size.y);
        if (g.consoleT > 0.01f)
            drawConsole(size.x, size.y);
        drawOverlays(size.x);
        ui::endFrame(g.renderer);
    }
}
