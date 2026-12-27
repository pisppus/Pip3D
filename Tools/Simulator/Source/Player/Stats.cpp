#include "Player/Player.hpp"

#include <Pip3D.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>

namespace sim
{
    namespace
    {
        struct Snapshot
        {
            float fps = 0, ms = 0;
            unsigned tris = 0, objects = 0, culled = 0, core0 = 0, core1 = 0;
        };

        Snapshot g_snap;
        float g_graph[90] = {};
        int g_graphHead = 0;
        uint64_t g_snapAt = 0, g_graphAt = 0;

        void sample()
        {
            const pip3D::Renderer &r = pip3D::renderer();
            const uint64_t now = SDL_GetTicks();
            const float ms = static_cast<float>(r.getFrameTime()) / 1000.0f;
            if (now - g_graphAt >= 100)
            {
                g_graphAt = now;
                g_graph[g_graphHead] = ms;
                g_graphHead = (g_graphHead + 1) % static_cast<int>(std::size(g_graph));
            }
            if (g_snapAt && now - g_snapAt < 500)
                return;
            g_snapAt = now;
            const pip3D::FrameStats &s = r.stats();
            g_snap = {state().paused ? g_snap.fps : state().appFps, ms, s.triangles, s.instances, s.frustumCulled + s.occluded, r.getCoreLoad(0), r.getCoreLoad(1)};
        }

        struct Column
        {
            ImDrawList *dl;
            float x, w, y;

            void row(const char *name, const char *value, ImU32 ink = ui::kText)
            {
                ui::note(dl, name, x, y, ui::kDim, ui::px(ui::kSmall));
                ui::label(dl, value, x + w * 0.45f, y, ink, ui::px(ui::kSmall));
                y += ui::px(26);
            }
        };

        void graph(Column &c)
        {
            const float h = ui::px(56);
            const ImVec2 lo{c.x, c.y}, hi{c.x + c.w, c.y + h};
            c.dl->AddRectFilled(lo, hi, ui::kRaised, ui::px(ui::kRound));
            float peak = 1.0f;
            for (float v : g_graph)
                peak = std::max(peak, v);
            const int n = static_cast<int>(std::size(g_graph));
            const float inset = ui::px(10), step = (c.w - inset * 2) / static_cast<float>(n - 1);
            ImVec2 points[std::size(g_graph)];
            for (int i = 0; i < n; ++i)
            {
                const float v = g_graph[(g_graphHead + i) % n] / (peak * 1.2f);
                points[i] = {lo.x + inset + step * static_cast<float>(i), hi.y - inset - v * (h - inset * 2)};
            }
            c.dl->AddPolyline(points, n, ui::kAccent, ImDrawFlags_None, ui::px(1.2f));
            c.y += h;
        }

        float badgeWidth(const char *text)
        {
            return ui::boldWidth(text) + ui::px(24);
        }

        void badge(ImDrawList *dl, ImVec2 centre, const char *text, ImU32 fill, ImU32 ink, float alpha)
        {
            const float w = badgeWidth(text), h = ui::px(32);
            const ImVec2 lo{std::floor(centre.x - w * 0.5f), std::floor(centre.y - h * 0.5f)};
            const auto faded = [alpha](ImU32 c) {
                const auto a = static_cast<ImU32>(static_cast<float>(c >> 24) * alpha);
                return (c & 0x00FFFFFF) | (a << 24);
            };
            dl->AddRectFilled(lo, {lo.x + w, lo.y + h}, faded(fill), ui::px(ui::kRound));
            ui::bold(dl, text, lo.x + ui::px(12), lo.y + h * 0.5f, faded(ink));
        }
    }

    float sideWidth()
    {
        return ui::px(248);
    }

    void drawStats(float width, float height)
    {
        State &g = state();
        if (!g.texture)
            return;
        sample();
        const float bottom = std::floor(height * g.set.consoleShare * g.consoleT);
        ImGui::SetNextWindowPos({width - std::floor(sideWidth() * g.statsT), barHeight()});
        ImGui::SetNextWindowSize({sideWidth(), height - barHeight() - bottom});
        ImGui::Begin("##stats", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                         ImGuiWindowFlags_NoBringToFrontOnFocus);
        const ImVec2 origin = ImGui::GetWindowPos();
        Column c{ImGui::GetWindowDrawList(), origin.x + ui::px(14), sideWidth() - ui::px(28), origin.y + ui::px(10) - ImGui::GetScrollY()};
        const float start = c.y;
        char text[64];

        std::snprintf(text, sizeof(text), "%.0f", g_snap.fps);
        const float big = ui::px(ui::kHuge);
        c.y += ui::px(12);
        ui::bold(c.dl, text, c.x, c.y, ui::kText, big);
        ui::note(c.dl, "fps", c.x + ui::boldWidth(text, big) + ui::px(9), c.y + ui::px(6), ui::kDim);
        c.y += ui::px(28);
        graph(c);
        c.y += ui::px(22);

        std::snprintf(text, sizeof(text), "%.2f ms", g_snap.ms);
        c.row("frame", text);
        std::snprintf(text, sizeof(text), "%u", g_snap.tris);
        c.row("triangles", text);
        std::snprintf(text, sizeof(text), "%u", g_snap.objects);
        c.row("objects", text);
        std::snprintf(text, sizeof(text), "%u", g_snap.culled);
        c.row("culled", text);
        std::snprintf(text, sizeof(text), "%u%%  %u%%", g_snap.core0, g_snap.core1);
        c.row("cores", text);
        std::snprintf(text, sizeof(text), "%dx%d", g.shownW, g.shownH);
        c.row("screen", text);
        if (g.set.speed != kNormalSpeed)
            c.row("speed", kSpeedNames[g.set.speed]);

        ImGui::Dummy({1, c.y - start});
        ImGui::End();
    }

    void drawOverlays(float width)
    {
        State &g = state();
        ImDrawList *dl = ImGui::GetBackgroundDrawList();
        const float centre = g.texture ? g.screen.x + g.screen.w * 0.5f : width * 0.5f;
        const float paused = ui::animate(1004, g.paused && g.texture ? 1.0f : 0.0f, 16.0f, 0.0f);
        if (paused > 0.01f)
        {
            char text[48];
            if (g.view > 0)
                std::snprintf(text, sizeof(text), "PAUSED   -%d", g.view);
            else
                std::snprintf(text, sizeof(text), "PAUSED");
            badge(dl, {centre, g.screen.y + ui::px(18) + ui::px(8) * paused}, text, ui::kAccent, ui::kInk, paused);
        }
        if (recording() && g.texture)
        {
            const int seconds = static_cast<int>(recordSeconds());
            char text[32];
            std::snprintf(text, sizeof(text), "    REC  %02d:%02d", seconds / 60, seconds % 60);
            const float w = badgeWidth(text);
            const ImVec2 at{g.screen.x + g.screen.w - ui::px(10) - w * 0.5f, g.screen.y + ui::px(26)};
            badge(dl, at, text, ui::kRaised, ui::kText, 1.0f);
            const float blink = (seconds % 2) ? 0.45f : 1.0f;
            dl->AddCircleFilled({at.x - w * 0.5f + ui::px(16), at.y}, ui::px(5), ui::fade(ui::kAccent, blink));
        }
        const uint64_t now = SDL_GetTicks();
        if (g.notice.empty() || now >= g.noticeUntil)
            return;
        const float in = std::min(1.0f, static_cast<float>(now - g.noticeAt) / 160.0f);
        const float alpha = std::min(in, static_cast<float>(g.noticeUntil - now) / 300.0f);
        const float bottom = g.texture ? g.screen.y + g.screen.h - ui::px(27) : ImGui::GetIO().DisplaySize.y - ui::px(30);
        badge(dl, {centre, bottom + ui::px(8) * (1.0f - in)}, g.notice.c_str(), ui::kRaised, ui::kText, alpha);
    }
}
