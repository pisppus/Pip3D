#pragma once

#include "Core/Platform.hpp"
#include "Math/FastMath.hpp"

namespace pip3D
{
    struct Vector3
    {
        float x, y, z;

        constexpr Vector3() noexcept : x(0.0f), y(0.0f), z(0.0f) {}
        constexpr Vector3(float x_, float y_, float z_) noexcept : x(x_), y(y_), z(z_) {}

        PIP3D_FORCE_INLINE constexpr Vector3 operator-() const noexcept
        {
            return Vector3(-x, -y, -z);
        }

        PIP3D_FORCE_INLINE constexpr Vector3 operator+(Vector3 v) const noexcept
        {
            return Vector3(x + v.x, y + v.y, z + v.z);
        }

        PIP3D_FORCE_INLINE constexpr Vector3 operator-(Vector3 v) const noexcept
        {
            return Vector3(x - v.x, y - v.y, z - v.z);
        }

        PIP3D_FORCE_INLINE constexpr Vector3 operator*(float s) const noexcept
        {
            return Vector3(x * s, y * s, z * s);
        }

        PIP3D_FORCE_INLINE friend constexpr Vector3 operator*(float s, Vector3 v) noexcept
        {
            return Vector3(v.x * s, v.y * s, v.z * s);
        }

        PIP3D_FORCE_INLINE Vector3 operator/(float s) const noexcept
        {
            return *this * fastReciprocal(s);
        }

        PIP3D_FORCE_INLINE Vector3 &operator+=(Vector3 v) noexcept
        {
            x += v.x;
            y += v.y;
            z += v.z;
            return *this;
        }

        PIP3D_FORCE_INLINE Vector3 &operator-=(Vector3 v) noexcept
        {
            x -= v.x;
            y -= v.y;
            z -= v.z;
            return *this;
        }

        PIP3D_FORCE_INLINE Vector3 &operator*=(float s) noexcept
        {
            x *= s;
            y *= s;
            z *= s;
            return *this;
        }

        PIP3D_FORCE_INLINE Vector3 &operator/=(float s) noexcept
        {
            return *this *= fastReciprocal(s);
        }

        PIP3D_FORCE_INLINE void normalize() noexcept
        {
            const float lenSq = x * x + y * y + z * z;
            if (lenSq <= 1e-12f)
            {
                x = 0.0f;
                y = 0.0f;
                z = 0.0f;
                return;
            }
            const float invLen = fastInvSqrt(lenSq);
            x *= invLen;
            y *= invLen;
            z *= invLen;
        }

        PIP3D_FORCE_INLINE float length() const noexcept
        {
            const float lenSq = x * x + y * y + z * z;
            return lenSq <= 1e-12f ? 0.0f : lenSq * fastInvSqrt(lenSq);
        }

        PIP3D_FORCE_INLINE constexpr float lengthSquared() const noexcept
        {
            return x * x + y * y + z * z;
        }

        PIP3D_FORCE_INLINE float distance(Vector3 v) const noexcept
        {
            return (*this - v).length();
        }

        PIP3D_FORCE_INLINE constexpr float distanceSquared(Vector3 v) const noexcept
        {
            const float dx = x - v.x, dy = y - v.y, dz = z - v.z;
            return dx * dx + dy * dy + dz * dz;
        }

        PIP3D_FORCE_INLINE constexpr float dot(Vector3 v) const noexcept
        {
            return x * v.x + y * v.y + z * v.z;
        }

        PIP3D_FORCE_INLINE constexpr Vector3 cross(Vector3 v) const noexcept
        {
            return Vector3(
                y * v.z - z * v.y,
                z * v.x - x * v.z,
                x * v.y - y * v.x);
        }
    };

    static_assert(sizeof(Vector3) == 12);
    static_assert(alignof(Vector3) == 4);

    PIP3D_FORCE_INLINE constexpr Vector3 lerp(Vector3 a, Vector3 b, float t) noexcept
    {
        return a + (b - a) * t;
    }
}
