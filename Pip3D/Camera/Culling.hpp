#pragma once

#include "Camera/Camera.hpp"
#include "Core/Display.hpp"
#include "Core/Platform.hpp"
#include "Math/FastMath.hpp"
#include "Math/Vector.hpp"

namespace pip3D
{
    namespace Culling
    {
        struct CullView
        {
            Vector3 pos = {};
            Vector3 fwd = {};
            Vector3 right = {};
            Vector3 up = {};
            float projScale = 0;
            float slopeX = 0;
            float slopeY = 0;
            float lenX = 1;
            float lenY = 1;
            float zMin = 0.1f;
            float zMax = 100.0f;

            struct SphereHit
            {
                bool visible;
                bool inside;
                float eyeZ;
            };

            void build(const Camera &cam, const Viewport &vp) noexcept
            {
                pos = detail::CameraAccess::eye(cam);
                const CameraBasis &b = detail::CameraAccess::axes(cam);
                right = b.rowX;
                up = b.rowY;
                fwd = Vector3(-b.rowZ.x, -b.rowZ.y, -b.rowZ.z);

                float sinHalf, cosHalf;
                fastSinCos(cam.fovY * 0.5f * kDegToRad, sinHalf, cosHalf);
                slopeY = cosHalf * fastReciprocal(sinHalf);
                const float aspect = static_cast<float>(vp.width) *
                                     fastReciprocal(static_cast<float>(vp.height));
                slopeX = slopeY * fastReciprocal(aspect);
                const float qx = 1.0f + slopeX * slopeX;
                lenX = qx * fastInvSqrt(qx);
                const float qy = 1.0f + slopeY * slopeY;
                lenY = qy * fastInvSqrt(qy);
                projScale = slopeY * (static_cast<float>(vp.height) * 0.5f);
                zMin = cam.zNear;
                zMax = cam.zFar;
            }

            PIP3D_FORCE_INLINE SphereHit testSphere(const Vector3 &center,
                                                    float radius) const noexcept
            {
                const float rx = center.x - pos.x;
                const float ry = center.y - pos.y;
                const float rz = center.z - pos.z;

                const float z = rx * fwd.x + ry * fwd.y + rz * fwd.z;
                if (unlikely(z + radius < zMin) || unlikely(z - radius > zMax))
                    return {false, false, z};

                const float x = rx * right.x + ry * right.y + rz * right.z;
                const float lx = slopeX * x;
                const float limX = radius * lenX;
                if (unlikely(lx - z > limX) || unlikely(-lx - z > limX))
                    return {false, false, z};

                const float y = rx * up.x + ry * up.y + rz * up.z;
                const float ly = slopeY * y;
                const float limY = radius * lenY;
                if (unlikely(ly - z > limY) || unlikely(-ly - z > limY))
                    return {false, false, z};

                const bool inside = (z - radius > zMin) && (z + radius < zMax) &&
                                    (lx + limX < z) && (-lx + limX < z) &&
                                    (ly + limY < z) && (-ly + limY < z);
                return {true, inside, z};
            }

            PIP3D_FORCE_INLINE float eyeZ(const Vector3 &p) const noexcept
            {
                const float dx = p.x - pos.x;
                const float dy = p.y - pos.y;
                const float dz = p.z - pos.z;
                return dx * fwd.x + dy * fwd.y + dz * fwd.z;
            }

            PIP3D_FORCE_INLINE float screenRadius(float radius, float z) const noexcept
            {
                return radius * projScale * fastReciprocal(z);
            }
        };

        PIP3D_FORCE_INLINE float eyeZ(const Vector3 &p, const Vector3 &from,
                                      const Vector3 &dir) noexcept
        {
            const float dx = p.x - from.x;
            const float dy = p.y - from.y;
            const float dz = p.z - from.z;
            return dx * dir.x + dy * dir.y + dz * dir.z;
        }
    }

    using Culling::CullView;
}
