#pragma once

#include <cstdint>

#include "Math/Color.hpp"

namespace pip3D
{
    class Renderer;
    class TimeOfDay
    {
    public:
        void begin(Renderer &r, float hour = 12.0f, float dayLengthSeconds = 120.0f);
        void update(float dt);

        void setTime(float hours);
        float getTime() const { return static_cast<float>(phase_) * (1.0f / kPhasePerHour); }
        void setDayLength(float seconds) { rate_ = seconds > 0.0f ? 4294967296.0f / seconds : 0.0f; }
        float getDaylight() const;

    private:
        static constexpr float kPhasePerHour = 4294967296.0f / 24.0f;

        void apply(bool force);

        Renderer *renderer_ = nullptr;
        uint32_t phase_ = 0;
        float rate_ = 0.0f;

        uint32_t pushedPhase_ = 0;
        uint16_t pushedColor_ = 0;
        int pushedLight_ = -1;
        int pushedAmbient_ = -1;
        int pushedExposure_ = -1;
    };
}
