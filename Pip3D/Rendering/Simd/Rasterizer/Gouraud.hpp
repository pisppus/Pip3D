#pragma once

#define PIP3D_GJ_STEP_R 16
#define PIP3D_GJ_SC 64
#define PIP3D_GJ_PREP 76
#define PIP3D_GJ_ZBASE 80
#define PIP3D_GJ_BASE 84
#define PIP3D_GJ_ZRAMP 96
#define PIP3D_GJ_CRAMP 128
#define PIP3D_GJ_ZL 176
#define PIP3D_GJ_STEP32 208
#define PIP3D_GJ_ROW 224
#define PIP3D_GJ_STEPY 240
#define PIP3D_GJ_XL 256
#define PIP3D_GJ_XR 260
#define PIP3D_GJ_DXL 264
#define PIP3D_GJ_DXR 268
#define PIP3D_GJ_ROWS 272
#define PIP3D_GJ_XL2 276
#define PIP3D_GJ_XR2 280
#define PIP3D_GJ_DXL2 284
#define PIP3D_GJ_DXR2 288
#define PIP3D_GJ_ROWS2 292
#define PIP3D_GJ_MINX 296
#define PIP3D_GJ_MAXX 300
#define PIP3D_GJ_ZP 304
#define PIP3D_GJ_DELTA 308
#define PIP3D_GJ_ROWBYTES 312
#define PIP3D_GJ_LEFT 316
#define PIP3D_GJ_DITH 320
#define PIP3D_GJ_KC 324
#define PIP3D_GJ_DITH0 328

#ifndef __ASSEMBLER__

#include <cstddef>
#include <cstdint>

#include "Core/Platform.hpp"

namespace pip3D::Simd
{
    struct alignas(16) GouraudTri
    {
        int32_t dz8[4];
        int16_t stepR[8];
        int16_t stepG[8];
        int16_t stepB[8];
        int16_t sc[4];
        int32_t sz;
        int32_t prep;
        int32_t zBase;
        int16_t base[4];
        int16_t padB[2];
        int32_t zRamp[8];
        int16_t cRamp[3][8];
        int32_t zl[8];

        int32_t step[4];
        int32_t row[4];
        int32_t stepY[4];
        int32_t xl, xr, dxl, dxr;
        int32_t rows;
        int32_t xl2, xr2, dxl2, dxr2;
        int32_t rows2;
        int32_t minX, maxX;
        intptr_t zp;
        intptr_t delta;
        int32_t rowBytes;
        const void *left;
        const void *dith;
        const void *kc;
        int32_t dith0;
    };

#if PIP3D_SIMD
    static_assert(offsetof(GouraudTri, stepR) == PIP3D_GJ_STEP_R && offsetof(GouraudTri, sc) == PIP3D_GJ_SC &&
                  offsetof(GouraudTri, zBase) == PIP3D_GJ_ZBASE && offsetof(GouraudTri, prep) == PIP3D_GJ_PREP && offsetof(GouraudTri, base) == PIP3D_GJ_BASE &&
                  offsetof(GouraudTri, zRamp) == PIP3D_GJ_ZRAMP && offsetof(GouraudTri, cRamp) == PIP3D_GJ_CRAMP &&
                  offsetof(GouraudTri, zl) == PIP3D_GJ_ZL && offsetof(GouraudTri, step) == PIP3D_GJ_STEP32 &&
                  offsetof(GouraudTri, row) == PIP3D_GJ_ROW && offsetof(GouraudTri, stepY) == PIP3D_GJ_STEPY);
    static_assert(offsetof(GouraudTri, xl) == PIP3D_GJ_XL && offsetof(GouraudTri, xr) == PIP3D_GJ_XR &&
                  offsetof(GouraudTri, dxl) == PIP3D_GJ_DXL && offsetof(GouraudTri, dxr) == PIP3D_GJ_DXR &&
                  offsetof(GouraudTri, rows) == PIP3D_GJ_ROWS && offsetof(GouraudTri, xl2) == PIP3D_GJ_XL2 &&
                  offsetof(GouraudTri, xr2) == PIP3D_GJ_XR2 && offsetof(GouraudTri, dxl2) == PIP3D_GJ_DXL2 &&
                  offsetof(GouraudTri, dxr2) == PIP3D_GJ_DXR2 && offsetof(GouraudTri, rows2) == PIP3D_GJ_ROWS2 &&
                  offsetof(GouraudTri, minX) == PIP3D_GJ_MINX && offsetof(GouraudTri, maxX) == PIP3D_GJ_MAXX);
    static_assert(offsetof(GouraudTri, zp) == PIP3D_GJ_ZP && offsetof(GouraudTri, delta) == PIP3D_GJ_DELTA &&
                  offsetof(GouraudTri, rowBytes) == PIP3D_GJ_ROWBYTES && offsetof(GouraudTri, left) == PIP3D_GJ_LEFT &&
                  offsetof(GouraudTri, dith) == PIP3D_GJ_DITH && offsetof(GouraudTri, kc) == PIP3D_GJ_KC &&
                  offsetof(GouraudTri, dith0) == PIP3D_GJ_DITH0);
#endif
}

#if PIP3D_SIMD

extern "C" void pip3d_gouraud_tri(void *job);

namespace pip3D::Simd
{
    struct alignas(16) GouraudConst
    {
        int16_t iota[8];
        int16_t capRB[8];
        int16_t mulR[8];
        int16_t maskR[8];
        int16_t capG[8];
        int16_t mulG[8];
        int16_t maskG[8];
        int16_t capB[8];
        int16_t mulB[8];

        constexpr GouraudConst() : iota(), capRB(), mulR(), maskR(), capG(), mulG(), maskG(), capB(), mulB()
        {
            for (int i = 0; i < 8; ++i)
            {
                iota[i] = static_cast<int16_t>(i);
                capRB[i] = 0x1FFF;
                mulR[i] = 2048;
                maskR[i] = static_cast<int16_t>(0xF800);
                capG[i] = 0x3FFF;
                mulG[i] = 32;
                maskG[i] = 0x07E0;
                capB[i] = 0x1FFF;
                mulB[i] = 1;
            }
        }
    };

    static_assert(offsetof(GouraudConst, capRB) == 16, "the kernel walks the constants from capRB");
    inline const GouraudConst gouraudConst PIP3D_FAST_DATA{};

    PIP3D_FORCE_INLINE void gouraudTri(GouraudTri &job) noexcept
    {
        pip3d_gouraud_tri(&job);
    }
}

#endif

#endif
