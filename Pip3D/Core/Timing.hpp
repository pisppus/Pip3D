#pragma once

#include <cstdint>

#include <Platform.hpp>
#include "Core/Platform.hpp"

namespace pip3D
{
    PIP3D_FORCE_INLINE uint64_t getSystemMicros()
    {
        return pipcore::GetPlatform()->nowUs();
    }

    inline void sleepMs(uint32_t ms)
    {
        pipcore::GetPlatform()->delayMs(ms);
    }

    class Stopwatch
    {
    public:
        Stopwatch() : startUs(getSystemMicros()) {}

        void reset() { startUs = getSystemMicros(); }

        PIP3D_FORCE_INLINE uint64_t micros() const { return getSystemMicros() - startUs; }
        PIP3D_FORCE_INLINE float seconds() const { return static_cast<float>(micros()) * 1e-6f; }

    private:
        uint64_t startUs;
    };

    class FrameClock
    {
    public:
        PIP3D_FORCE_INLINE float tick()
        {
            const uint64_t now = getSystemMicros();
            if (started)
                lastDt = clamp(static_cast<float>(now - lastUs) * 1e-6f, 0.0f, kMaxDt);
            lastUs = now;
            started = true;
            return lastDt;
        }

        PIP3D_FORCE_INLINE float dt() const { return lastDt; }

        void reset()
        {
            started = false;
            lastDt = 0.0f;
        }

    private:
        static constexpr float kMaxDt = 0.1f;

        uint64_t lastUs = 0;
        float lastDt = 0.0f;
        bool started = false;
    };

    class PerfCounter
    {
    public:
        PerfCounter() = default;

        PIP3D_FORCE_INLINE void beginFrame()
        {
            lastBeginUs = static_cast<uint32_t>(getSystemMicros());
            if (!windowOpen)
            {
                windowStartUs = lastBeginUs;
                windowOpen = true;
            }
        }

        PIP3D_FORCE_INLINE void endFrame()
        {
            const uint32_t now = static_cast<uint32_t>(getSystemMicros());
            frameTimeUs = now - lastBeginUs;
            ++framesInWindow;
            lastBeginUs = now;

            if (now - windowStartUs >= 1000000u)
                updateAverage(now);
        }

        PIP3D_FORCE_INLINE float getFPS() const
        {
            return frameTimeUs ? 1000000.0f / static_cast<float>(frameTimeUs) : 0.0f;
        }

        float getAverageFPS() const { return avgFps ? avgFps : getFPS(); }

        uint32_t getFrameTime() const { return frameTimeUs; }

    private:
        PIP3D_NOINLINE void updateAverage(uint32_t now)
        {
            const float windowFps = static_cast<float>(framesInWindow) *
                                    (1000000.0f / static_cast<float>(now - windowStartUs));

            if (avgFps == 0.0f)
                avgFps = windowFps;
            else
                avgFps += (windowFps - avgFps) * 0.5f;

            windowStartUs = now;
            framesInWindow = 0;
        }

        uint32_t lastBeginUs = 0;
        uint32_t windowStartUs = 0;
        uint32_t frameTimeUs = 0;
        uint32_t framesInWindow = 0;
        bool windowOpen = false;
        float avgFps = 0.0f;
    };
}
