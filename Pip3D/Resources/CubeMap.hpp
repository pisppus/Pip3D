#pragma once

#include <cstddef>
#include <cstdint>

#include "Core/Platform.hpp"
#include "Math/FastMath.hpp"
#include "Math/Vector.hpp"

namespace pip3D
{
    struct CubeMap
    {
        const uint16_t *data = nullptr;
        uint8_t shift = 0;
        uint16_t stamp = 0;
        float box[9] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};

        PIP3D_FORCE_INLINE bool hasBox() const noexcept { return box[3] > 0.0f; }
        PIP3D_FORCE_INLINE uint32_t size() const noexcept { return 1u << shift; }
        PIP3D_FORCE_INLINE const uint16_t *face(int i) const noexcept
        {
            return data + (static_cast<size_t>(i) << (shift * 2u));
        }
        PIP3D_FORCE_INLINE bool valid() const noexcept { return data != nullptr && shift >= 2 && shift <= 8; }
    };

    PIP3D_FORCE_INLINE float cubeProject(const float *box, float px, float py, float pz, float &rx, float &ry,
                                         float &rz) noexcept
    {
        float t = 1.0e30f;
        const float q[3] = {px, py, pz};
        const float r[3] = {rx, ry, rz};
        float inv[3];
        fastReciprocal3(rx, ry, rz, inv[0], inv[1], inv[2]);
        for (int a = 0; a < 3; ++a)
        {
            const float ra = r[a];
            if (ra > 1.0e-6f || ra < -1.0e-6f)
            {
                const float ta = (box[a] + (ra > 0.0f ? box[3 + a] : -box[3 + a]) - q[a]) * inv[a];
                if (ta > 0.0f && ta < t)
                    t = ta;
            }
        }
        if (t < 1.0e29f)
        {
            rx = px + rx * t - box[6];
            ry = py + ry * t - box[7];
            rz = pz + rz * t - box[8];
        }
        return t;
    }

    struct CubeHit
    {
        int face;
        float s, t;
    };

    PIP3D_FORCE_INLINE CubeHit cubeLookup(float x, float y, float z) noexcept
    {
        const float ax = absf(x);
        const float ay = absf(y);
        const float az = absf(z);
        CubeHit h;
        float major, sc, tc;
        if (ax >= ay && ax >= az)
        {
            h.face = x > 0.0f ? 0 : 1;
            major = ax;
            sc = x > 0.0f ? -z : z;
            tc = -y;
        }
        else if (ay >= az)
        {
            h.face = y > 0.0f ? 2 : 3;
            major = ay;
            sc = x;
            tc = y > 0.0f ? z : -z;
        }
        else
        {
            h.face = z > 0.0f ? 4 : 5;
            major = az;
            sc = z > 0.0f ? x : -x;
            tc = -y;
        }
        const float k = 0.5f * fastReciprocal(major > 1e-20f ? major : 1e-20f);
        h.s = sc * k + 0.5f;
        h.t = tc * k + 0.5f;
        return h;
    }

    PIP3D_FORCE_INLINE Vector3 cubeDirection(int face, float s, float t) noexcept
    {
        const float sc = 2.0f * s - 1.0f;
        const float tc = 2.0f * t - 1.0f;
        switch (face)
        {
        case 0:
            return Vector3(1.0f, -tc, -sc);
        case 1:
            return Vector3(-1.0f, -tc, sc);
        case 2:
            return Vector3(sc, 1.0f, tc);
        case 3:
            return Vector3(sc, -1.0f, -tc);
        case 4:
            return Vector3(sc, -tc, 1.0f);
        default:
            return Vector3(-sc, -tc, -1.0f);
        }
    }
}
