#pragma once

#define WR_X0 0
#define WR_STEP 16
#define WR_W 32
#define WR_H 48
#define WR_A 64
#define WR_D 72
#define WR_BODY 80
#define WR_FOAMC 88
#define WR_SUN 96
#define WR_DITH 104
#define WR_DITHG 112
#define WR_TINT 120
#define WR_DEEP 128
#define WR_MULQ 130
#define WR_FOAM 132
#define WR_MULF 134
#define WR_FK 136
#define WR_GLY 138
#define WR_GV 140
#define WR_GX 142
#define WR_GK 144
#define WR_GI 146
#define WR_KW 148
#define WR_BIAS 150
#define WR_HB 152
#define WR_LIVE 154
#define WR_NW 155
#define WR_KW2 156
#define WR_GXA 160
#define WR_GXB 162
#define WR_KNEE 164
#define WR_KR 166
#define WR_SIZE 176

#define WS_XA 0
#define WS_XB 2
#define WS_DEPTH 4
#define WS_DSTEP 8

#define WATER_NO_GLINT 0x7FFF
#define WATER_SLOTS 7

#ifndef __ASSEMBLER__

#include <cstddef>
#include <cstdint>

#include "Core/Platform.hpp"

namespace pip3D::Simd
{
    struct alignas(16) WaterRow
    {
        int16_t x0[8];
        uint16_t step[8];
        int16_t w[8];
        int16_t h[8];
        int16_t a[4];
        int16_t d[4];
        int16_t body[4];
        int16_t foamc[4];
        int16_t sun[4];
        uint16_t dith[4];
        uint16_t dithg[4];
        uint16_t tint[4];
        int16_t deep;
        uint16_t mulq;
        int16_t foam;
        uint16_t mulf;
        int16_t fk;
        int16_t gly;
        int16_t gv;
        int16_t gx;
        int16_t gk;
        int16_t gi;
        int16_t kw;
        int16_t bias;
        int16_t hb;
        uint8_t live;
        uint8_t waves;
        int16_t kw2;
        uint8_t pad[2];
        int16_t gxa, gxb;
        int16_t knee, kr;
        uint8_t pad2[8];
    };

    struct WaterSpan
    {
        int16_t xa, xb;
        int32_t depth;
        int32_t dstep;
    };
}

#if PIP3D_SIMD

extern "C"
{
    void pip3d_water_span(uint16_t *fb, uint16_t *zb, const pip3D::Simd::WaterRow *row,
                          const pip3D::Simd::WaterSpan *span);
}

namespace pip3D::Simd
{
    static_assert(sizeof(WaterRow) == WR_SIZE && offsetof(WaterRow, sun) == WR_SUN &&
                      offsetof(WaterRow, tint) == WR_TINT && offsetof(WaterRow, deep) == WR_DEEP &&
                      offsetof(WaterRow, gi) == WR_GI && offsetof(WaterRow, hb) == WR_HB &&
                      offsetof(WaterRow, live) == WR_LIVE && offsetof(WaterRow, waves) == WR_NW &&
                      offsetof(WaterRow, kw2) == WR_KW2 && offsetof(WaterRow, gxa) == WR_GXA &&
                      offsetof(WaterRow, gxb) == WR_GXB && offsetof(WaterRow, knee) == WR_KNEE &&
                      offsetof(WaterRow, kr) == WR_KR,
                  "Water.S walks this layout");
    static_assert(offsetof(WaterSpan, depth) == WS_DEPTH && offsetof(WaterSpan, dstep) == WS_DSTEP,
                  "Water.S walks this layout");

    PIP3D_FORCE_INLINE void waterKernel(uint16_t *fb, uint16_t *zb, const WaterRow &row, const WaterSpan &span) noexcept
    {
        pip3d_water_span(fb, zb, &row, &span);
    }
}

#endif

#endif
