#pragma once

#include <cstdint>

namespace pip3D
{
    class Renderer;
    namespace detail
    {
        struct ShiftRun
        {
            uint16_t blocks;
            int16_t bytes;
        };

        void shiftRuns(uint16_t *px, const uint16_t *center, const ShiftRun *runs, uint32_t count) noexcept;
        void shiftRunsRef(uint16_t *px, const uint16_t *center, const ShiftRun *runs, uint32_t count) noexcept;
        void aberrationRows(uint16_t *band, int from, int to, const ShiftRun *runs, uint32_t count) noexcept;
    }

    class Aberration
    {
    public:
        static constexpr float kMaxStrength = 8.0f;

        void setEnabled(bool on) noexcept { enabled_ = on; }
        bool isEnabled() const noexcept { return enabled_; }

        void setStrength(float pixels) noexcept;
        float getStrength() const noexcept { return strength_; }

    private:
        friend class Renderer;

        bool active() const noexcept { return enabled_ && runCount_ != 0; }

        detail::ShiftRun runs_[2 * static_cast<int>(kMaxStrength) + 1];
        uint8_t runCount_ = 0;
        float strength_ = 0.0f;
        bool enabled_ = false;
    };
}
