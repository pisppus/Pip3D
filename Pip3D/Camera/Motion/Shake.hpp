#pragma once

#include "Core/Platform.hpp"
#include "Math/FastMath.hpp"
#include "Math/Vector.hpp"

namespace pip3D::detail
{
    struct CameraShake
    {
        float decay = 1.3f;
        float frequency = 25.0f;

        float maxPitch = 12.0f;
        float maxYaw = 12.0f;
        float maxRoll = 8.0f;
        float maxShiftX = 0.8f;
        float maxShiftY = 0.8f;
        float maxShiftZ = 0.5f;

        float trauma = 0.0f;
        float timePhase = 0.0f;

        PIP3D_FORCE_INLINE void addTrauma(float amount)
        {
            trauma += amount;
            if (trauma > 1.0f)
                trauma = 1.0f;
            else if (trauma < 0.0f)
                trauma = 0.0f;
        }

        PIP3D_FORCE_INLINE void clear()
        {
            trauma = 0.0f;
            timePhase = 0.0f;
        }

        PIP3D_FORCE_INLINE void update(float dt)
        {
            if (trauma > 0.0f)
            {
                trauma -= decay * dt;
                if (trauma < 0.0f)
                    trauma = 0.0f;
                timePhase += dt * frequency;
                if (timePhase > 628.318f)
                    timePhase -= 628.318f;
            }
            else
            {
                timePhase = 0.0f;
            }
        }

        PIP3D_FORCE_INLINE bool isActive() const { return trauma > 0.0f; }

        PIP3D_FORCE_INLINE void getOffsets(float &outPitch, float &outYaw,
                                           float &outRoll, Vector3 &outShift) const
        {
            if (trauma <= 0.0f)
            {
                outPitch = outYaw = outRoll = 0.0f;
                outShift.x = outShift.y = outShift.z = 0.0f;
                return;
            }

            const float shakePos = trauma * trauma;
            const float shakeRot = shakePos * fastInvSqrt(trauma);

            const float s1 = fastSin(timePhase);
            const float s2 = fastSin(timePhase * 1.618f);
            const float s3 = fastSin(timePhase * 2.236f);
            const float s4 = fastSin(timePhase * 3.141f);

            outPitch = maxPitch * shakeRot * (s1 * 0.5f + s2 * 0.5f);
            outYaw = maxYaw * shakeRot * (s3 * 0.5f + s4 * 0.5f);
            outRoll = maxRoll * shakeRot * (s1 * 0.3f + s4 * 0.7f);

            outShift.x = maxShiftX * shakePos * s2;
            outShift.y = maxShiftY * shakePos * s3;
            outShift.z = maxShiftZ * shakePos * s1;
        }
    };
}
