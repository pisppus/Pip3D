#pragma once

#include <cmath>

#include "Core/Platform.hpp"
#include "Math/FastMath.hpp"
#include "Math/Matrix.hpp"
#include "Math/Vector.hpp"

namespace pip3D
{
    struct Quaternion
    {
        float x, y, z, w;

        constexpr Quaternion() noexcept : x(0.0f), y(0.0f), z(0.0f), w(1.0f) {}
        constexpr Quaternion(float x_, float y_, float z_, float w_) noexcept
            : x(x_), y(y_), z(z_), w(w_) {}

        [[nodiscard]] PIP3D_FORCE_INLINE AffineMatrix toMatrix(Vector3 pos = Vector3()) const noexcept
        {
            const float qx = x + x, qy = y + y, qz = z + z;
            const float xx = x * qx, yy = y * qy, zz = z * qz;
            const float xy = x * qy, xz = x * qz, yz = y * qz;
            const float wx = w * qx, wy = w * qy, wz = w * qz;
            AffineMatrix a;
            a.m[0] = 1.0f - yy - zz;
            a.m[1] = xy + wz;
            a.m[2] = xz - wy;
            a.m[3] = xy - wz;
            a.m[4] = 1.0f - xx - zz;
            a.m[5] = yz + wx;
            a.m[6] = xz + wy;
            a.m[7] = yz - wx;
            a.m[8] = 1.0f - xx - yy;
            a.pos = pos;
            return a;
        }

        PIP3D_FORCE_INLINE constexpr Quaternion conjugate() const noexcept
        {
            return Quaternion(-x, -y, -z, w);
        }

        PIP3D_FORCE_INLINE void normalize() noexcept
        {
            const float lenSq = x * x + y * y + z * z + w * w;
            if (lenSq <= 1e-12f)
            {
                x = 0.0f;
                y = 0.0f;
                z = 0.0f;
                w = 1.0f;
                return;
            }
            const float invLen = fastInvSqrt(lenSq);
            x *= invLen;
            y *= invLen;
            z *= invLen;
            w *= invLen;
        }

        PIP3D_FORCE_INLINE constexpr Vector3 rotate(Vector3 v) const noexcept
        {
            const float tx = y * v.z - z * v.y;
            const float ty = z * v.x - x * v.z;
            const float tz = x * v.y - y * v.x;

            return Vector3(
                v.x + 2.0f * (w * tx + (y * tz - z * ty)),
                v.y + 2.0f * (w * ty + (z * tx - x * tz)),
                v.z + 2.0f * (w * tz + (x * ty - y * tx)));
        }

        PIP3D_FORCE_INLINE constexpr Quaternion
        operator*(const Quaternion &rhs) const noexcept
        {
            return Quaternion(
                w * rhs.x + x * rhs.w + y * rhs.z - z * rhs.y,
                w * rhs.y - x * rhs.z + y * rhs.w + z * rhs.x,
                w * rhs.z + x * rhs.y - y * rhs.x + z * rhs.w,
                w * rhs.w - x * rhs.x - y * rhs.y - z * rhs.z);
        }
    };

    static_assert(sizeof(Quaternion) == 16);
    static_assert(alignof(Quaternion) == 4);

    PIP3D_FORCE_INLINE Quaternion fromAxisAngle(Vector3 axis, float angleRad) noexcept
    {
        const float axisLenSq = axis.lengthSquared();
        if (axisLenSq <= 1e-12f)
            return Quaternion(0.0f, 0.0f, 0.0f, 1.0f);

        float s_half, c_half;
        fastSinCos(angleRad * 0.5f, s_half, c_half);
        const float k = fastInvSqrt(axisLenSq) * s_half;
        return Quaternion(axis.x * k, axis.y * k, axis.z * k, c_half);
    }

    PIP3D_FORCE_INLINE Quaternion fromEuler(float pitchRad, float yawRad, float rollRad) noexcept
    {
        float sx, cx, sy, cy, sz, cz;
        fastSinCosBin(fastRadToBin(pitchRad * 0.5f), sx, cx);
        fastSinCosBin(fastRadToBin(yawRad * 0.5f), sy, cy);
        fastSinCosBin(fastRadToBin(rollRad * 0.5f), sz, cz);

        return Quaternion(
            cy * sx * cz + sy * cx * sz,
            sy * cx * cz - cy * sx * sz,
            cy * cx * sz - sy * sx * cz,
            cy * cx * cz + sy * sx * sz);
    }

    [[nodiscard]] inline Quaternion fromMatrix(const AffineMatrix &a) noexcept
    {
        const float r00 = a.m[0], r10 = a.m[1], r20 = a.m[2];
        const float r01 = a.m[3], r11 = a.m[4], r21 = a.m[5];
        const float r02 = a.m[6], r12 = a.m[7], r22 = a.m[8];
        const float tr = r00 + r11 + r22;
        Quaternion q;
        if (tr > 0.0f)
        {
            const float s = sqrtf(tr + 1.0f) * 2.0f;
            q = Quaternion((r21 - r12) / s, (r02 - r20) / s, (r10 - r01) / s, 0.25f * s);
        }
        else if (r00 > r11 && r00 > r22)
        {
            const float s = sqrtf(1.0f + r00 - r11 - r22) * 2.0f;
            q = Quaternion(0.25f * s, (r01 + r10) / s, (r02 + r20) / s, (r21 - r12) / s);
        }
        else if (r11 > r22)
        {
            const float s = sqrtf(1.0f + r11 - r00 - r22) * 2.0f;
            q = Quaternion((r01 + r10) / s, 0.25f * s, (r12 + r21) / s, (r02 - r20) / s);
        }
        else
        {
            const float s = sqrtf(1.0f + r22 - r00 - r11) * 2.0f;
            q = Quaternion((r02 + r20) / s, (r12 + r21) / s, 0.25f * s, (r10 - r01) / s);
        }
        q.normalize();
        return q;
    }

    [[nodiscard]] PIP3D_FORCE_INLINE Quaternion nlerp(const Quaternion &a, const Quaternion &b, float t) noexcept
    {
        const float k0 = 1.0f - t;
        const float k1 = (a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w) < 0.0f ? -t : t;
        Quaternion q(a.x * k0 + b.x * k1, a.y * k0 + b.y * k1, a.z * k0 + b.z * k1, a.w * k0 + b.w * k1);
        q.normalize();
        return q;
    }
}
