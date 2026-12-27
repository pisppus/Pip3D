#pragma once

#include "Core/Platform.hpp"
#include "Math/Vector.hpp"

namespace pip3D
{
    struct AffineMatrix
    {
        float m[9];
        Vector3 pos;

        PIP3D_FORCE_INLINE constexpr AffineMatrix() noexcept
            : m{1.0f, 0.0f, 0.0f,
                0.0f, 1.0f, 0.0f,
                0.0f, 0.0f, 1.0f},
              pos(0.0f, 0.0f, 0.0f) {}

        PIP3D_FORCE_INLINE constexpr void reset() noexcept
        {
            *this = AffineMatrix{};
        }

        PIP3D_FORCE_INLINE AffineMatrix operator*(const AffineMatrix &b) const noexcept
        {
            AffineMatrix r;

            r.m[0] = m[0] * b.m[0] + m[3] * b.m[1] + m[6] * b.m[2];
            r.m[1] = m[1] * b.m[0] + m[4] * b.m[1] + m[7] * b.m[2];
            r.m[2] = m[2] * b.m[0] + m[5] * b.m[1] + m[8] * b.m[2];

            r.m[3] = m[0] * b.m[3] + m[3] * b.m[4] + m[6] * b.m[5];
            r.m[4] = m[1] * b.m[3] + m[4] * b.m[4] + m[7] * b.m[5];
            r.m[5] = m[2] * b.m[3] + m[5] * b.m[4] + m[8] * b.m[5];

            r.m[6] = m[0] * b.m[6] + m[3] * b.m[7] + m[6] * b.m[8];
            r.m[7] = m[1] * b.m[6] + m[4] * b.m[7] + m[7] * b.m[8];
            r.m[8] = m[2] * b.m[6] + m[5] * b.m[7] + m[8] * b.m[8];

            r.pos.x = m[0] * b.pos.x + m[3] * b.pos.y + m[6] * b.pos.z + pos.x;
            r.pos.y = m[1] * b.pos.x + m[4] * b.pos.y + m[7] * b.pos.z + pos.y;
            r.pos.z = m[2] * b.pos.x + m[5] * b.pos.y + m[8] * b.pos.z + pos.z;

            return r;
        }

        PIP3D_FORCE_INLINE constexpr Vector3 transformPoint(Vector3 v) const noexcept
        {
            return Vector3(
                m[0] * v.x + m[3] * v.y + m[6] * v.z + pos.x,
                m[1] * v.x + m[4] * v.y + m[7] * v.z + pos.y,
                m[2] * v.x + m[5] * v.y + m[8] * v.z + pos.z);
        }

        PIP3D_FORCE_INLINE constexpr Vector3 transformDir(Vector3 v) const noexcept
        {
            return Vector3(
                m[0] * v.x + m[3] * v.y + m[6] * v.z,
                m[1] * v.x + m[4] * v.y + m[7] * v.z,
                m[2] * v.x + m[5] * v.y + m[8] * v.z);
        }
    };

    static_assert(sizeof(AffineMatrix) == 48);
    static_assert(alignof(AffineMatrix) == 4);

    class NormalMatrix
    {
    public:
        PIP3D_FORCE_INLINE explicit NormalMatrix(const AffineMatrix &m) noexcept
        {
            const float c0 = m.m[0], c1 = m.m[3], c2 = m.m[6];
            const float c3 = m.m[1], c4 = m.m[4], c5 = m.m[7];
            const float c6 = m.m[2], c7 = m.m[5], c8 = m.m[8];

            k[0] = c4 * c8 - c5 * c7;
            k[1] = c5 * c6 - c3 * c8;
            k[2] = c3 * c7 - c4 * c6;
            k[3] = c2 * c7 - c1 * c8;
            k[4] = c0 * c8 - c2 * c6;
            k[5] = c1 * c6 - c0 * c7;
            k[6] = c1 * c5 - c2 * c4;
            k[7] = c2 * c3 - c0 * c5;
            k[8] = c0 * c4 - c1 * c3;
        }

        [[nodiscard]] PIP3D_FORCE_INLINE Vector3 transformRaw(Vector3 n) const noexcept
        {
            return Vector3(
                k[0] * n.x + k[1] * n.y + k[2] * n.z,
                k[3] * n.x + k[4] * n.y + k[5] * n.z,
                k[6] * n.x + k[7] * n.y + k[8] * n.z);
        }

        [[nodiscard]] PIP3D_FORCE_INLINE Vector3 transform(Vector3 n) const noexcept
        {
            Vector3 result = transformRaw(n);
            result.normalize();
            return result;
        }

    private:
        float k[9];
    };
    static_assert(sizeof(NormalMatrix) == 36, "NormalMatrix must be 36 bytes");
    static_assert(alignof(NormalMatrix) == 4, "NormalMatrix must be 4-byte aligned");
}
