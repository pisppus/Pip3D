#include "Player/Player.hpp"

#include <imgui_internal.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>

namespace sim
{
    namespace
    {
        std::string g_path;
        Settings g_saved;
        uint64_t g_savedAt = 0;

        bool same(const Settings &a, const Settings &b)
        {
            return a.scale == b.scale && a.smooth == b.smooth && a.stats == b.stats && a.console == b.console &&
                   a.consoleShare == b.consoleShare && a.speed == b.speed && a.autoBuild == b.autoBuild &&
                   std::strncmp(a.screen, b.screen, sizeof(a.screen)) == 0;
        }

        void *open(ImGuiContext *, ImGuiSettingsHandler *, const char *)
        {
            return &state().set;
        }

        void read(ImGuiContext *, ImGuiSettingsHandler *, void *, const char *line)
        {
            Settings &s = state().set;
            int i;
            float f;
            if (std::sscanf(line, "Scale=%d", &i) == 1)
                s.scale = std::clamp(i, 0, static_cast<int>(std::size(kScales)) - 1);
            else if (std::sscanf(line, "Smooth=%d", &i) == 1)
                s.smooth = i != 0;
            else if (std::sscanf(line, "Stats=%d", &i) == 1)
                s.stats = i != 0;
            else if (std::sscanf(line, "Console=%d", &i) == 1)
                s.console = i != 0;
            else if (std::sscanf(line, "ConsoleShare=%f", &f) == 1)
                s.consoleShare = std::clamp(f, 0.15f, 0.7f);
            else if (std::sscanf(line, "AutoBuild=%d", &i) == 1)
                s.autoBuild = i != 0;
            else if (std::strncmp(line, "Screen=", 7) == 0)
                SDL_strlcpy(s.screen, line + 7, sizeof(s.screen));
            else if (std::sscanf(line, "Speed=%d", &i) == 1)
                s.speed = std::clamp(i, 0, static_cast<int>(std::size(kSpeeds)) - 1);
        }

        void write(ImGuiContext *, ImGuiSettingsHandler *handler, ImGuiTextBuffer *out)
        {
            const Settings &s = state().set;
            out->appendf("[%s][Main]\nScale=%d\nSmooth=%d\nStats=%d\nConsole=%d\nConsoleShare=%.3f\nSpeed=%d\nAutoBuild=%d\nScreen=%s\n\n",
                         handler->TypeName, s.scale, s.smooth ? 1 : 0, s.stats ? 1 : 0, s.console ? 1 : 0, s.consoleShare, s.speed,
                         s.autoBuild ? 1 : 0, s.screen);
        }
    }

    void settingsLoad(const std::string &path)
    {
        g_path = path;
        ImGuiIO &io = ImGui::GetIO();
        io.IniFilename = nullptr;
        ImGuiSettingsHandler handler;
        handler.TypeName = "Pip3DSim";
        handler.TypeHash = ImHashStr("Pip3DSim");
        handler.ReadOpenFn = open;
        handler.ReadLineFn = read;
        handler.WriteAllFn = write;
        ImGui::AddSettingsHandler(&handler);
        if (!g_path.empty())
            ImGui::LoadIniSettingsFromDisk(g_path.c_str());
        g_saved = state().set;
    }

    void settingsSave()
    {
        if (!g_path.empty() && ImGui::GetCurrentContext())
            ImGui::SaveIniSettingsToDisk(g_path.c_str());
        g_saved = state().set;
        g_savedAt = SDL_GetTicks();
    }

    void settingsFlush()
    {
        if (same(g_saved, state().set) || SDL_GetTicks() - g_savedAt < 300)
            return;
        settingsSave();
    }
}
