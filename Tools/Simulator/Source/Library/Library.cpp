#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include "Library/Library.hpp"

#include <imgui_impl_sdl3.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace sim::library
{
    namespace
    {
        namespace fs = std::filesystem;
        namespace icon = ui::icon;

        constexpr float kCardWidth = 200.0f;
        constexpr int kMaxColumns = 4;

        constexpr ImGuiID kScreenFade = 2000, kGridFade = 2001, kScrolling = 2002, kBuildProgress = 2003;

        Model g_model;

        struct View
        {
            int folder = -1;
            int selected = -1;
            int columns = 1;
            char search[64] = {};
            bool focusSearch = true;
            bool scrollToSelected = false;
            bool scrolling = false;
            float scrollTarget = 0.0f;
            std::string shown;
        } g_view;

        std::string env(const char *name)
        {
            const char *v = SDL_getenv(name);
            return v ? v : "";
        }

        std::string lower(std::string s)
        {
            for (char &c : s)
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return s;
        }

        std::vector<int> filtered()
        {
            const std::string q = lower(g_view.search);
            std::vector<int> out;
            for (int i = 0; i < static_cast<int>(g_model.apps.size()); ++i)
            {
                const App &a = g_model.apps[i];
                if (g_view.folder >= 0 && a.folder != g_view.folder)
                    continue;
                if (!q.empty() && lower(a.name).find(q) == std::string::npos && lower(a.desc).find(q) == std::string::npos)
                    continue;
                out.push_back(i);
            }
            return out;
        }

        void openFolder(const fs::path &dir)
        {
            std::string url = dir.generic_string();
            url.insert(0, url.empty() || url.front() != '/' ? "file:///" : "file://");
            SDL_OpenURL(url.c_str());
        }

        float header(float width)
        {
            const float gap = ui::px(8), pad = ui::px(28), searchW = ui::px(260), h = ui::buttonHeight();
            const float top = ui::px(20);

            ImGui::SetCursorPos({width - pad - searchW, top});
            if (ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_F))
                g_view.focusSearch = true;
            if (g_view.focusSearch)
                ImGui::SetKeyboardFocusHere();
            g_view.focusSearch = false;
            if (ui::search("##search", g_view.search, sizeof(g_view.search), searchW, "Search"))
                g_view.selected = -1;

            ImGui::SetCursorPos({pad, top});
            ImGui::BeginChild("##chips", {std::max(ui::px(40), width - pad * 2 - searchW - ui::px(16)), h}, ImGuiChildFlags_None,
                              ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_HorizontalScrollbar);
            if (ui::button(nullptr, "All", nullptr, g_view.folder < 0))
                g_view.folder = -1, g_view.selected = -1;
            int remove = -1;
            for (int i = 0; i < static_cast<int>(g_model.folders.size()); ++i)
            {
                ImGui::SameLine(0, gap);
                ImGui::PushID(i);
                if (ui::button(nullptr, g_model.folders[i].label.c_str(), nullptr, g_view.folder == i))
                    g_view.folder = i, g_view.selected = -1;
                ui::tooltip((absolute(g_model.folders[i].path).lexically_normal().string() + "\nright click for more").c_str());
                if (ui::beginContextMenu("##folder"))
                {
                    if (ui::menuItem("Open in file manager"))
                        openFolder(absolute(g_model.folders[i].path));
                    if (ui::menuItem("Remove from the library"))
                        remove = i;
                    ui::endMenu();
                }
                ImGui::PopID();
            }
            ImGui::SameLine(0, gap);
            if (ui::iconButton(icon::Plus, "+", "Add a folder with apps"))
                pickFolder();
            if (ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && ImGui::GetIO().MouseWheel != 0.0f)
                ImGui::SetScrollX(ImGui::GetScrollX() - ImGui::GetIO().MouseWheel * ui::px(80));
            ImGui::EndChild();
            if (remove >= 0)
            {
                removeFolder(remove);
                g_view.folder = -1;
                g_view.selected = -1;
            }
            return top + h + ui::px(18);
        }

        float cardHeight(float width)
        {
            const float pad = ui::px(12);
            return std::floor((width - pad * 2) * 2.0f / 3.0f) + pad * 2 + ui::px(72);
        }

        void cover(ImDrawList *dl, const App *a, const std::string &name, ImVec2 lo, ImVec2 hi, float round)
        {
            if (a && a->texture)
            {
                float w = 1.0f, h = 1.0f;
                SDL_GetTextureSize(a->texture, &w, &h);
                const float k = (w * (hi.y - lo.y)) / std::max(h * (hi.x - lo.x), 1.0f);
                const float cutX = k > 1.0f ? 0.5f - 0.5f / k : 0.0f, cutY = k < 1.0f ? 0.5f - 0.5f * k : 0.0f;
                dl->AddImageRounded(ImTextureRef(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(a->texture))), lo, hi, {cutX, cutY},
                                    {1.0f - cutX, 1.0f - cutY}, IM_COL32_WHITE, round);
                return;
            }
            dl->AddRectFilled(lo, hi, ui::kRaised, round);
            const std::string initial(1, static_cast<char>(std::toupper(static_cast<unsigned char>(name.empty() ? '?' : name[0]))));
            const float big = ui::px(48);
            ui::bold(dl, initial.c_str(), (lo.x + hi.x - ui::boldWidth(initial.c_str(), big)) * 0.5f, (lo.y + hi.y) * 0.5f, ui::kFaint, big);
        }

        void card(App &a, int index, float width)
        {
            const float pad = ui::px(12), imgW = width - pad * 2, imgH = std::floor(imgW * 2.0f / 3.0f), r = ui::px(16);
            const ImVec2 lo = ImGui::GetCursorScreenPos(), hi{lo.x + width, lo.y + cardHeight(width)};
            const ImVec2 img{lo.x + pad, lo.y + pad}, end{img.x + imgW, img.y + imgH};
            ImGui::PushID(a.path.c_str());
            ImGui::InvisibleButton("##card", {width, hi.y - lo.y});
            const bool over = ImGui::IsItemHovered();
            if (ImGui::IsItemClicked())
                g_view.selected = index;
            if (over && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                launch(a);
            if (ui::beginContextMenu("##card"))
            {
                if (ui::menuItem("Run", false, "Enter"))
                    launch(a);
                if (ui::menuItem("Open source folder"))
                    openFolder(fs::path(a.path).parent_path());
                if (ui::menuItem("Copy path"))
                    SDL_SetClipboardText(a.path.c_str());
                ui::endMenu();
            }
            const bool chosen = g_view.selected == index;
            ImDrawList *dl = ImGui::GetWindowDrawList();
            const ImGuiID id = ImGui::GetID("##card");
            const float hover = ui::animate(id ^ 0x5A000001u, over ? 1.0f : 0.0f);
            const float pick = ui::animate(id ^ 0x5A000003u, chosen ? 1.0f : 0.0f, 16.0f);
            dl->AddRectFilled(lo, hi, ui::mix(ui::mix(ui::kSurface, ui::kCardHover, hover), ui::kCardChosen, pick), r);
            cover(dl, &a, a.name, img, end, r - pad * 0.5f);
            float y = end.y + ui::px(20);
            const std::string &tag = g_model.folders[a.folder].label;
            const float tagW = ui::noteWidth(tag.c_str(), ui::px(ui::kTiny));
            ui::boldClipped(dl, a.name.c_str(), img.x + ui::px(2), y, imgW - tagW - ui::px(16), ui::kText);
            ui::note(dl, tag.c_str(), end.x - tagW - ui::px(2), y, ui::kFaint, ui::px(ui::kTiny));
            y += ui::px(14);
            if (!a.desc.empty())
                ui::paragraph(dl, a.desc.c_str(), img.x + ui::px(2), y, imgW - ui::px(4), ui::kDim, ui::px(ui::kSmall), 2);
            if (over)
                ui::tooltip(a.path.c_str());
            if (chosen && g_view.scrollToSelected)
            {
                ImGui::SetScrollHereY(0.5f);
                g_view.scrollToSelected = false;
            }
            ImGui::PopID();
        }

        void centred(ImDrawList *dl, const char *text, float cx, float y, ImU32 colour, float size, bool strong)
        {
            if (strong)
                ui::bold(dl, text, cx - ui::boldWidth(text, size) * 0.5f, y, colour, size);
            else
                ui::note(dl, text, cx - ui::noteWidth(text, size) * 0.5f, y, colour, size);
        }

        void message(const char *title, const char *text, bool offerFolder)
        {
            const ImVec2 origin = ImGui::GetCursorScreenPos(), size = ImGui::GetContentRegionAvail();
            ImDrawList *dl = ImGui::GetWindowDrawList();
            const float cx = origin.x + size.x * 0.5f;
            float y = origin.y + size.y * 0.36f;
            if (ui::icons())
                ui::glyph(dl, icon::FolderOpen, {cx, y}, ui::kSoft, ui::px(44));
            y += ui::px(52);
            centred(dl, title, cx, y, ui::kText, ui::px(ui::kTitle), true);
            y += ui::px(34);
            centred(dl, text, cx, y, ui::kDim, ui::px(ui::kBody), false);
            if (!offerFolder)
                return;
            ImGui::SetCursorScreenPos({cx - ui::buttonWidth(icon::Plus, "Add folder") * 0.5f, y + ui::px(28)});
            if (ui::button(icon::Plus, "Add folder", nullptr, true))
                pickFolder();
        }

        void keys(const std::vector<int> &shown)
        {
            if (shown.empty() || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId))
                return;
            const auto at = std::find(shown.begin(), shown.end(), g_view.selected);
            int pos = at == shown.end() ? -1 : static_cast<int>(at - shown.begin());
            int move = 0;
            if (ImGui::IsKeyPressed(ImGuiKey_DownArrow))
                move = g_view.columns;
            else if (ImGui::IsKeyPressed(ImGuiKey_UpArrow))
                move = -g_view.columns;
            else if (!ImGui::GetIO().WantTextInput || !g_view.search[0])
            {
                if (ImGui::IsKeyPressed(ImGuiKey_RightArrow))
                    move = 1;
                else if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow))
                    move = -1;
            }
            if (move)
            {
                pos = pos < 0 ? 0 : std::clamp(pos + move, 0, static_cast<int>(shown.size()) - 1);
                g_view.selected = shown[pos];
                g_view.scrollToSelected = true;
            }
            if (ImGui::IsKeyPressed(ImGuiKey_Enter) && pos >= 0)
                launch(g_model.apps[g_view.selected]);
        }

        void smoothScroll()
        {
            const ImGuiIO &io = ImGui::GetIO();
            if (ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && io.MouseWheel != 0.0f)
            {
                if (!g_view.scrolling)
                    g_view.scrollTarget = ImGui::GetScrollY();
                g_view.scrollTarget = std::clamp(g_view.scrollTarget - io.MouseWheel * ui::px(130), 0.0f, ImGui::GetScrollMaxY());
                g_view.scrolling = true;
            }
            if (!g_view.scrolling)
                return;
            const float now = ImGui::GetScrollY(), step = 1.0f - std::exp(-18.0f * std::min(io.DeltaTime, 1.0f / 30.0f));
            if (std::fabs(g_view.scrollTarget - now) < 1.0f || ImGui::IsMouseDown(ImGuiMouseButton_Left))
            {
                g_view.scrolling = false;
                return;
            }
            ImGui::SetScrollY(now + (g_view.scrollTarget - now) * step);
            ui::restartAnimation(kScrolling);
        }

        void grid(float height)
        {
            const std::vector<int> shown = filtered();
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(ui::px(28), ui::px(2)));
            ImGui::BeginChild("##grid", {ImGui::GetWindowWidth(), height}, ImGuiChildFlags_AlwaysUseWindowPadding,
                              ImGuiWindowFlags_NoScrollWithMouse);
            smoothScroll();
            const ImVec2 area = ImGui::GetWindowPos(), extent = ImGui::GetWindowSize();
            const std::string what = std::to_string(g_view.folder) + g_view.search;
            if (what != g_view.shown)
            {
                g_view.shown = what;
                ui::restartAnimation(kGridFade);
            }
            ui::veil(area, {area.x + extent.x, area.y + extent.y}, 1.0f - ui::animate(kGridFade, 1.0f, 14.0f, 0.0f));
            const float gap = ui::px(16);
            const float avail = ImGui::GetContentRegionAvail().x;
            const int columns = std::clamp(static_cast<int>((avail + gap) / (ui::px(kCardWidth) + gap)), 1, kMaxColumns);
            const float width = std::floor((avail - gap * static_cast<float>(columns - 1)) / static_cast<float>(columns));
            g_view.columns = columns;
            keys(shown);
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(gap, gap));
            for (size_t i = 0; i < shown.size(); ++i)
            {
                if (i % static_cast<size_t>(columns))
                    ImGui::SameLine();
                card(g_model.apps[shown[i]], shown[i], width);
            }
            ImGui::PopStyleVar();
            if (shown.empty())
            {
                if (g_model.folders.empty())
                    message("No folders yet", "Add a folder with your apps: every .cpp with app_main becomes a card.", true);
                else if (g_view.search[0])
                    message("Nothing found", "No app matches the search.", false);
                else
                    message("No apps here", "Every .cpp with app_main in this folder becomes a card.", true);
            }
            ImGui::EndChild();
            ImGui::PopStyleVar();
        }

        const App *current()
        {
            for (const App &a : g_model.apps)
                if (a.path == g_model.currentPath)
                    return &a;
            return nullptr;
        }

        std::string status()
        {
            std::string step = g_model.job.step();
            if (step.empty() && !g_model.log.empty())
            {
                step = g_model.log.back().text;
                if (step.rfind("[Pip3D] ", 0) == 0)
                    step.erase(0, 8);
            }
            return step;
        }

        void logView(ImVec2 size)
        {
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::ColorConvertU32ToFloat4(ui::kSurface));
            ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, ui::px(14));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(ui::px(16), ui::px(12)));
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, ui::px(3)));
            ImGui::BeginChild("##log", size, ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_HorizontalScrollbar);
            ImGui::PushFont(ui::regularFont(), ui::kSmall);
            for (const JobLine &l : g_model.log)
            {
                const ImU32 ink = l.severity == Severity::Error     ? ui::kError
                                  : l.severity == Severity::Warning ? ui::kWarn
                                                                    : ui::kDim;
                ImGui::PushStyleColor(ImGuiCol_Text, ink);
                ImGui::TextUnformatted(l.text.c_str());
                ImGui::PopStyleColor();
            }
            ImGui::PopFont();
            if (ImGui::IsWindowAppearing())
                ImGui::SetScrollHereY(1.0f);
            ImGui::EndChild();
            ImGui::PopStyleVar(3);
            ImGui::PopStyleColor();
        }

        void building(ImVec2 size)
        {
            ImDrawList *dl = ImGui::GetWindowDrawList();
            const float cx = std::floor(size.x * 0.5f);
            const float imgW = std::floor(std::min(ui::px(360), std::min(size.x * 0.6f, (size.y - ui::px(230)) * 1.5f)));
            const float imgH = std::floor(imgW * 2.0f / 3.0f);
            float y = std::floor((size.y - imgH - ui::px(190)) * 0.5f);
            cover(dl, current(), g_model.current, {cx - std::floor(imgW * 0.5f), y}, {cx + std::floor(imgW * 0.5f), y + imgH}, ui::px(16));
            y += imgH + ui::px(36);
            centred(dl, g_model.current.c_str(), cx, y, ui::kText, ui::px(ui::kTitle), true);
            y += ui::px(32);
            char percent[16];
            std::snprintf(percent, sizeof(percent), "%d%%", static_cast<int>(g_model.job.progress() * 100.0f));
            std::string line = std::string("Building  ") + percent;
            const std::string step = status();
            if (!step.empty())
                line += "  \xC2\xB7  " + step;
            const float lineSize = ui::px(ui::kSmall), room = std::min(ui::px(520), size.x - ui::px(48));
            const float lineW = std::min(ui::noteWidth(line.c_str(), lineSize), room);
            ui::noteClipped(dl, line.c_str(), cx - std::floor(lineW * 0.5f), y, room, ui::kDim, lineSize);
            y += ui::px(28);
            const float barW = std::floor(std::min(ui::px(420), size.x - ui::px(80))), barH = ui::px(6);
            const float left = cx - std::floor(barW * 0.5f);
            dl->AddRectFilled({left, y}, {left + barW, y + barH}, ui::kRaised, barH * 0.5f);
            const float eased = ui::animate(kBuildProgress, std::clamp(g_model.job.progress(), 0.0f, 1.0f), 8.0f, 0.0f);
            const float done = std::floor(barW * eased);
            if (done >= barH)
                dl->AddRectFilled({left, y}, {left + done, y + barH}, ui::kAccent, barH * 0.5f);
            y += ui::px(36);
            ImGui::SetCursorPos({cx - std::floor(ui::buttonWidth(icon::Close, "Cancel") * 0.5f), y});
            if (ui::button(icon::Close, "Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape))
            {
                g_model.cancelled = true;
                g_model.job.kill();
            }
        }

        void failed(ImVec2 size)
        {
            ImDrawList *dl = ImGui::GetWindowDrawList();
            const float cx = std::floor(size.x * 0.5f), h = ui::buttonHeight();
            const float width = std::floor(std::min(ui::px(860), size.x - ui::px(64)));
            const float logH = std::floor(std::max(ui::px(120), size.y * 0.5f));
            float y = std::floor((size.y - logH - ui::px(150)) * 0.5f);
            centred(dl, g_model.crashed ? "The app stopped with an error" : "Build failed", cx, y + ui::px(12), ui::kText, ui::px(ui::kTitle), true);
            centred(dl, g_model.current.c_str(), cx, y + ui::px(44), ui::kDim, ui::px(ui::kBody), false);
            y += ui::px(70);
            ImGui::SetCursorPos({cx - std::floor(width * 0.5f), y});
            logView({width, logH});
            y += logH + ui::px(20);
            const float backW = ui::buttonWidth(nullptr, "Back"), copyW = ui::buttonWidth(icon::Copy, "Copy log"), gap = ui::px(8);
            ImGui::SetCursorPos({cx - std::floor((backW + gap + copyW) * 0.5f), y});
            if (ui::button(nullptr, "Back", nullptr, true) || ImGui::IsKeyPressed(ImGuiKey_Escape))
                g_model.phase = Phase::Browse;
            ImGui::SetCursorPos({cx - std::floor((backW + gap + copyW) * 0.5f) + backW + gap, y});
            if (ui::button(icon::Copy, "Copy log"))
            {
                std::string all;
                for (const JobLine &l : g_model.log)
                    all += l.text + '\n';
                SDL_SetClipboardText(all.c_str());
            }
            ImGui::Dummy({1, h});
        }

        void frame()
        {
            const ImVec2 size = ImGui::GetIO().DisplaySize;
            ImGui::SetNextWindowPos({0, 0});
            ImGui::SetNextWindowSize(size);
            ImGui::PushStyleColor(ImGuiCol_WindowBg, ImGui::ColorConvertU32ToFloat4(ui::kBg));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
            ImGui::Begin("##library", nullptr,
                         ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                             ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse);
            static Phase previous = Phase::Browse;
            if (g_model.phase != previous)
            {
                previous = g_model.phase;
                ui::restartAnimation(kScreenFade);
                ui::restartAnimation(kBuildProgress);
            }
            ui::veil({0, 0}, size, 1.0f - ui::animate(kScreenFade, 1.0f, 11.0f, 0.0f));
            if (g_model.phase == Phase::Building)
                building(size);
            else if (g_model.phase == Phase::Failed)
                failed(size);
            else
            {
                const float top = header(size.x);
                ImGui::SetCursorPos({0, top});
                grid(std::max(ui::px(60), size.y - top - ui::px(10)));
            }
            ImGui::End();
            ImGui::PopStyleVar(2);
            ImGui::PopStyleColor();
        }
    }

    Model &model()
    {
        return g_model;
    }

    int run()
    {
        Model &m = g_model;
        m.root = env("PIP3D_ROOT");
        m.python = env("PIP3D_SIM_PYTHON");
        m.script = env("PIP3D_SIM_SCRIPT");
        if (m.root.empty() || m.script.empty())
        {
            std::printf("[Pip3D] start the library with: python Tools/Simulator/Sim.py\n");
            return 1;
        }
        const std::string ini = env("PIP3D_SIM_INI");
        m.list = ((ini.empty() ? fs::path(m.root) / "Tools" / "Output" / "Simulator" : fs::path(ini).parent_path()) / "Library.txt").string();
        if (!SDL_Init(SDL_INIT_VIDEO))
            return 1;
        if (!SDL_CreateWindowAndRenderer("Pip3D Simulator", 1180, 760, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY, &m.window,
                                         &m.renderer))
            return 1;
        SDL_SetRenderVSync(m.renderer, 1);
        SDL_SetWindowMinimumSize(m.window, 640, 420);
        ImGui::CreateContext();
        ImGui::GetIO().IniFilename = nullptr;
        ui::init(m.window, m.renderer);
        SDL_StartTextInput(m.window);
        loadFolders();
        scan();

        bool open = true;
        while (open)
        {
            SDL_Event e;
            if (SDL_WaitEventTimeout(&e, ui::animating() ? 1 : m.phase == Phase::Browse ? 50
                                                                                        : 16))
                do
                {
                    ImGui_ImplSDL3_ProcessEvent(&e);
                    if (e.type == SDL_EVENT_QUIT || e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
                        open = false;
                    if (e.type == SDL_EVENT_WINDOW_FOCUS_GAINED && m.phase == Phase::Browse)
                        scan();
                } while (SDL_PollEvent(&e));
            addPicked();
            poll();
            if (m.phase == Phase::Running)
                continue;
            ui::beginFrame();
            frame();
            const float density = SDL_GetWindowPixelDensity(m.window);
            SDL_SetRenderScale(m.renderer, density, density);
            SDL_SetRenderDrawColor(m.renderer, 8, 8, 8, 255);
            SDL_RenderClear(m.renderer);
            ui::endFrame(m.renderer);
            SDL_RenderPresent(m.renderer);
        }
        m.job.kill();
        ui::shutdown();
        SDL_Quit();
        return 0;
    }
}

int main(int, char **)
{
    return sim::library::run();
}
