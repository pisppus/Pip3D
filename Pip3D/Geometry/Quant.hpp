#pragma once

#include <cstdint>

#include "Core/Platform.hpp"
#include "Math/Matrix.hpp"
#include "Math/Vector.hpp"

namespace pip3D
{
    namespace detail
    {
        constexpr float kOctPack = 127.5f;
        constexpr float kOctInvPack = 1.0f / 127.5f;

        PIP3D_FORCE_INLINE float quantRoundF(float v) noexcept
        {
            return v + (v < 0.0f ? -0.5f : 0.5f);
        }

        constexpr uint16_t packNormal(float x, float y, float z) noexcept
        {
            const float l1 = absf(x) + absf(y) + absf(z);
            if (l1 <= 1e-6f)
                return 0;

            const float inv = 1.0f / l1;
            float ox = x * inv;
            float oy = y * inv;

            if (z < 0.0f)
            {
                const float sgnX = ox < 0.0f ? -1.0f : 1.0f;
                const float sgnY = oy < 0.0f ? -1.0f : 1.0f;
                const float ax = absf(ox);
                const float ay = absf(oy);
                ox = (1.0f - ay) * sgnX;
                oy = (1.0f - ax) * sgnY;
            }

            const float fx = ox * detail::kOctPack + detail::kOctPack + 0.5f;
            const float fy = oy * detail::kOctPack + detail::kOctPack + 0.5f;

            const uint32_t px = static_cast<uint32_t>(fx < 0.0f ? 0.0f : (fx > 255.0f ? 255.0f : fx));
            const uint32_t py = static_cast<uint32_t>(fy < 0.0f ? 0.0f : (fy > 255.0f ? 255.0f : fy));

            return static_cast<uint16_t>((px << 8) | py);
        }
    }

    struct PackedNormal
    {
        uint16_t data;

        constexpr PackedNormal() noexcept : data(0) {}
        constexpr explicit PackedNormal(uint16_t raw) noexcept : data(raw) {}
        constexpr explicit PackedNormal(float nx, float ny, float nz) noexcept
            : data(detail::packNormal(nx, ny, nz)) {}
        constexpr explicit PackedNormal(const Vector3 &n) noexcept
            : data(detail::packNormal(n.x, n.y, n.z)) {}

        [[nodiscard]] PIP3D_FORCE_INLINE Vector3 unpack() const noexcept
        {
            float nx, ny, nz;
            decodeOct(data, nx, ny, nz);
            Vector3 v(nx, ny, nz);
            v.normalize();
            return v;
        }

        [[nodiscard]] PIP3D_FORCE_INLINE Vector3 unpack(const NormalMatrix &world) const noexcept
        {
            float nx, ny, nz;
            decodeOct(data, nx, ny, nz);
            Vector3 v = world.transformRaw(Vector3(nx, ny, nz));
            v.normalize();
            return v;
        }

    private:
        PIP3D_FORCE_INLINE static void decodeOct(uint16_t raw,
                                                 float &nx, float &ny, float &nz) noexcept
        {
            nx = static_cast<float>(raw >> 8) * detail::kOctInvPack - 1.0f;
            ny = static_cast<float>(raw & 0xFF) * detail::kOctInvPack - 1.0f;
            nz = 1.0f - absf(nx) - absf(ny);

            if (nz < 0.0f)
            {
                const float sgnX = nx >= 0.0f ? 1.0f : -1.0f;
                const float sgnY = ny >= 0.0f ? 1.0f : -1.0f;
                const float oldX = nx;
                nx = (1.0f - absf(ny)) * sgnX;
                ny = (1.0f - absf(oldX)) * sgnY;
            }
        }
    };
    static_assert(sizeof(PackedNormal) == 2);
    static_assert(alignof(PackedNormal) == 2);
}
