#include "Player/Player.hpp"

#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace sim
{
    namespace
    {
        namespace icon = ui::icon;
        constexpr size_t kKeep = 4000;
        constexpr size_t kHistoryMax = 64;

        enum Filter
        {
            All,
            Warnings,
            Errors
        };

        std::vector<Line> g_lines;
        size_t g_seen = 0;
        std::vector<size_t> g_view;
        Filter g_filter = All;
        char g_search[64] = {};
        char g_input[256] = {};
        std::vector<std::string> g_history;
        int g_recall = -1;
        bool g_stick = true;
        bool g_jump = false;
        bool g_refocus = false;

        bool visible(const Line &l)
        {
            if (g_filter == Warnings && l.kind != LineKind::Warning)
                return false;
            if (g_filter == Errors && l.kind != LineKind::Error)
                return false;
            return !g_search[0] || SDL_strcasestr(l.text.c_str(), g_search) != nullptr;
        }

        void stamp(char (&out)[16], uint64_t ms)
        {
            std::snprintf(out, sizeof(out), "%02u:%02u.%u", static_cast<unsigned>(ms / 60000 % 100),
                          static_cast<unsigned>(ms / 1000 % 60), static_cast<unsigned>(ms / 100 % 10));
        }

        ImU32 inkOf(LineKind kind)
        {
            switch (kind)
            {
            case LineKind::Warning:
                return ui::kWarn;
            case LineKind::Error:
                return ui::kError;
            case LineKind::Command:
                return ui::kAccent;
            case LineKind::System:
                return ui::kDim;
            default:
                return ui::kSoft;
            }
        }

        void copyVisible()
        {
            std::string all;
            for (size_t i : g_view)
            {
                all += g_lines[i].text;
                all += '\n';
            }
            SDL_SetClipboardText(all.c_str());
            notify("Copied " + std::to_string(g_view.size()) + " lines");
        }

        bool chip(const char *name, size_t count, Filter value, ImU32 dot)
        {
            char number[16];
            std::snprintf(number, sizeof(number), "%zu", count);
            const bool on = g_filter == value;
            const float small = ui::px(ui::kTiny);
            const float dotW = dot ? ui::px(14) : 0.0f;
            const float w = ui::px(20) + dotW + ui::boldWidth(name) + ui::px(8) + ui::textWidth(number, small);
            const ImVec2 lo = ImGui::GetCursorScreenPos();
            const bool hit = ImGui::InvisibleButton(name, {w, ui::px(32)});
            const bool over = ImGui::IsItemHovered();
            const ImVec2 hi{lo.x + w, lo.y + ui::px(32)};
            ImDrawList *dl = ImGui::GetWindowDrawList();
            const ImGuiID id = ImGui::GetItemID();
            const float hover = ui::animate(id ^ 0x5A000001u, over ? 1.0f : 0.0f);
            const float chosen = ui::animate(id ^ 0x5A000003u, on ? 1.0f : 0.0f, 16.0f);
            dl->AddRectFilled(lo, hi, ui::mix(ui::mix(ui::kRaised, ui::kHover, hover), ui::kAccent, chosen), ui::px(ui::kRound));
            float x = lo.x + ui::px(10);
            const float cy = (lo.y + hi.y) * 0.5f;
            if (dot)
            {
                dl->AddCircleFilled({x + ui::px(3), cy}, ui::px(3), count ? dot : ui::kFaint);
                x += dotW;
            }
            if (on)
                ui::bold(dl, name, x, cy, ui::kInk);
            else
                ui::label(dl, name, x, cy, ui::kText);
            ui::label(dl, number, x + ui::boldWidth(name) + ui::px(8), cy, ui::kDim, small);
            return hit;
        }

        void header(float width)
        {
            size_t warnings = 0, errors = 0;
            for (const Line &l : g_lines)
            {
                warnings += l.kind == LineKind::Warning;
                errors += l.kind == LineKind::Error;
            }
            const float row = ui::px(46), top = ImGui::GetCursorScreenPos().y, left = ImGui::GetWindowPos().x;
            ImDrawList *dl = ImGui::GetWindowDrawList();
            ui::bold(dl, "Console", left + ui::px(16), top + row * 0.5f, ui::kText);
            ImGui::SetCursorScreenPos({left + ui::px(16) + ui::boldWidth("Console") + ui::px(14), top + (row - ui::px(32)) * 0.5f});
            if (chip("All", g_lines.size(), All, 0))
                g_filter = All;
            ImGui::SameLine(0, ui::px(8));
            if (chip("Warnings", warnings, Warnings, ui::kWarn))
                g_filter = Warnings;
            ImGui::SameLine(0, ui::px(8));
            if (chip("Errors", errors, Errors, ui::kError))
                g_filter = Errors;
            const float chipsEnd = ImGui::GetItemRectMax().x - left;

            const float h = ui::buttonHeight(), buttons = h * 3 + ui::px(6) * 2 + ui::px(10);
            const float searchW = std::min(ui::px(220), width - chipsEnd - buttons - ui::px(30));
            const float y = top + (row - h) * 0.5f;
            if (searchW >= ui::px(110))
            {
                ImGui::SetCursorScreenPos({left + width - buttons - searchW - ui::px(10), y});
                ui::search("##find", g_search, sizeof(g_search), searchW, "Find");
            }
            ImGui::SetCursorScreenPos({left + width - h * 3 - ui::px(6) * 2 - ui::px(10), y});
            if (ui::iconButton(icon::Copy, "Copy", "Copy the shown lines"))
                copyVisible();
            ImGui::SameLine(0, ui::px(6));
            if (ui::iconButton(icon::Trash, "Clear", "Clear the console"))
            {
                logClear();
                g_lines.clear();
                g_view.clear();
            }
            ImGui::SameLine(0, ui::px(6));
            if (ui::iconButton(icon::Close, "Close", "Close (F2)"))
                toggleConsole();
            ImGui::SetCursorScreenPos({left, top + row});
        }

        void line(const Line &l, float rowH, float timeW, float font)
        {
            ImDrawList *dl = ImGui::GetWindowDrawList();
            const ImVec2 lo = ImGui::GetCursorScreenPos();
            ImFont *face = ui::regularFont();
            const float textW = face->CalcTextSizeA(font, 1e9f, 0.0f, l.text.c_str()).x;
            const float avail = ImGui::GetContentRegionAvail().x;
            const float w = std::max(avail, timeW + textW + ui::px(40));
            const bool hit = ImGui::InvisibleButton("##line", {w, rowH});
            const ImVec2 hi{lo.x + w, lo.y + rowH};
            if (l.kind == LineKind::Error)
                dl->AddRectFilled(lo, hi, IM_COL32(255, 255, 255, 20));
            else if (l.kind == LineKind::Warning)
                dl->AddRectFilled(lo, hi, IM_COL32(255, 255, 255, 9));
            if (ImGui::IsItemHovered())
                dl->AddRectFilled(lo, hi, IM_COL32(255, 255, 255, 10));
            if (l.kind == LineKind::Error || l.kind == LineKind::Warning)
                dl->AddRectFilled(lo, {lo.x + ui::px(2), hi.y}, inkOf(l.kind));
            const float ty = lo.y + std::floor((rowH - font) * 0.5f);
            char time[16];
            stamp(time, l.ms);
            dl->AddText(face, font, {lo.x + ui::px(16), ty}, ui::kFaint, time);
            float x = lo.x + ui::px(16) + timeW;
            const char *s = l.text.c_str();
            if (l.kind == LineKind::Command)
            {
                dl->AddText(face, font, {x, ty}, ui::kDim, "\xE2\x80\xBA ");
                x += face->CalcTextSizeA(font, 1e9f, 0.0f, "\xE2\x80\xBA ").x;
            }
            else if (s[0] == '[')
            {
                const char *end = std::strchr(s, ']');
                if (end && end - s < 28)
                {
                    dl->AddText(face, font, {x, ty}, l.kind == LineKind::Info || l.kind == LineKind::System ? ui::kDim : inkOf(l.kind), s,
                                end + 1);
                    x += face->CalcTextSizeA(font, 1e9f, 0.0f, s, end + 1).x;
                    s = end + 1;
                }
            }
            dl->AddText(face, font, {x, ty}, inkOf(l.kind), s);
            if (hit)
            {
                SDL_SetClipboardText(l.text.c_str());
                notify("Line copied");
            }
        }

        void lines(float height)
        {
            const float font = ui::px(ui::kSmall), rowH = std::floor(font + ui::px(9));
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::ColorConvertU32ToFloat4(ui::kSurface));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, ui::px(6)));
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
            ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, ui::px(12));
            ImGui::SetCursorPosX(ui::px(10));
            if (g_stick || g_jump)
            {
                ImGui::SetNextWindowContentSize({0.0f, rowH * static_cast<float>(g_view.size())});
                ImGui::SetNextWindowScroll({-1.0f, 1.0e7f});
            }
            ImGui::BeginChild("##lines", {ImGui::GetWindowWidth() - ui::px(20), height}, ImGuiChildFlags_AlwaysUseWindowPadding,
                              ImGuiWindowFlags_HorizontalScrollbar);
            const float timeW = ui::regularFont()->CalcTextSizeA(font, 1e9f, 0.0f, "00:00.0").x + ui::px(18);
            if (g_view.empty())
            {
                const char *text = g_lines.empty() ? "The app's printf output appears here" : "Nothing matches";
                const ImVec2 at = ImGui::GetWindowPos(), size = ImGui::GetWindowSize();
                ui::note(ImGui::GetWindowDrawList(), text, at.x + (size.x - ui::noteWidth(text)) * 0.5f, at.y + size.y * 0.5f, ui::kFaint);
            }
            ImGuiListClipper clip;
            clip.Begin(static_cast<int>(g_view.size()), rowH);
            while (clip.Step())
                for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i)
                {
                    ImGui::PushID(i);
                    line(g_lines[g_view[i]], rowH, timeW, font);
                    ImGui::PopID();
                }
            const bool atBottom = ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - ui::px(2);
            if (ImGui::GetIO().MouseWheel != 0.0f && ImGui::IsWindowHovered())
                g_stick = atBottom && ImGui::GetIO().MouseWheel < 0.0f;
            else if (atBottom)
                g_stick = true;
            if (ImGui::IsMouseDragging(ImGuiMouseButton_Left) && !atBottom && ImGui::IsWindowFocused())
                g_stick = false;
            if (g_jump)
                g_stick = true;
            g_jump = false;
            const ImVec2 at = ImGui::GetWindowPos(), size = ImGui::GetWindowSize();
            ImGui::EndChild();
            ImGui::PopStyleVar(3);
            ImGui::PopStyleColor();
            if (!g_stick)
            {
                const ImVec2 keep = ImGui::GetCursorScreenPos();
                ImGui::SetCursorScreenPos({at.x + size.x - ui::px(52), at.y + size.y - ui::px(42)});
                if (ui::iconButton(icon::Follow, "Latest", "Jump to the newest line", ui::Kind::On))
                    g_jump = true;
                ImGui::SetCursorScreenPos(keep);
            }
        }

        int recall(ImGuiInputTextCallbackData *data)
        {
            if (data->EventFlag != ImGuiInputTextFlags_CallbackHistory || g_history.empty())
                return 0;
            const int last = static_cast<int>(g_history.size()) - 1;
            if (data->EventKey == ImGuiKey_UpArrow)
                g_recall = g_recall < 0 ? last : std::max(0, g_recall - 1);
            else if (g_recall >= 0)
                g_recall = g_recall < last ? g_recall + 1 : -1;
            data->DeleteChars(0, data->BufTextLen);
            if (g_recall >= 0)
                data->InsertChars(0, g_history[g_recall].c_str());
            return 0;
        }

        void submit()
        {
            if (!g_input[0])
                return;
            send(g_input);
            if (g_history.empty() || g_history.back() != g_input)
                g_history.emplace_back(g_input);
            if (g_history.size() > kHistoryMax)
                g_history.erase(g_history.begin());
            g_recall = -1;
            g_input[0] = 0;
            g_jump = true;
        }

        void command(float width)
        {
            const ImVec2 origin = ImGui::GetCursorScreenPos();
            const float h = ui::px(38);
            const ImVec2 lo{origin.x + ui::px(10), origin.y + ui::px(8)}, hi{origin.x + width - ui::px(10), lo.y + h};
            ImDrawList *dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled(lo, hi, ui::kRaised, ui::px(ui::kRound));
            const float cy = (lo.y + hi.y) * 0.5f;
            if (ui::icons())
                ui::glyph(dl, icon::Prompt, {lo.x + ui::px(18), cy}, ui::kDim, ui::px(16));
            const float left = ui::px(34), right = ui::px(38), font = ui::px(ui::kSmall);
            ImGui::PushFont(ui::regularFont(), ui::kSmall);
            ImGui::SetCursorScreenPos({lo.x + left, std::floor(cy - font * 0.55f)});
            ImGui::SetNextItemWidth(hi.x - lo.x - left - right);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0, 0));
            if (g_refocus)
                ImGui::SetKeyboardFocusHere();
            g_refocus = false;
            const bool entered = ImGui::InputText("##command", g_input, sizeof(g_input),
                                                  ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackHistory, recall);
            ImGui::PopStyleVar();
            ImGui::PopFont();
            if (!g_input[0])
                ui::note(dl, "Send a line to the app: Enter to send, Up for earlier ones", lo.x + left, cy, ui::kFaint, ui::px(ui::kSmall));
            ImGui::SetCursorScreenPos({hi.x - ui::buttonHeight() - ui::px(1), lo.y + ui::px(1)});
            const bool clicked = ui::iconButton(icon::Send, "Send", "Send", ui::Kind::Action, g_input[0] != 0);
            if (entered || clicked)
            {
                submit();
                g_refocus = entered;
            }
        }
    }

    void drawConsole(float width, float height)
    {
        State &g = state();
        logLines(g_lines, g_seen);
        if (g_lines.size() > kKeep)
            g_lines.erase(g_lines.begin(), g_lines.end() - static_cast<std::ptrdiff_t>(kKeep));
        g_view.clear();
        for (size_t i = 0; i < g_lines.size(); ++i)
            if (visible(g_lines[i]))
                g_view.push_back(i);

        const float h = std::floor(height * g.set.consoleShare);
        ImGui::SetNextWindowPos({0, height - std::floor(h * g.consoleT)});
        ImGui::SetNextWindowSize({width, h});
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImGui::ColorConvertU32ToFloat4(ui::kBg));
        ImGui::Begin("##console", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                         ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse);
        const ImVec2 top = ImGui::GetWindowPos();
        ImGui::InvisibleButton("##grip", {width, ui::px(5)});
        const bool grab = ImGui::IsItemHovered() || ImGui::IsItemActive();
        if (grab)
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
        if (ImGui::IsItemActive())
            g.set.consoleShare = std::clamp(g.set.consoleShare - ImGui::GetIO().MouseDelta.y / height, 0.15f, 0.7f);
        ImGui::GetWindowDrawList()->AddLine(top, {top.x + width, top.y}, grab ? ui::kDim : ui::kLine, grab ? ui::px(2) : 1.0f);

        header(width);
        const float inputH = ui::px(54);
        const float room = h - ui::px(5) - ui::px(46) - inputH, pad = ui::px(6) * 2.0f;
        const float rowH = std::floor(ui::px(ui::kSmall) + ui::px(9));
        const float area = std::max(rowH + pad, std::floor((room - pad) / rowH) * rowH + pad);
        lines(area);
        ImGui::SetCursorPosY(h - inputH - ui::px(8));
        command(width);
        ImGui::Dummy({1, ui::px(8)});
        ImGui::End();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(2);
    }
}
