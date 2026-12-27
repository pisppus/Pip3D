#pragma once

#include "Core/Platform.hpp"
#include "Math/Vector.hpp"

namespace pip3D
{
    struct FrustumPlane
    {
        Vector3 n;
        float d;

        FrustumPlane() : n(0.0f, 1.0f, 0.0f), d(0.0f) {}

        PIP3D_FORCE_INLINE float distanceToPoint(const Vector3 &p) const
        {
            return n.x * p.x + n.y * p.y + n.z * p.z + d;
        }
    };

    struct Frustum
    {
        enum
        {
            PLANE_LEFT = 0,
            PLANE_RIGHT = 1,
            PLANE_TOP = 2,
            PLANE_BOTTOM = 3,
            PLANE_NEAR = 4,
            PLANE_FAR = 5
        };

        PIP3D_FORCE_INLINE bool testSphere(const Vector3 &center, float radius) const
        {
            if (unlikely(planes[PLANE_LEFT].distanceToPoint(center) < -radius))
                return false;
            if (unlikely(planes[PLANE_RIGHT].distanceToPoint(center) < -radius))
                return false;
            if (unlikely(planes[PLANE_TOP].distanceToPoint(center) < -radius))
                return false;
            if (unlikely(planes[PLANE_BOTTOM].distanceToPoint(center) < -radius))
                return false;
            if (unlikely(planes[PLANE_NEAR].distanceToPoint(center) < -radius))
                return false;
            if (unlikely(planes[PLANE_FAR].distanceToPoint(center) < -radius))
                return false;
            return true;
        }

        PIP3D_FORCE_INLINE bool testAABB(const Vector3 &min, const Vector3 &max) const
        {
            for (int i = 0; i < 6; ++i)
            {
                const FrustumPlane &pl = planes[i];
                const Vector3 p(pl.n.x > 0.0f ? max.x : min.x,
                                pl.n.y > 0.0f ? max.y : min.y,
                                pl.n.z > 0.0f ? max.z : min.z);
                if (unlikely(pl.distanceToPoint(p) < 0.0f))
                    return false;
            }
            return true;
        }

        PIP3D_FORCE_INLINE const FrustumPlane &plane(int i) const { return planes[i]; }
        PIP3D_FORCE_INLINE FrustumPlane &plane(int i) { return planes[i]; }

    private:
        FrustumPlane planes[6];
    };
}
