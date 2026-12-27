#pragma once

#include <cmath>

#include "Camera/Motion/Animation.hpp"
#include "Camera/Motion/Shake.hpp"
#include "Core/Display.hpp"
#include "Core/Platform.hpp"
#include "Math/FastMath.hpp"
#include "Math/Quaternion.hpp"
#include "Math/Vector.hpp"

namespace pip3D
{
    struct CameraBasis
    {
        Vector3 rowX;
        Vector3 rowY;
        Vector3 rowZ;
    };

    namespace detail
    {
        struct CameraAccess;
    }

    struct Camera
    {
        Vector3 eye;
        Vector3 target;
        Vector3 up;

        float fovY = 60.0f;
        float zNear = 0.1f;
        float zFar = 100.0f;

        static constexpr float kPitchLimit = 1.5533f;
        static constexpr float kPitchLimitDeg = kPitchLimit * kRadToDeg;

        Camera(const Vector3 &pos = Vector3(0, 0, -5),
               const Vector3 &tgt = Vector3(0, 0, 0),
               const Vector3 &upVec = Vector3(0, 1, 0))
            : eye(pos), target(tgt), up(upVec)
        {
            up.normalize();
        }

        PIP3D_FORCE_INLINE const Vector3 &forward() const
        {
            if (mem.flags & kBasisStale)
                rebuild();
            return mem.fwd;
        }
        PIP3D_FORCE_INLINE const Vector3 &right() const
        {
            if (mem.flags & kBasisStale)
                rebuild();
            return mem.side;
        }

        PIP3D_FORCE_INLINE float yaw() const
        {
            needAngles();
            return yaw_ * kRadToDeg;
        }
        PIP3D_FORCE_INLINE float pitch() const
        {
            needAngles();
            return pitch_ * kRadToDeg;
        }

        void place(const Vector3 &pos, float yawDeg, float pitchDeg)
        {
            target += pos - eye;
            eye = pos;
            aimAngles(yawDeg * kDegToRad, pitchDeg * kDegToRad);
        }

        void setPose(const Vector3 &pos, const Vector3 &tgt,
                     const Vector3 &upVec = Vector3(0.0f, 1.0f, 0.0f))
        {
            eye = pos;
            target = tgt;
            up = upVec;
            up.normalize();
            dirtyAim();
        }

        PIP3D_FORCE_INLINE void lookAt(const Vector3 &point)
        {
            target = point;
            dirtyAim();
        }

        PIP3D_FORCE_INLINE void lookAt(const Vector3 &point, const Vector3 &upVec)
        {
            target = point;
            up = upVec;
            up.normalize();
            dirtyAim();
        }

        PIP3D_FORCE_INLINE void rotate(float yawDeg, float pitchDeg)
        {
            needAngles();
            aimAngles(yaw_ + yawDeg * kDegToRad, pitch_ + pitchDeg * kDegToRad);
        }

        PIP3D_FORCE_INLINE void setOrientation(float yawDeg, float pitchDeg)
        {
            aimAngles(yawDeg * kDegToRad, pitchDeg * kDegToRad);
        }

        void orbit(const Vector3 &pivot, float distance, float azimuthDeg, float elevationDeg)
        {
            float se, ce, sa, ca;
            fastSinCos(elevationDeg * kDegToRad, se, ce);
            fastSinCos(azimuthDeg * kDegToRad, sa, ca);
            const float flat = distance * ce;
            eye = Vector3(pivot.x + flat * ca, pivot.y + distance * se, pivot.z + flat * sa);
            target = pivot;
            dirtyAim();
        }

        PIP3D_FORCE_INLINE void move(float fwd, float side, float lift)
        {
            if (fwd == 0.0f && side == 0.0f && lift == 0.0f)
                return;
            const Vector3 d = forward() * fwd + right() * side + up * lift;
            eye += d;
            target += d;
            dirtyView();
        }

        PIP3D_FORCE_INLINE void moveFlat(float fwd, float side, float lift = 0.0f)
        {
            if (fwd == 0.0f && side == 0.0f && lift == 0.0f)
                return;
            needAngles();
            float sy, cy;
            fastSinCos(yaw_, sy, cy);
            const Vector3 d(sy * fwd - cy * side, lift, cy * fwd + sy * side);
            eye += d;
            target += d;
            dirtyView();
        }

        PIP3D_FORCE_INLINE void moveWorld(float dx, float dy, float dz)
        {
            const Vector3 d(dx, dy, dz);
            eye += d;
            target += d;
            dirtyView();
        }

        PIP3D_FORCE_INLINE void setFrustum(float fovDeg = 60.0f, float n = 0.1f, float f = 100.0f)
        {
            fovY = clamp(fovDeg, 1.0f, 179.0f);
            zNear = maxf(0.001f, n);
            zFar = maxf(zNear + 0.1f, f);
            dirtyProj();
        }

        PIP3D_FORCE_INLINE void setFov(float fovDeg)
        {
            fovY = clamp(fovDeg, 1.0f, 179.0f);
            dirtyProj();
        }

        PIP3D_FORCE_INLINE void animateShot(const Vector3 &pos, const Vector3 &tgt, float fovDeg,
                                            float dur = 1.0f, CameraAnimationType ease = SMOOTH)
        {
            anim.begin(eye, target, up, fovY, pos, tgt, up, fovDeg, dur, ease);
        }

        PIP3D_FORCE_INLINE void animateTo(const Vector3 &pos, const Vector3 &tgt,
                                          float dur = 1.0f, CameraAnimationType ease = SMOOTH)
        {
            animateShot(pos, tgt, fovY, dur, ease);
        }

        PIP3D_FORCE_INLINE void animatePos(const Vector3 &pos, float dur = 1.0f)
        {
            animateTo(pos, target + (pos - eye), dur);
        }

        PIP3D_FORCE_INLINE void animateTarget(const Vector3 &tgt, float dur = 1.0f)
        {
            animateTo(eye, tgt, dur);
        }

        PIP3D_FORCE_INLINE void animateFov(float fovDeg, float dur = 1.0f, CameraAnimationType ease = SMOOTH)
        {
            animateShot(eye, target, fovDeg, dur, ease);
        }

        void updateAnim(float dt)
        {
            shaker.update(dt);
            if (shaker.trauma > 0.0f)
                mem.flags |= kView | kViewProj | kBasisStale;

            if (!anim.live)
                return;

            const float k = anim.tick(dt);

            if (anim.movesPos | anim.movesTgt)
            {
                if (anim.movesPos)
                    eye = anim.startPos + anim.deltaPos * k;
                if (anim.movesTgt)
                    target = anim.startTgt + anim.deltaTgt * k;
                if (anim.movesUp)
                {
                    up = anim.startUp + anim.deltaUp * k;
                    up.normalize();
                }
                dirtyView();
                if (anim.fixAngles)
                    mem.flags |= kAnglesStale;
            }

            if (anim.touchFov)
            {
                fovY = anim.startFov + anim.deltaFov * k;
                dirtyProj();
            }
        }

        void stopAnim()
        {
            if (!anim.live)
                return;
            anim.stop();
            mem.flags |= kAnglesStale;
        }
        PIP3D_FORCE_INLINE bool isAnimating() const { return anim.live; }
        PIP3D_FORCE_INLINE float animProgress() const { return anim.progress(); }

        PIP3D_FORCE_INLINE void shake(float amount) { shaker.addTrauma(amount); }
        PIP3D_FORCE_INLINE void shakeExplosion() { shaker.addTrauma(1.00f); }
        PIP3D_FORCE_INLINE void shakeDamage() { shaker.addTrauma(0.55f); }
        PIP3D_FORCE_INLINE void shakeLanding() { shaker.addTrauma(0.35f); }
        PIP3D_FORCE_INLINE void shakeStep() { shaker.addTrauma(0.12f); }
        PIP3D_FORCE_INLINE void clearShake() { shaker.clear(); }
        PIP3D_FORCE_INLINE bool isShaking() const { return shaker.isActive(); }

        PIP3D_FORCE_INLINE void markDirty() { mem.flags = kAll; }

        bool pickRay(float screenX, float screenY, const Viewport &viewport,
                     Vector3 &outOrigin, Vector3 &outDir) const
        {
            const float halfW = static_cast<float>(viewport.width) * 0.5f;
            const float halfH = static_cast<float>(viewport.height) * 0.5f;
            if (unlikely(halfW <= 0.0f || halfH <= 0.0f))
                return false;

            const float ndcX = (screenX - (static_cast<float>(viewport.x) + halfW)) / halfW;
            const float ndcY = -((screenY - (static_cast<float>(viewport.y) + halfH)) / halfH);

            float sinHalf, cosHalf;
            fastSinCos(fovY * 0.5f * kDegToRad, sinHalf, cosHalf);
            const float tanV = (absf(cosHalf) > 1e-6f) ? sinHalf * fastReciprocal(cosHalf) : 1e6f;
            const float tanH = tanV * (static_cast<float>(viewport.width) *
                                       fastReciprocal(static_cast<float>(viewport.height)));

            Vector3 dir = forward() + right() * (ndcX * tanH) + up * (ndcY * tanV);
            dir.normalize();
            outOrigin = eye;
            outDir = dir;
            return true;
        }

    private:
        friend class CameraTimeline;
        friend struct detail::CameraAccess;

        enum : uint8_t
        {
            kView = 0x01,
            kProj = 0x02,
            kViewProj = 0x04,
            kBasisStale = 0x10,
            kAnglesStale = 0x20,
            kAll = kView | kProj | kViewProj | kBasisStale | kAnglesStale
        };

        struct Memo
        {
            uint8_t flags = kAll;
            Vector3 fwd;
            Vector3 side;
            CameraBasis axes;
            Vector3 viewEye;
        };

        mutable Memo mem;
        detail::CameraAnimation anim;
        detail::CameraShake shaker;
        mutable float yaw_ = 0.0f;
        mutable float pitch_ = 0.0f;

        PIP3D_FORCE_INLINE const CameraBasis &viewAxes() const
        {
            if (mem.flags & kBasisStale)
                rebuild();
            return mem.axes;
        }
        PIP3D_FORCE_INLINE const Vector3 &viewEye() const
        {
            if (mem.flags & kBasisStale)
                rebuild();
            return mem.viewEye;
        }

        PIP3D_FORCE_INLINE void dirtyView() { mem.flags |= kView | kViewProj | kBasisStale; }
        PIP3D_FORCE_INLINE void dirtyAim()
        {
            mem.flags |= kView | kViewProj | kBasisStale | kAnglesStale;
        }
        PIP3D_FORCE_INLINE void dirtyProj() { mem.flags |= kProj | kViewProj; }

        void aimAngles(float yawRad, float pitchRad)
        {
            yaw_ = fastWrapCentered(yawRad, kTwoPi);
            pitch_ = clamp(pitchRad, -kPitchLimit, kPitchLimit);
            mem.flags &= static_cast<uint8_t>(~kAnglesStale);

            float sp, cp, sy, cy;
            fastSinCos(pitch_, sp, cp);
            fastSinCos(yaw_, sy, cy);

            const Vector3 d = target - eye;
            const float l2 = d.lengthSquared();
            const float rough = (l2 > 1e-12f) ? l2 * fastInvSqrt(l2) : 1.0f;
            const uint32_t bits = (__builtin_bit_cast(uint32_t, rough) + 0x800u) & ~0xFFFu;
            target = eye + Vector3(sy * cp, sp, cy * cp) * __builtin_bit_cast(float, bits);
            dirtyView();
        }

        PIP3D_FORCE_INLINE void needAngles() const
        {
            if (unlikely(mem.flags & kAnglesStale))
                syncAngles();
        }

        void syncAngles() const
        {
            Vector3 f = target - eye;
            const float l2 = f.lengthSquared();
            if (likely(l2 > 1e-12f))
                f *= fastInvSqrt(l2);
            else
                f = Vector3(0, 0, 1);
            yaw_ = atan2f(f.x, f.z);
            pitch_ = asinf(clamp(f.y, -1.0f, 1.0f));
            mem.flags &= static_cast<uint8_t>(~kAnglesStale);
        }

        PIP3D_FORCE_INLINE static Vector3 sideOf(const Vector3 &f, const Vector3 &upRef)
        {
            Vector3 s = f.cross(upRef);
            float l2 = s.lengthSquared();
            if (unlikely(l2 <= 1e-10f))
            {
                Vector3 alt;
                if (absf(f.x) <= absf(f.y) && absf(f.x) <= absf(f.z))
                    alt = Vector3(1.0f, 0.0f, 0.0f);
                else if (absf(f.y) <= absf(f.z))
                    alt = Vector3(0.0f, 1.0f, 0.0f);
                else
                    alt = Vector3(0.0f, 0.0f, 1.0f);
                s = f.cross(alt);
                l2 = s.lengthSquared();
            }
            if (likely(l2 > 1e-12f))
                s *= fastInvSqrt(l2);
            return s;
        }

        void rebuild() const
        {
            Vector3 f = target - eye;
            const float l2 = f.lengthSquared();
            if (likely(l2 > 1e-12f))
                f *= fastInvSqrt(l2);
            else
                f = Vector3(0, 0, 1);

            const Vector3 s = sideOf(f, up);
            mem.fwd = f;
            mem.side = s;

            if (shaker.trauma > 0.0f)
            {
                float sPitch, sYaw, sRoll;
                Vector3 shift;
                shaker.getOffsets(sPitch, sYaw, sRoll, shift);

                Vector3 effF = f;
                Vector3 effUp = up;
                if (sPitch != 0.0f || sYaw != 0.0f || sRoll != 0.0f)
                {
                    const Quaternion q = fromEuler(sPitch * kDegToRad, sYaw * kDegToRad, sRoll * kDegToRad);
                    effF = q.rotate(f);
                    effUp = q.rotate(up);
                    const float u2 = effUp.lengthSquared();
                    if (likely(u2 > 1e-12f))
                        effUp *= fastInvSqrt(u2);
                }

                const Vector3 effS = sideOf(effF, effUp);
                mem.axes.rowX = effS;
                mem.axes.rowY = effS.cross(effF);
                mem.axes.rowZ = -effF;
                mem.viewEye = eye + s * shift.x + up * shift.y + f * shift.z;
            }
            else
            {
                mem.axes.rowX = s;
                mem.axes.rowY = s.cross(f);
                mem.axes.rowZ = -f;
                mem.viewEye = eye;
            }

            mem.flags &= ~kBasisStale;
        }
    };

    namespace detail
    {
        struct CameraAccess
        {
            static const CameraBasis &axes(const Camera &c) { return c.viewAxes(); }
            static const Vector3 &eye(const Camera &c) { return c.viewEye(); }
            static bool viewDirty(const Camera &c) { return (c.mem.flags & Camera::kView) != 0; }
            static bool projDirty(const Camera &c) { return (c.mem.flags & Camera::kProj) != 0; }
            static void clearStale(Camera &c) { c.mem.flags &= static_cast<uint8_t>(~(Camera::kView | Camera::kProj | Camera::kViewProj)); }
        };
    }
}
