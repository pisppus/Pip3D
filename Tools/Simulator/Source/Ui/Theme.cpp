#include "Ui/Ui.hpp"

#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

#include <cmath>
#include <cstdio>

namespace sim::ui
{
    namespace
    {
        float g_scale = 1.0f;
        ImFont *g_icons = nullptr;
        ImFont *g_bold = nullptr;
        ImFont *g_regular = nullptr;

        bool exists(const char *path)
        {
            FILE *f = std::fopen(path, "rb");
            if (f)
                std::fclose(f);
            return f != nullptr;
        }

        ImVec4 rgba(ImU32 c)
        {
            return ImGui::ColorConvertU32ToFloat4(c);
        }

        void theme()
        {
            ImGui::StyleColorsDark();
            ImGuiStyle &st = ImGui::GetStyle();
            st.WindowRounding = 0;
            st.ChildRounding = 12;
            st.FrameRounding = 9;
            st.PopupRounding = 12;
            st.GrabRounding = 9;
            st.ScrollbarRounding = 9;
            st.WindowBorderSize = 0;
            st.ChildBorderSize = 0;
            st.PopupBorderSize = 1;
            st.FrameBorderSize = 0;
            st.WindowPadding = {14, 12};
            st.FramePadding = {12, 6};
            st.ItemSpacing = {8, 7};
            st.ScrollbarSize = 10;
            ImVec4 *c = st.Colors;
            c[ImGuiCol_Text] = rgba(kText);
            c[ImGuiCol_TextDisabled] = rgba(kDim);
            c[ImGuiCol_WindowBg] = rgba(kBg);
            c[ImGuiCol_ChildBg] = rgba(IM_COL32(0, 0, 0, 0));
            c[ImGuiCol_PopupBg] = rgba(kSurface);
            c[ImGuiCol_Border] = rgba(kLine);
            c[ImGuiCol_FrameBg] = rgba(IM_COL32(0, 0, 0, 0));
            c[ImGuiCol_FrameBgHovered] = rgba(IM_COL32(0, 0, 0, 0));
            c[ImGuiCol_FrameBgActive] = rgba(IM_COL32(0, 0, 0, 0));
            c[ImGuiCol_ScrollbarBg] = rgba(IM_COL32(0, 0, 0, 0));
            c[ImGuiCol_ScrollbarGrab] = rgba(kHover);
            c[ImGuiCol_ScrollbarGrabHovered] = rgba(kPressed);
            c[ImGuiCol_ScrollbarGrabActive] = rgba(kFaint);
            c[ImGuiCol_TextSelectedBg] = rgba(IM_COL32(90, 90, 90, 160));
            c[ImGuiCol_NavCursor] = rgba(IM_COL32(0, 0, 0, 0));
            for (int i = 0; i < ImGuiCol_COUNT; ++i)
            {
                const float v = (c[i].x + c[i].y + c[i].z) / 3.0f;
                c[i] = ImVec4(v, v, v, c[i].w);
            }
            st.ScaleAllSizes(g_scale);
            st.FontScaleDpi = g_scale;
        }
    }

    void init(SDL_Window *window, SDL_Renderer *renderer)
    {
        const float content = SDL_GetDisplayContentScale(SDL_GetDisplayForWindow(window));
        g_scale = content > 0.0f ? content : 1.0f;
        theme();
        ImGuiIO &io = ImGui::GetIO();
        auto load = [&](const char *path, float size) { return exists(path) ? io.Fonts->AddFontFromFileTTF(path, size) : nullptr; };
        if (!load(PIP3D_SIM_FONT, kBody))
            io.Fonts->AddFontDefaultVector();
        g_bold = load(PIP3D_SIM_BOLD, kBody);
        g_regular = load(PIP3D_SIM_REGULAR, kBody);
        g_icons = load(PIP3D_SIM_ICONS, kBody);
        ImGui::GetStyle().FontSizeBase = kBody;
        ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
        ImGui_ImplSDLRenderer3_Init(renderer);
    }

    void shutdown()
    {
        ImGui_ImplSDLRenderer3_Shutdown();
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext();
    }

    void beginFrame()
    {
        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
    }

    void endFrame(SDL_Renderer *renderer)
    {
        ImGui::Render();
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
    }

    float px(float v)
    {
        return std::floor(v * g_scale + 0.5f);
    }

    bool icons()
    {
        return g_icons != nullptr;
    }

    ImFont *iconFont()
    {
        return g_icons ? g_icons : ImGui::GetFont();
    }

    ImFont *boldFont()
    {
        return g_bold ? g_bold : ImGui::GetFont();
    }

    ImFont *regularFont()
    {
        return g_regular ? g_regular : ImGui::GetFont();
    }
}
