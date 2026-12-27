#include "Ui/Ui.hpp"

#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>

namespace sim::ui
{
    namespace
    {
        ImGuiStorage g_motion;
        bool g_moving = false;
        float g_menuAlpha = 1.0f;

        float sizeOr(float size)
        {
            return size > 0.0f ? size : ImGui::GetFontSize();
        }

        float capMiddle(ImFont *font, float size)
        {
            const ImFontGlyph *g = font->GetFontBaked(size)->FindGlyph('H');
            return g ? (g->Y0 + g->Y1) * 0.5f : size * 0.5f;
        }

        float widthOf(ImFont *font, const char *text, float size)
        {
            return font->CalcTextSizeA(sizeOr(size), 1e9f, 0.0f, text).x;
        }

        void draw(ImDrawList *dl, ImFont *font, const char *text, float x, float cy, ImU32 colour, float size)
        {
            const float s = sizeOr(size);
            dl->AddText(font, s, {std::floor(x), std::floor(cy - capMiddle(font, s) + 0.5f)}, colour, text);
        }

        std::string fitted(ImFont *font, const char *text, float width, float size)
        {
            if (widthOf(font, text, size) <= width)
                return text;
            std::string s = text;
            while (!s.empty())
            {
                size_t cut = s.size() - 1;
                while (cut > 0 && (static_cast<unsigned char>(s[cut]) & 0xC0) == 0x80)
                    --cut;
                s.resize(cut);
                while (!s.empty() && s.back() == ' ')
                    s.pop_back();
                if (widthOf(font, (s + "\xE2\x80\xA6").c_str(), size) <= width)
                    break;
            }
            return s + "\xE2\x80\xA6";
        }

        struct Face
        {
            ImVec2 lo, hi;
            bool hit, hovered, held;
            ImGuiID id;
            float hover, press;
        };

        Face face(const char *id, ImVec2 size, bool enabled)
        {
            ImGui::BeginDisabled(!enabled);
            const bool hit = ImGui::InvisibleButton(id, size);
            Face f{ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), hit, enabled && ImGui::IsItemHovered(), ImGui::IsItemActive(),
                   ImGui::GetItemID(), 0.0f, 0.0f};
            ImGui::EndDisabled();
            f.hover = animate(f.id ^ 0x5A000001u, f.hovered ? 1.0f : 0.0f);
            f.press = animate(f.id ^ 0x5A000002u, f.held ? 1.0f : 0.0f, 30.0f);
            return f;
        }

        ImVec2 middle(const Face &f)
        {
            return {(f.lo.x + f.hi.x) * 0.5f, (f.lo.y + f.hi.y) * 0.5f};
        }

        ImU32 plain(const Face &f, ImU32 rest, ImU32 over, ImU32 down)
        {
            return mix(mix(rest, over, f.hover), down, f.press);
        }

        float switched(const Face &f, bool on)
        {
            return animate(f.id ^ 0x5A000003u, on ? 1.0f : 0.0f, 16.0f);
        }

        ImU32 toolFill(const Face &f, Kind kind)
        {
            return mix(plain(f, kRaised, kHover, kPressed), plain(f, kAccent, kAccentHover, kAccentHeld), switched(f, kind == Kind::On));
        }

        ImU32 toolInk(const Face &f, Kind kind, bool enabled)
        {
            return enabled ? mix(kText, kInk, switched(f, kind == Kind::On)) : kFaint;
        }

        float menuWidth = 0.0f;

        void popupStyle()
        {
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(5), px(5)));
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, px(2)));
        }
    }

    float animate(ImGuiID id, float target, float speed, float start)
    {
        float *value = g_motion.GetFloatRef(id, -1000.0f);
        if (*value < -999.0f)
            *value = start >= 0.0f ? start : target;
        const float dt = std::min(ImGui::GetIO().DeltaTime, 1.0f / 30.0f);
        *value += (target - *value) * (1.0f - std::exp(-speed * dt));
        if (std::fabs(target - *value) < 0.004f)
            *value = target;
        else
            g_moving = true;
        return *value;
    }

    void restartAnimation(ImGuiID id, float value)
    {
        g_motion.SetFloat(id, value);
        g_moving = true;
    }

    bool animating()
    {
        const bool moving = g_moving;
        g_moving = false;
        return moving;
    }

    ImU32 mix(ImU32 a, ImU32 b, float t)
    {
        ImU32 out = 0;
        for (int shift = 0; shift < 32; shift += 8)
        {
            const float from = static_cast<float>((a >> shift) & 255u), to = static_cast<float>((b >> shift) & 255u);
            out |= static_cast<ImU32>(from + (to - from) * t + 0.5f) << shift;
        }
        return out;
    }

    ImU32 fade(ImU32 colour, float alpha)
    {
        const auto a = static_cast<ImU32>(static_cast<float>(colour >> IM_COL32_A_SHIFT) * std::clamp(alpha, 0.0f, 1.0f) + 0.5f);
        return (colour & ~IM_COL32_A_MASK) | (a << IM_COL32_A_SHIFT);
    }

    void veil(ImVec2 lo, ImVec2 hi, float alpha)
    {
        if (alpha > 0.004f)
            ImGui::GetForegroundDrawList()->AddRectFilled(lo, hi, fade(kBg, alpha));
    }

    float textWidth(const char *text, float size)
    {
        return widthOf(ImGui::GetFont(), text, size);
    }

    void label(ImDrawList *dl, const char *text, float x, float cy, ImU32 colour, float size)
    {
        draw(dl, ImGui::GetFont(), text, x, cy, colour, size);
    }

    void labelClipped(ImDrawList *dl, const char *text, float x, float cy, float width, ImU32 colour, float size)
    {
        label(dl, fitted(ImGui::GetFont(), text, width, size).c_str(), x, cy, colour, size);
    }

    float boldWidth(const char *text, float size)
    {
        return widthOf(boldFont(), text, size);
    }

    void bold(ImDrawList *dl, const char *text, float x, float cy, ImU32 colour, float size)
    {
        draw(dl, boldFont(), text, x, cy, colour, size);
    }

    void boldClipped(ImDrawList *dl, const char *text, float x, float cy, float width, ImU32 colour, float size)
    {
        bold(dl, fitted(boldFont(), text, width, size).c_str(), x, cy, colour, size);
    }

    void paragraph(ImDrawList *dl, const char *text, float x, float y, float width, ImU32 colour, float size, int lines)
    {
        ImFont *font = regularFont();
        const char *end = text + std::strlen(text);
        for (int i = 0; i < lines && text < end; ++i, y += std::floor(size * 1.3f))
        {
            if (i == lines - 1)
            {
                dl->AddText(font, size, {x, y}, colour, fitted(font, text, width, size).c_str());
                return;
            }
            const char *cut = std::max(font->CalcWordWrapPosition(size, text, end, width), text + 1);
            dl->AddText(font, size, {x, y}, colour, text, cut);
            text = cut;
            while (text < end && (*text == ' ' || *text == '\n'))
                ++text;
        }
    }

    float noteWidth(const char *text, float size)
    {
        return widthOf(regularFont(), text, size);
    }

    void note(ImDrawList *dl, const char *text, float x, float cy, ImU32 colour, float size)
    {
        draw(dl, regularFont(), text, x, cy, colour, size);
    }

    void noteClipped(ImDrawList *dl, const char *text, float x, float cy, float width, ImU32 colour, float size)
    {
        note(dl, fitted(regularFont(), text, width, size).c_str(), x, cy, colour, size);
    }

    void glyph(ImDrawList *dl, const char *icon, ImVec2 centre, ImU32 colour, float size)
    {
        const float s = sizeOr(size);
        dl->AddText(iconFont(), s, {std::floor(centre.x - s * 0.5f + 0.5f), std::floor(centre.y - s * 0.5f + 0.5f)}, colour, icon);
    }

    void transport(ImDrawList *dl, Transport shape, ImVec2 c, float s, ImU32 colour)
    {
        static constexpr const char *kShape[] = {icon::Play, icon::Pause, icon::StepBack, icon::StepForward};
        glyph(dl, kShape[static_cast<int>(shape)], c, colour, s);
    }

    void tooltip(const char *text)
    {
        if (!text || !ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal | ImGuiHoveredFlags_AllowWhenDisabled))
            return;
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(10), px(6)));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, px(8));
        ImGui::SetTooltip("%s", text);
        ImGui::PopStyleVar(2);
    }

    float buttonHeight()
    {
        return px(34);
    }

    bool iconButton(const char *icon, const char *fallback, const char *tip, Kind kind, bool enabled)
    {
        const float h = buttonHeight();
        const float w = icons() ? h : textWidth(fallback) + px(16);
        ImGui::PushID(icon);
        const Face f = face("##icon", {w, h}, enabled);
        ImGui::PopID();
        ImDrawList *dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(f.lo, f.hi, toolFill(f, kind), px(kRound));
        if (icons())
            glyph(dl, icon, middle(f), toolInk(f, kind, enabled), px(17));
        else
            label(dl, fallback, f.lo.x + px(8), middle(f).y, toolInk(f, kind, enabled));
        tooltip(tip);
        return f.hit;
    }

    bool transportButton(Transport shape, const char *tip, Kind kind, bool enabled)
    {
        const float h = buttonHeight();
        ImGui::PushID(static_cast<int>(shape));
        const Face f = face("##transport", {h, h}, enabled);
        ImGui::PopID();
        ImDrawList *dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(f.lo, f.hi, toolFill(f, kind), px(kRound));
        transport(dl, shape, middle(f), px(17), toolInk(f, kind, enabled));
        tooltip(tip);
        return f.hit;
    }

    float buttonWidth(const char *icon, const char *text)
    {
        const float iw = icons() && icon ? px(16) + px(8) : 0.0f;
        return std::floor(px(12) * 2 + iw + boldWidth(text));
    }

    bool button(const char *icon, const char *text, const char *tip, bool primary, float width)
    {
        const float w = width > 0.0f ? width : buttonWidth(icon, text);
        ImGui::PushID(text);
        const Face f = face("##button", {w, buttonHeight()}, true);
        ImGui::PopID();
        ImDrawList *dl = ImGui::GetWindowDrawList();
        const float on = switched(f, primary);
        const ImU32 fill = mix(plain(f, kRaised, kHover, kPressed), plain(f, kAccent, kAccentHover, kAccentHeld), on);
        const ImU32 ink = mix(kText, kInk, on);
        dl->AddRectFilled(f.lo, f.hi, fill, px(kRound));
        const float content = buttonWidth(icon, text) - px(24);
        float x = std::floor(f.lo.x + (w - content) * 0.5f);
        const float cy = middle(f).y;
        if (icons() && icon)
        {
            glyph(dl, icon, {x + px(8), cy}, ink, px(15));
            x += px(16) + px(8);
        }
        if (primary)
            bold(dl, text, x, cy, ink);
        else
            label(dl, text, x + (boldWidth(text) - textWidth(text)) * 0.5f, cy, ink);
        tooltip(tip);
        return f.hit;
    }

    float dropdownWidth(const char *icon, const char *value, bool compact)
    {
        float w = px(10) + px(18);
        if (icons() && icon)
            w += px(16);
        if (!compact || !icons())
            w += textWidth(value) + (icons() && icon ? px(7) : 0.0f);
        return std::floor(w + px(4));
    }

    bool dropdown(const char *id, const char *icon, int &value, const char *const *items, int count, const char *tip, bool compact,
                  float below)
    {
        const bool popup = ImGui::IsPopupOpen(id);
        ImGui::PushID(id);
        const Face f = face("##drop", {dropdownWidth(icon, items[value], compact), buttonHeight()}, true);
        ImGui::PopID();
        ImDrawList *dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(f.lo, f.hi, mix(plain(f, kRaised, kHover, kPressed), kPressed, switched(f, popup)), px(kRound));
        const float cy = middle(f).y;
        float x = f.lo.x + px(10);
        if (icons() && icon)
        {
            glyph(dl, icon, {x + px(8), cy}, kSoft, px(15));
            x += px(16);
        }
        if (!compact || !icons())
        {
            if (icons() && icon)
                x += px(7);
            label(dl, items[value], x, cy, kText);
        }
        glyph(dl, icon::ChevronDown, {f.hi.x - px(13), cy}, kDim, px(14));
        tooltip(popup ? nullptr : tip);
        if (f.hit)
            ImGui::OpenPopup(id);

        float width = f.hi.x - f.lo.x;
        for (int i = 0; i < count; ++i)
            width = std::max(width, textWidth(items[i]) + px(58));
        bool changed = false;
        if (beginMenu(id, {f.lo.x, std::max(f.hi.y + px(8), below)}, width))
        {
            for (int i = 0; i < count; ++i)
                if (menuItem(items[i], i == value))
                {
                    changed = i != value;
                    value = i;
                }
            endMenu();
        }
        return changed;
    }

    bool beginMenu(const char *id, ImVec2 at, float width)
    {
        const float shown = animate(ImGui::GetID(id) ^ 0x5A000004u, ImGui::IsPopupOpen(id) ? 1.0f : 0.0f, 20.0f, 0.0f);
        ImGui::SetNextWindowPos({at.x, at.y - std::floor((1.0f - shown) * px(8))});
        g_menuAlpha = shown;
        popupStyle();
        if (!ImGui::BeginPopup(id))
        {
            ImGui::PopStyleVar(2);
            return false;
        }
        menuWidth = width > 0.0f ? width : px(200);
        return true;
    }

    bool beginContextMenu(const char *id)
    {
        const float shown = animate(ImGui::GetID(id) ^ 0x5A000004u, ImGui::IsPopupOpen(id) ? 1.0f : 0.0f, 20.0f, 0.0f);
        popupStyle();
        if (!ImGui::BeginPopupContextItem(id))
        {
            ImGui::PopStyleVar(2);
            return false;
        }
        menuWidth = px(200);
        g_menuAlpha = shown;
        return true;
    }

    void endMenu()
    {
        ImDrawList *dl = ImGui::GetWindowDrawList();
        for (ImDrawVert &v : dl->VtxBuffer)
            v.col = fade(v.col, g_menuAlpha);
        ImGui::EndPopup();
        ImGui::PopStyleVar(2);
    }

    bool menuItem(const char *text, bool checked, const char *shortcut)
    {
        const float h = px(34), w = menuWidth;
        ImGui::PushID(text);
        const Face f = face("##item", {w, h}, true);
        ImGui::PopID();
        ImDrawList *dl = ImGui::GetWindowDrawList();
        if (f.hover > 0.0f)
            dl->AddRectFilled(f.lo, f.hi, fade(kHover, f.hover), px(7));
        const float cy = middle(f).y;
        if (checked)
            bold(dl, text, f.lo.x + px(10), cy, kText);
        else
            label(dl, text, f.lo.x + px(10), cy, mix(kSoft, kText, f.hover));
        if (checked && icons())
            glyph(dl, icon::Check, {f.hi.x - px(16), cy}, kAccent, px(15));
        else if (shortcut)
            note(dl, shortcut, f.hi.x - px(10) - noteWidth(shortcut, px(kTiny)), cy, kFaint, px(kTiny));
        if (f.hit)
            ImGui::CloseCurrentPopup();
        return f.hit;
    }

    void menuLabel(const char *text)
    {
        const ImVec2 at = ImGui::GetCursorScreenPos();
        ImGui::Dummy({menuWidth, px(24)});
        label(ImGui::GetWindowDrawList(), text, at.x + px(10), at.y + px(13), kFaint, px(kTiny));
    }

    void menuSeparator()
    {
        const ImVec2 at = ImGui::GetCursorScreenPos();
        ImGui::Dummy({menuWidth, px(7)});
        ImGui::GetWindowDrawList()->AddLine({at.x + px(6), at.y + px(3)}, {at.x + menuWidth - px(6), at.y + px(3)}, kLine);
    }

    bool search(const char *id, char *text, size_t size, float width, const char *hint)
    {
        const ImVec2 lo = ImGui::GetCursorScreenPos(), hi{lo.x + width, lo.y + buttonHeight()};
        const float cy = (lo.y + hi.y) * 0.5f;
        ImDrawList *dl = ImGui::GetWindowDrawList();
        const bool over = ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(lo, hi);
        dl->AddRectFilled(lo, hi, kRaised, px(kRound));
        glyph(dl, icon::Search, {lo.x + px(17), cy}, kDim, px(16));
        const float left = px(32), right = text[0] ? px(30) : px(10);
        if (over && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && ImGui::GetIO().MousePos.x < hi.x - right)
            ImGui::SetKeyboardFocusHere();
        const float font = ImGui::GetFontSize();
        ImGui::SetCursorScreenPos({lo.x + left, std::floor(cy - capMiddle(ImGui::GetFont(), font) + 0.5f)});
        ImGui::SetNextItemWidth(width - left - right);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0, 0));
        bool changed = ImGui::InputText(id, text, size);
        ImGui::PopStyleVar();
        if (!text[0])
            label(dl, hint, lo.x + left, cy, kDim);
        if (text[0])
        {
            ImGui::SetCursorScreenPos({hi.x - px(27), lo.y + px(3)});
            ImGui::PushID(id);
            const Face f = face("##clear", {px(24), px(24)}, true);
            ImGui::PopID();
            if (f.hover > 0.0f)
                dl->AddRectFilled(f.lo, f.hi, fade(kHover, f.hover), px(6));
            if (icons())
                glyph(dl, icon::Close, middle(f), kDim, px(13));
            if (f.hit)
            {
                text[0] = 0;
                ImGui::ClearActiveID();
                changed = true;
            }
        }
        ImGui::SetCursorScreenPos(lo);
        ImGui::Dummy({width, hi.y - lo.y});
        return changed;
    }

    void progress(float fraction, ImVec2 size, const char *text)
    {
        ImGui::Dummy(size);
        const ImVec2 lo = ImGui::GetItemRectMin(), hi = ImGui::GetItemRectMax();
        ImDrawList *dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(lo, hi, kRaised, px(kRound));
        const float x = std::floor(lo.x + (hi.x - lo.x) * std::clamp(fraction, 0.0f, 1.0f));
        const float tx = (lo.x + hi.x - textWidth(text)) * 0.5f, cy = (lo.y + hi.y) * 0.5f;
        dl->PushClipRect(lo, {x, hi.y}, true);
        dl->AddRectFilled(lo, hi, kAccent, px(kRound));
        label(dl, text, tx, cy, kInk);
        dl->PopClipRect();
        dl->PushClipRect({x, lo.y}, hi, true);
        label(dl, text, tx, cy, kText);
        dl->PopClipRect();
    }
}
