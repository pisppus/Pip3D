#pragma once

#include <cstdint>

#include "Core/Platform.hpp"
#include "Math/Color.hpp"

namespace pip3D
{
    class Renderer;
    namespace detail
    {
        struct VignetteParams
        {
            int16_t alpha;
            int16_t strength;
            int16_t tintR;
            int16_t tintG;
            int16_t tintB;
        };

        struct VignetteJob
        {
            VignetteParams params;
            uint32_t scale;
            int base;
            uint32_t reach;
        };

        void vignetteBlocks(uint16_t *px, int x0, uint32_t blocks, int width, int y, int yb, const VignetteParams &p) noexcept;
        void vignetteBlocksRef(uint16_t *px, int x0, uint32_t blocks, int width, int y, int yb, const VignetteParams &p) noexcept;
        void vignetteClear(int alpha, int yb, uint32_t reach, int width, int &first, int &last) noexcept;
        void vignetteRow(uint16_t *row, int yAbs, const VignetteJob &job) noexcept;
    }

    class Vignette
    {
    public:
        void setEnabled(bool on) noexcept { enabled_ = on; }
        bool isEnabled() const noexcept { return enabled_; }

        void setStrength(float strength) noexcept { strength_ = clamp(strength, 0.0f, 1.0f); }
        float getStrength() const noexcept { return strength_; }

        void setRadius(float radius) noexcept { radius_ = clamp(radius, 0.0f, 0.95f); }
        float getRadius() const noexcept { return radius_; }

        void setColor(Color color) noexcept { color_ = color; }
        Color getColor() const noexcept { return color_; }

    private:
        friend class Renderer;

        bool active() const noexcept { return enabled_ && strength_ > 0.0f; }
        void prepare(detail::VignetteJob &job) const noexcept;

        float strength_ = 0.0f;
        float radius_ = 0.5f;
        Color color_ = BLACK;
        bool enabled_ = false;
    };
}
