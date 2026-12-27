#pragma once

#include "Core/Platform.hpp"
#include "Math/FastMath.hpp"
#include "Math/Vector.hpp"

namespace pip3D
{
    enum CameraAnimationType : uint8_t
    {
        LINEAR = 0,
        SMOOTH = 1,
        EASE = 2
    };

    struct Camera;
    class CameraTimeline;

    namespace detail
    {
        class CameraAnimation
        {
        public:
            using Type = CameraAnimationType;

            CameraAnimation() = default;

            PIP3D_FORCE_INLINE void stop() { live = false; }
            PIP3D_FORCE_INLINE bool isActive() const { return live; }
            PIP3D_FORCE_INLINE float progress() const { return eased(type, t); }

        private:
            friend struct ::pip3D::Camera;
            friend class ::pip3D::CameraTimeline;

            PIP3D_FORCE_INLINE void begin(const Vector3 &fromPos, const Vector3 &fromTgt,
                                          const Vector3 &fromUp, float fromFov,
                                          const Vector3 &toPos, const Vector3 &toTgt,
                                          const Vector3 &toUp, float toFov,
                                          float dur, Type ty)
            {
                startPos = fromPos;
                startTgt = fromTgt;
                startUp = fromUp;
                startFov = fromFov;

                deltaPos = toPos - fromPos;
                deltaTgt = toTgt - fromTgt;
                deltaUp = toUp - fromUp;
                deltaFov = toFov - fromFov;

                duration = dur;
                invDuration = (dur > 0.0f) ? fastReciprocal(dur) : 0.0f;
                t = (dur > 0.0f) ? 0.0f : 1.0f;
                type = ty;
                live = 1u;

                movesPos = (deltaPos.lengthSquared() > 0.0f) ? 1 : 0;
                movesTgt = (deltaTgt.lengthSquared() > 0.0f) ? 1 : 0;
                movesUp = (deltaUp.lengthSquared() > 0.0f) ? 1 : 0;
                touchFov = (deltaFov != 0.0f) ? 1 : 0;

                const Vector3 aimShift = deltaTgt - deltaPos;
                fixAngles = (aimShift.lengthSquared() > 1e-8f) ? 1 : 0;
            }

            PIP3D_FORCE_INLINE float tick(float dt)
            {
                t += dt * invDuration;
                if (t >= 1.0f)
                {
                    t = 1.0f;
                    live = 0u;
                }
                return eased(type, t);
            }

            PIP3D_FORCE_INLINE static float eased(Type ty, float raw)
            {
                switch (ty)
                {
                case SMOOTH:
                    return raw * raw * (3.0f - 2.0f * raw);
                case EASE:
                    return (raw < 0.5f) ? (2.0f * raw * raw)
                                        : (1.0f - 2.0f * (1.0f - raw) * (1.0f - raw));
                case LINEAR:
                default:
                    return raw;
                }
            }

            Vector3 startPos, startTgt, startUp;
            Vector3 deltaPos, deltaTgt, deltaUp;
            float startFov = 60.0f;
            float deltaFov = 0.0f;
            float duration = 1.0f;
            float invDuration = 1.0f;
            float t = 0.0f;
            Type type = SMOOTH;

            uint32_t live : 1 = 0;
            uint32_t movesPos : 1 = 0;
            uint32_t movesTgt : 1 = 0;
            uint32_t movesUp : 1 = 0;
            uint32_t touchFov : 1 = 0;
            uint32_t fixAngles : 1 = 0;
        };
    }
}
