#pragma once

#include <cstdint>

#include "Core/Platform.hpp"
#include "Math/Color.hpp"

namespace pip3D
{
    class Renderer;
    namespace detail
    {
        struct GradeTable
        {
            int16_t k[14];
            int16_t unit[3];
            uint8_t shift[3];
        };

        void buildGrade(GradeTable &out, float saturation, float contrast, float brightness, Color tint, float amount, float exposure) noexcept;
        void gradeBlocks(uint16_t *px, uint32_t blocks, const GradeTable &t, int y) noexcept;
        void gradeBlocksRef(uint16_t *px, uint32_t blocks, const GradeTable &t, int y) noexcept;
        void gainBlocks(uint16_t *px, uint32_t blocks, uint32_t gain, int y) noexcept;
        void gainBlocksRef(uint16_t *px, uint32_t blocks, uint32_t gain, int y) noexcept;
    }

    enum GradeLook : uint8_t
    {
        Neutral,
        Warm,
        Cold,
        Night,
        Sepia
    };

    class ColorGrade
    {
    public:
        void setEnabled(bool on) noexcept { enabled_ = on; }
        bool isEnabled() const noexcept { return enabled_; }

        void setSaturation(float value) noexcept
        {
            saturation_ = clamp(value, 0.0f, 2.0f);
            dirty_ = true;
        }
        float getSaturation() const noexcept { return saturation_; }

        void setContrast(float value) noexcept
        {
            contrast_ = clamp(value, 0.0f, 2.0f);
            dirty_ = true;
        }
        float getContrast() const noexcept { return contrast_; }

        void setBrightness(float value) noexcept
        {
            brightness_ = clamp(value, -1.0f, 1.0f);
            dirty_ = true;
        }
        float getBrightness() const noexcept { return brightness_; }

        void setTint(Color color, float amount = 1.0f) noexcept;
        Color getTint() const noexcept { return tint_; }
        float getTintAmount() const noexcept { return tintAmount_; }

        void reset() noexcept;
        void setLook(GradeLook look) noexcept;

    private:
        friend class Renderer;

        bool active() const noexcept;
        const detail::GradeTable &table(uint32_t exposureGain) noexcept;

        detail::GradeTable table_ = {};
        uint32_t tableGain_ = 256;
        Color tint_ = WHITE;
        float tintAmount_ = 1.0f;
        float saturation_ = 1.0f;
        float contrast_ = 1.0f;
        float brightness_ = 0.0f;
        bool enabled_ = false;
        bool dirty_ = true;
    };
}
