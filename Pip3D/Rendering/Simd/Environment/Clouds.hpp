#pragma once

#define PIP3D_CR_DST 0
#define PIP3D_CR_TAB 4
#define PIP3D_CR_GROUPS 8
#define PIP3D_CR_KB 12
#define PIP3D_CR_DITH0 16
#define PIP3D_CR_DITH1 20
#define PIP3D_CR_KT 32
#define PIP3D_CR_K16384 48
#define PIP3D_CR_OFF 64
#define PIP3D_CR_MUL 96
#define PIP3D_CR_VT0 128
#define PIP3D_CR_VT1 256

#ifndef __ASSEMBLER__

#include <cstddef>
#include <cstdint>

#include "Core/Platform.hpp"
#include "Math/Dither.hpp"
#include "Math/Color.hpp"

#if PIP3D_SIMD

extern "C"
{
    void pip3d_cloud_row(void *job);
}

namespace pip3D::Simd
{
    struct alignas(16) CloudDither
    {
        uint16_t v[2][4][8];
        constexpr CloudDither() : v{}
        {
            for (int p = 0; p < 2; ++p)
                for (int r = 0; r < 4; ++r)
                    for (int l = 0; l < 8; ++l)
                        v[p][r][l] = static_cast<uint16_t>(kDitherMatrix10[r][(2 * l + p) & 3] << 4);
        }
    };
    inline constexpr CloudDither kCloudDither{};

    struct alignas(16) CloudRow
    {
        uint32_t *dst;
        const uint32_t *tab;
        uint32_t groups;
        const uint16_t *kb;
        const uint16_t *dith[2];
        uint32_t pad[2];
        uint16_t kt[8];
        uint16_t k16384[8];
        int16_t off[8];
        int16_t offStep[8];
        int16_t mul[8];
        int16_t mulStep[8];
        int32_t vt[2][8][4];
    };
    static_assert(offsetof(CloudRow, dst) == PIP3D_CR_DST && offsetof(CloudRow, tab) == PIP3D_CR_TAB &&
                      offsetof(CloudRow, groups) == PIP3D_CR_GROUPS && offsetof(CloudRow, kb) == PIP3D_CR_KB &&
                      offsetof(CloudRow, dith) == PIP3D_CR_DITH0 && offsetof(CloudRow, kt) == PIP3D_CR_KT &&
                      offsetof(CloudRow, k16384) == PIP3D_CR_K16384 && offsetof(CloudRow, off) == PIP3D_CR_OFF &&
                      offsetof(CloudRow, offStep) == PIP3D_CR_OFF + 16 && offsetof(CloudRow, mul) == PIP3D_CR_MUL &&
                      offsetof(CloudRow, mulStep) == PIP3D_CR_MUL + 16 &&
                      offsetof(CloudRow, vt) == PIP3D_CR_VT0 && offsetof(CloudRow, vt[1]) == PIP3D_CR_VT1,
                  "Clouds.S reads CloudRow at these offsets");

    PIP3D_FORCE_INLINE void cloudWalk(int32_t (&vt)[8][4], uint32_t uu, uint32_t vv, uint32_t du, uint32_t dv, const int32_t (&ju)[8],
                                      const int32_t (&jv)[8]) noexcept
    {
        const int32_t u24 = static_cast<int32_t>(uu & 0xFFFFFFu), v24 = static_cast<int32_t>(vv & 0xFFFFFFu);
        const int32_t sdu = static_cast<int32_t>(du), sdv = static_cast<int32_t>(dv);
        for (int l = 0; l < 4; ++l)
        {
            vt[0][l] = u24;
            vt[1][l] = v24;
            vt[2][l] = l * sdu + ju[l];
            vt[3][l] = (l + 4) * sdu + ju[l + 4];
            vt[4][l] = l * sdv + jv[l];
            vt[5][l] = (l + 4) * sdv + jv[l + 4];
            vt[6][l] = 8 * sdu;
            vt[7][l] = 8 * sdv;
        }
    }
}

#endif

#endif
