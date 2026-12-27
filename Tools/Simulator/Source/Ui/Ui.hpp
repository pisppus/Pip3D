#pragma once

#include <SDL3/SDL.h>
#include <imgui.h>

#include <cstddef>

namespace sim::ui
{
    inline constexpr ImU32 kBg = IM_COL32(8, 8, 8, 255);
    inline constexpr ImU32 kSurface = IM_COL32(17, 17, 17, 255);
    inline constexpr ImU32 kCardHover = IM_COL32(23, 23, 23, 255);
    inline constexpr ImU32 kCardChosen = IM_COL32(29, 29, 29, 255);
    inline constexpr ImU32 kRaised = IM_COL32(27, 27, 27, 255);
    inline constexpr ImU32 kHover = IM_COL32(38, 38, 38, 255);
    inline constexpr ImU32 kPressed = IM_COL32(50, 50, 50, 255);
    inline constexpr ImU32 kLine = IM_COL32(32, 32, 32, 255);
    inline constexpr ImU32 kText = IM_COL32(236, 236, 236, 255);
    inline constexpr ImU32 kSoft = IM_COL32(180, 180, 180, 255);
    inline constexpr ImU32 kDim = IM_COL32(128, 128, 128, 255);
    inline constexpr ImU32 kFaint = IM_COL32(90, 90, 90, 255);
    inline constexpr ImU32 kAccent = IM_COL32(236, 236, 236, 255);
    inline constexpr ImU32 kAccentHover = IM_COL32(255, 255, 255, 255);
    inline constexpr ImU32 kAccentHeld = IM_COL32(206, 206, 206, 255);
    inline constexpr ImU32 kInk = IM_COL32(10, 10, 10, 255);
    inline constexpr ImU32 kWarn = IM_COL32(200, 200, 200, 255);
    inline constexpr ImU32 kError = IM_COL32(255, 255, 255, 255);

    inline constexpr float kBody = 17.0f;
    inline constexpr float kSmall = 15.8f;
    inline constexpr float kTiny = 14.8f;
    inline constexpr float kTitle = 27.0f;
    inline constexpr float kHuge = 38.0f;
    inline constexpr float kRound = 9.0f;

    namespace icon
    {
        inline constexpr const char *Restart = "";
        inline constexpr const char *Build = "";
        inline constexpr const char *Auto = "";
        inline constexpr const char *Camera = "";
        inline constexpr const char *Monitor = "";
        inline constexpr const char *Scale = "";
        inline constexpr const char *Smooth = "";
        inline constexpr const char *Pixels = "";
        inline constexpr const char *Stats = "";
        inline constexpr const char *Console = "";
        inline constexpr const char *Full = "";
        inline constexpr const char *Grid = "";
        inline constexpr const char *History = "";
        inline constexpr const char *Folder = "";
        inline constexpr const char *FolderPlus = "";
        inline constexpr const char *FolderOpen = "";
        inline constexpr const char *Search = "";
        inline constexpr const char *Chevron = "";
        inline constexpr const char *Speed = "";
        inline constexpr const char *More = "";
        inline constexpr const char *Close = "";
        inline constexpr const char *Copy = "";
        inline constexpr const char *Trash = "";
        inline constexpr const char *Follow = "";
        inline constexpr const char *Send = "";
        inline constexpr const char *Prompt = "";
        inline constexpr const char *Play = "\ue13c";
        inline constexpr const char *Pause = "\ue12e";
        inline constexpr const char *StepBack = "\ue3ed";
        inline constexpr const char *StepForward = "\ue3ee";
        inline constexpr const char *ChevronDown = "\ue06d";
        inline constexpr const char *Plus = "\ue13d";
        inline constexpr const char *Video = "\ue1a5";
        inline constexpr const char *Stop = "\ue167";
        inline constexpr const char *Check = "";
    }

    enum class Transport
    {
        Play,
        Pause,
        Back,
        Forward
    };

    enum class Kind
    {
        Action,
        Off,
        On
    };

    float animate(ImGuiID id, float target, float speed = 18.0f, float start = -1.0f);
    void restartAnimation(ImGuiID id, float value = 0.0f);
    [[nodiscard]] bool animating();
    [[nodiscard]] ImU32 mix(ImU32 a, ImU32 b, float t);
    [[nodiscard]] ImU32 fade(ImU32 colour, float alpha);
    void veil(ImVec2 lo, ImVec2 hi, float alpha);

    void init(SDL_Window *window, SDL_Renderer *renderer);
    void shutdown();
    void beginFrame();
    void endFrame(SDL_Renderer *renderer);

    [[nodiscard]] float px(float v);
    [[nodiscard]] bool icons();
    [[nodiscard]] ImFont *iconFont();
    [[nodiscard]] ImFont *boldFont();
    [[nodiscard]] ImFont *regularFont();

    [[nodiscard]] float textWidth(const char *text, float size = 0.0f);
    void label(ImDrawList *dl, const char *text, float x, float cy, ImU32 colour, float size = 0.0f);
    void labelClipped(ImDrawList *dl, const char *text, float x, float cy, float width, ImU32 colour, float size = 0.0f);
    [[nodiscard]] float boldWidth(const char *text, float size = 0.0f);
    void bold(ImDrawList *dl, const char *text, float x, float cy, ImU32 colour, float size = 0.0f);
    void boldClipped(ImDrawList *dl, const char *text, float x, float cy, float width, ImU32 colour, float size = 0.0f);
    void paragraph(ImDrawList *dl, const char *text, float x, float y, float width, ImU32 colour, float size, int lines);
    [[nodiscard]] float noteWidth(const char *text, float size = 0.0f);
    void note(ImDrawList *dl, const char *text, float x, float cy, ImU32 colour, float size = 0.0f);
    void noteClipped(ImDrawList *dl, const char *text, float x, float cy, float width, ImU32 colour, float size = 0.0f);
    void glyph(ImDrawList *dl, const char *icon, ImVec2 centre, ImU32 colour, float size = 0.0f);
    void transport(ImDrawList *dl, Transport shape, ImVec2 centre, float size, ImU32 colour);
    void tooltip(const char *text);

    [[nodiscard]] float buttonHeight();
    bool iconButton(const char *icon, const char *fallback, const char *tip, Kind kind = Kind::Action, bool enabled = true);
    bool transportButton(Transport shape, const char *tip, Kind kind = Kind::Action, bool enabled = true);
    [[nodiscard]] float buttonWidth(const char *icon, const char *text);
    bool button(const char *icon, const char *text, const char *tip = nullptr, bool primary = false, float width = 0.0f);

    [[nodiscard]] float dropdownWidth(const char *icon, const char *value, bool compact);
    bool dropdown(const char *id, const char *icon, int &value, const char *const *items, int count, const char *tip, bool compact,
                  float below = 0.0f);

    bool beginMenu(const char *id, ImVec2 at, float width = 0.0f);
    bool beginContextMenu(const char *id);
    void endMenu();
    bool menuItem(const char *text, bool checked = false, const char *shortcut = nullptr);
    void menuLabel(const char *text);
    void menuSeparator();

    bool search(const char *id, char *text, size_t size, float width, const char *hint);
    void progress(float fraction, ImVec2 size, const char *text);
}
