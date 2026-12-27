#pragma once

#include <cstdint>

#include "Camera/Camera.hpp"
#include "Rendering/Frame/Projection.hpp"
#include "Core/Platform.hpp"
#include "Core/Display.hpp"
#include "Math/FastMath.hpp"
#include "Math/Vector.hpp"
#include "Rendering/Simd/Mesh/Project.hpp"

namespace pip3D::detail::mesh
{
    using Simd::ProjectK;

    inline constexpr uint32_t kBehind = 1u << 0;
    inline constexpr uint32_t kLeft = 1u << 1;
    inline constexpr uint32_t kRight = 1u << 2;
    inline constexpr uint32_t kAbove = 1u << 3;
    inline constexpr uint32_t kBelow = 1u << 4;
    inline constexpr uint32_t kBroken = 1u << 5;
    inline constexpr uint32_t kOutside = kLeft | kRight | kAbove | kBelow;
    inline constexpr unsigned kBandShift = 8;

    inline constexpr uint32_t kBandMul = ((1u << 20) + SCREEN_BAND_HEIGHT - 1u) / SCREEN_BAND_HEIGHT;
    consteval bool bandMulExact()
    {
        for (uint32_t y = 0; y < SURFACE_HEIGHT; ++y)
            if (((y * kBandMul) >> 20) != y / SCREEN_BAND_HEIGHT)
                return false;
        return true;
    }
    static_assert(bandMulExact(), "band multiplier must match division for every screen row");

    PIP3D_FORCE_INLINE ProjectK projectK(const ChunkProjector &p, float winL, float winR, float nearZ) noexcept
    {
        const float is = 1.0f / p.wScale;
        ProjectK k;
        k.kx0 = (p.ax + p.centerX * p.wx) * is;
        k.kx1 = (p.ay + p.centerX * p.wy) * is;
        k.kx2 = (p.az + p.centerX * p.wz) * is;
        k.kxt = (p.atx + p.centerX * p.wtx) * is;
        k.ky0 = (p.bx + p.centerY * p.wx) * is;
        k.ky1 = (p.by + p.centerY * p.wy) * is;
        k.ky2 = (p.bz + p.centerY * p.wz) * is;
        k.kyt = (p.bty + p.centerY * p.wtx) * is;
        k.kw0 = p.wx * is;
        k.kw1 = p.wy * is;
        k.kw2 = p.wz * is;
        k.kwt = p.wtx * is;
        k.nearM1 = __builtin_bit_cast(uint32_t, nearZ) - 1u;
        k.left = static_cast<int32_t>(winL);
        k.rightM1 = static_cast<int32_t>(winR) - 1;
        k.heightM1 = static_cast<int32_t>(SURFACE_HEIGHT) - 1;
        k.bandMul = kBandMul;
        return k;
    }

    template <typename Rec>
    PIP3D_FORCE_INLINE void projectScalar(const ProjectK &k, const Rec *__restrict__ r, uint32_t count,
                                          float *__restrict__ out, uint16_t *__restrict__ code) noexcept
    {
        for (uint32_t i = 0; i < count; ++i, r += 3, out += 3)
        {
            const float qx = static_cast<float>(r[0]), qy = static_cast<float>(r[1]), qz = static_cast<float>(r[2]);
            float x = k.kxt, y = k.kyt, w = k.kwt;
            x += k.kx0 * qx;
            y += k.ky0 * qx;
            w += k.kw0 * qx;
            x += k.kx1 * qy;
            y += k.ky1 * qy;
            w += k.kw1 * qy;
            x += k.kx2 * qz;
            y += k.ky2 * qz;
            w += k.kw2 * qz;
            const float z = fastReciprocal(w);
            x *= z;
            y *= z;
            out[0] = x;
            out[1] = y;
            out[2] = z;

            uint32_t c = (__builtin_bit_cast(uint32_t, z) - 1u) > k.nearM1 ? kBehind : 0u;
            const int32_t ix = static_cast<int32_t>(x), iy = static_cast<int32_t>(y);
            c |= ix < k.left ? kLeft : 0u;
            c |= k.rightM1 < ix ? kRight : 0u;
            c |= iy < 0 ? kAbove : 0u;
            c |= k.heightM1 < iy ? kBelow : 0u;
            const uint32_t ax = ix < 0 ? 0u - static_cast<uint32_t>(ix) : static_cast<uint32_t>(ix);
            const uint32_t ay = iy < 0 ? 0u - static_cast<uint32_t>(iy) : static_cast<uint32_t>(iy);
            c |= ((ax | ay) >> 30) ? kBroken : 0u;
            int32_t row = iy > 0 ? iy : 0;
            row = row < k.heightM1 ? row : k.heightM1;
            c |= ((static_cast<uint32_t>(row) * k.bandMul) >> 20) << kBandShift;
            code[i] = static_cast<uint16_t>(c);
        }
    }

    PIP3D_FORCE_INLINE void projectRecords(const ProjectK &k, const uint8_t *rec, uint32_t recSize, uint32_t count,
                                           Vector3 *out, uint16_t *code) noexcept
    {
        static_assert(sizeof(Vector3) == 3 * sizeof(float));
        float *o = &out[0].x;
        const uint16_t *rec16 = reinterpret_cast<const uint16_t *>(PIP3D_ASSUME_ALIGNED(rec, 2));
#if PIP3D_SIMD
        if (recSize == 3)
            Simd::project(k, rec, count, o, code);
        else
            Simd::project(k, rec16, count, o, code);
#else
        if (recSize == 3)
            projectScalar(k, rec, count, o, code);
        else
            projectScalar(k, rec16, count, o, code);
#endif
    }
}
