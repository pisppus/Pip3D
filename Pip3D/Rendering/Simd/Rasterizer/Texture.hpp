#pragma once

#define PIP3D_TJ_RAMP0 0
#define PIP3D_TJ_RAMP1 16
#define PIP3D_TJ_RU 32
#define PIP3D_TJ_RV 48
#define PIP3D_TJ_MU 64
#define PIP3D_TJ_MV 66
#define PIP3D_TJ_UVB 68
#define PIP3D_TJ_ZBASE 72
#define PIP3D_TJ_WM 76
#define PIP3D_TJ_G 84
#define PIP3D_TJ_LIT_TAB 88
#define PIP3D_TJ_LIT_P 92
#define PIP3D_TJ_DZ8 96
#define PIP3D_TJ_DU8 100
#define PIP3D_TJ_DV8 102
#define PIP3D_TJ_ZSPILL 112
#define PIP3D_TJ_HOLE 128
#define PIP3D_TJ_SPILL 144
#define PIP3D_TJ_LIGHT 160
#define PIP3D_TJ_TEX 164
#define PIP3D_TJ_KC 168
#define PIP3D_TJ_TAB_L 172
#define PIP3D_TJ_TAB_R 176
#define PIP3D_TJ_ONES 180
#define PIP3D_TJ_DELTA 184
#define PIP3D_TJ_KS 188
#define PIP3D_TJ_SPILLP 192
#define PIP3D_TJ_MAX_X 196
#define PIP3D_TJ_CHUNK 200
#define PIP3D_TJ_UMASK 204
#define PIP3D_TJ_VMASK 208
#define PIP3D_TJ_ZP 212
#define PIP3D_TJ_ROW_BYTES 216
#define PIP3D_TJ_ZEND 220
#define PIP3D_TJ_ZEND2 224
#define PIP3D_TJ_XL 228
#define PIP3D_TJ_XR 232
#define PIP3D_TJ_DXL 236
#define PIP3D_TJ_DXR 240
#define PIP3D_TJ_XL2 244
#define PIP3D_TJ_XR2 248
#define PIP3D_TJ_DXL2 252
#define PIP3D_TJ_DXR2 256
#define PIP3D_TJ_ZROW 260
#define PIP3D_TJ_DZDY 264
#define PIP3D_TJ_UROW 268
#define PIP3D_TJ_DUY 272
#define PIP3D_TJ_VROW 276
#define PIP3D_TJ_DVY 280
#define PIP3D_TJ_DZDX 284
#define PIP3D_TJ_DUX 288
#define PIP3D_TJ_DVX 292
#define PIP3D_TJ_NG 296
#define PIP3D_TJ_XA 300
#define PIP3D_TJ_ML 304
#define PIP3D_TJ_MR 308
#define PIP3D_TJ_MIN_X 312
#define PIP3D_TJ_SKEW 316
#define PIP3D_TJ_FOG_ON 320
#define PIP3D_TJ_FOG_LEVELS 324
#define PIP3D_TJ_FOG_BLUE 328
#define PIP3D_TJ_FOG_GREEN 332
#define PIP3D_TJ_FOG_RED 336
#define PIP3D_TJ_FOG_ROW 340
#define PIP3D_TJ_FOG_DITHER 344
#define PIP3D_TJ_FOG_RET 348
#define PIP3D_TJ_FOG_REC 352
#define PIP3D_TJ_FOG_K 368
#define PIP3D_TJ_LM 512
#define PIP3D_TJ_FOG_KNEE_CODE 516
#define PIP3D_TJ_FOG_FARQ16 520
#define PIP3D_TJ_FOG_KNEE_Z 524
#define PIP3D_TJ_FOG_NEAR_MUL 528

#define PIP3D_LM_PVEC 0
#define PIP3D_LM_KVEC 16
#define PIP3D_LM_UMAX 32
#define PIP3D_LM_VMAX 48
#define PIP3D_LM_K127 64
#define PIP3D_LM_FRAC 80
#define PIP3D_LM_TW 96
#define PIP3D_LM_ONES 112
#define PIP3D_LM_K16 128
#define PIP3D_LM_K3FFF 144
#define PIP3D_LM_K3 160
#define PIP3D_LM_TMP 176
#define PIP3D_LM_DUS 184
#define PIP3D_LM_GX 188
#define PIP3D_LM_IDX 192
#define PIP3D_LM_XS 196
#define PIP3D_LM_XE 200
#define PIP3D_LM_UROW 204
#define PIP3D_LM_VROW 208
#define PIP3D_LM_DUX 212
#define PIP3D_LM_DVX 216
#define PIP3D_LM_DUY 220
#define PIP3D_LM_DVY 224
#define PIP3D_LM_TILES 228
#define PIP3D_LM_DESCS 232
#define PIP3D_LM_NODES 236
#define PIP3D_LM_PLAIN 240
#define PIP3D_LM_BASE 244
#define PIP3D_LM_CMASK 256
#define PIP3D_LM_KMUL 304
#define PIP3D_LM_C 352
#define PIP3D_LM_FX 416
#define PIP3D_LM_FY 432
#define PIP3D_LM_SAVE 448
#define PIP3D_LM_PTS 480
#define PIP3D_LM_N0 528
#define PIP3D_LM_N1 544
#define PIP3D_LM_ODD 560

#define PIP3D_TL_WV 0
#define PIP3D_TL_RL 48
#define PIP3D_TL_DWG 96
#define PIP3D_TL_LW4 104
#define PIP3D_TL_TMPW 112
#define PIP3D_TL_LROW 120
#define PIP3D_TL_LX 132
#define PIP3D_TL_LY 144

#ifndef __ASSEMBLER__

#include <cstddef>
#include <cstdint>

#include "Core/Platform.hpp"

#if PIP3D_SIMD

extern "C" void pip3d_tex_rows(void *job);
extern "C" void pip3d_tex_rows_cut(void *job);

namespace pip3D::Simd
{
    template <typename Job, typename Light>
    constexpr bool texLayoutMatches() noexcept
    {
        return true
               && offsetof(Job, ramp0) == PIP3D_TJ_RAMP0
               && offsetof(Job, ramp1) == PIP3D_TJ_RAMP1
               && offsetof(Job, ru) == PIP3D_TJ_RU
               && offsetof(Job, rv) == PIP3D_TJ_RV
               && offsetof(Job, mu) == PIP3D_TJ_MU
               && offsetof(Job, mv) == PIP3D_TJ_MV
               && offsetof(Job, uvb) == PIP3D_TJ_UVB
               && offsetof(Job, zbase) == PIP3D_TJ_ZBASE
               && offsetof(Job, wm) == PIP3D_TJ_WM
               && offsetof(Job, g) == PIP3D_TJ_G
               && offsetof(Job, litTab) == PIP3D_TJ_LIT_TAB
               && offsetof(Job, litP) == PIP3D_TJ_LIT_P
               && offsetof(Job, dz8) == PIP3D_TJ_DZ8
               && offsetof(Job, du8) == PIP3D_TJ_DU8
               && offsetof(Job, dv8) == PIP3D_TJ_DV8
               && offsetof(Job, zspill) == PIP3D_TJ_ZSPILL
               && offsetof(Job, hole) == PIP3D_TJ_HOLE
               && offsetof(Job, spill) == PIP3D_TJ_SPILL
               && offsetof(Job, light) == PIP3D_TJ_LIGHT
               && offsetof(Job, tex) == PIP3D_TJ_TEX
               && offsetof(Job, kc) == PIP3D_TJ_KC
               && offsetof(Job, tabL) == PIP3D_TJ_TAB_L
               && offsetof(Job, tabR) == PIP3D_TJ_TAB_R
               && offsetof(Job, ones) == PIP3D_TJ_ONES
               && offsetof(Job, delta) == PIP3D_TJ_DELTA
               && offsetof(Job, ks) == PIP3D_TJ_KS
               && offsetof(Job, spillp) == PIP3D_TJ_SPILLP
               && offsetof(Job, maxX) == PIP3D_TJ_MAX_X
               && offsetof(Job, chunk) == PIP3D_TJ_CHUNK
               && offsetof(Job, umask) == PIP3D_TJ_UMASK
               && offsetof(Job, vmask) == PIP3D_TJ_VMASK
               && offsetof(Job, zp) == PIP3D_TJ_ZP
               && offsetof(Job, rowBytes) == PIP3D_TJ_ROW_BYTES
               && offsetof(Job, zEnd) == PIP3D_TJ_ZEND
               && offsetof(Job, zEnd2) == PIP3D_TJ_ZEND2
               && offsetof(Job, xl) == PIP3D_TJ_XL
               && offsetof(Job, xr) == PIP3D_TJ_XR
               && offsetof(Job, dxl) == PIP3D_TJ_DXL
               && offsetof(Job, dxr) == PIP3D_TJ_DXR
               && offsetof(Job, xl2) == PIP3D_TJ_XL2
               && offsetof(Job, xr2) == PIP3D_TJ_XR2
               && offsetof(Job, dxl2) == PIP3D_TJ_DXL2
               && offsetof(Job, dxr2) == PIP3D_TJ_DXR2
               && offsetof(Job, zrow) == PIP3D_TJ_ZROW
               && offsetof(Job, dzdy) == PIP3D_TJ_DZDY
               && offsetof(Job, urow) == PIP3D_TJ_UROW
               && offsetof(Job, duy) == PIP3D_TJ_DUY
               && offsetof(Job, vrow) == PIP3D_TJ_VROW
               && offsetof(Job, dvy) == PIP3D_TJ_DVY
               && offsetof(Job, dzdx) == PIP3D_TJ_DZDX
               && offsetof(Job, dux) == PIP3D_TJ_DUX
               && offsetof(Job, dvx) == PIP3D_TJ_DVX
               && offsetof(Job, ng) == PIP3D_TJ_NG
               && offsetof(Job, xa) == PIP3D_TJ_XA
               && offsetof(Job, ml) == PIP3D_TJ_ML
               && offsetof(Job, mr) == PIP3D_TJ_MR
               && offsetof(Job, minX) == PIP3D_TJ_MIN_X
               && offsetof(Job, skew) == PIP3D_TJ_SKEW
               && offsetof(Job, fogOn) == PIP3D_TJ_FOG_ON
               && offsetof(Job, fogLevels) == PIP3D_TJ_FOG_LEVELS
               && offsetof(Job, fogBlue) == PIP3D_TJ_FOG_BLUE
               && offsetof(Job, fogGreen) == PIP3D_TJ_FOG_GREEN
               && offsetof(Job, fogRed) == PIP3D_TJ_FOG_RED
               && offsetof(Job, fogRow) == PIP3D_TJ_FOG_ROW
               && offsetof(Job, fogDither) == PIP3D_TJ_FOG_DITHER
               && offsetof(Job, fogRet) == PIP3D_TJ_FOG_RET
               && offsetof(Job, fogRec) == PIP3D_TJ_FOG_REC
               && offsetof(Job, fogK) == PIP3D_TJ_FOG_K
               && offsetof(Job, lm) == PIP3D_TJ_LM
               && offsetof(Job, fogKneeCode) == PIP3D_TJ_FOG_KNEE_CODE
               && offsetof(Job, fogFarQ16) == PIP3D_TJ_FOG_FARQ16
               && offsetof(Job, fogKneeZ) == PIP3D_TJ_FOG_KNEE_Z
               && offsetof(Job, fogNearMul) == PIP3D_TJ_FOG_NEAR_MUL
               && offsetof(Light, wv) == PIP3D_TL_WV
               && offsetof(Light, rl) == PIP3D_TL_RL
               && offsetof(Light, dwg) == PIP3D_TL_DWG
               && offsetof(Light, lw4) == PIP3D_TL_LW4
               && offsetof(Light, tmpw) == PIP3D_TL_TMPW
               && offsetof(Light, lrow) == PIP3D_TL_LROW
               && offsetof(Light, lx) == PIP3D_TL_LX
               && offsetof(Light, ly) == PIP3D_TL_LY;
    }

    template <typename Lm>
    constexpr bool lmLayoutMatches() noexcept
    {
        return offsetof(Lm, pvec) == PIP3D_LM_PVEC && offsetof(Lm, kvec) == PIP3D_LM_KVEC &&
               offsetof(Lm, umax) == PIP3D_LM_UMAX && offsetof(Lm, vmax) == PIP3D_LM_VMAX &&
               offsetof(Lm, tileMask) == PIP3D_LM_K127 && offsetof(Lm, fracMask) == PIP3D_LM_FRAC &&
               offsetof(Lm, tilesX) == PIP3D_LM_TW && offsetof(Lm, ones) == PIP3D_LM_ONES &&
               offsetof(Lm, quadBit) == PIP3D_LM_K16 && offsetof(Lm, valueMask) == PIP3D_LM_K3FFF &&
               offsetof(Lm, three) == PIP3D_LM_K3 && offsetof(Lm, tmp) == PIP3D_LM_TMP &&
               offsetof(Lm, dus) == PIP3D_LM_DUS && offsetof(Lm, gx) == PIP3D_LM_GX &&
               offsetof(Lm, idx) == PIP3D_LM_IDX && offsetof(Lm, xs) == PIP3D_LM_XS && offsetof(Lm, xe) == PIP3D_LM_XE &&
               offsetof(Lm, urow) == PIP3D_LM_UROW && offsetof(Lm, vrow) == PIP3D_LM_VROW &&
               offsetof(Lm, dux) == PIP3D_LM_DUX && offsetof(Lm, dvx) == PIP3D_LM_DVX &&
               offsetof(Lm, duy) == PIP3D_LM_DUY && offsetof(Lm, dvy) == PIP3D_LM_DVY &&
               offsetof(Lm, tiles) == PIP3D_LM_TILES && offsetof(Lm, descs) == PIP3D_LM_DESCS &&
               offsetof(Lm, nodes) == PIP3D_LM_NODES && offsetof(Lm, plain) == PIP3D_LM_PLAIN &&
               offsetof(Lm, base) == PIP3D_LM_BASE &&
               offsetof(Lm, cmask) == PIP3D_LM_CMASK &&
               offsetof(Lm, kmul) == PIP3D_LM_KMUL && offsetof(Lm, corner) == PIP3D_LM_C &&
               offsetof(Lm, fx) == PIP3D_LM_FX && offsetof(Lm, fy) == PIP3D_LM_FY &&
               offsetof(Lm, save) == PIP3D_LM_SAVE && offsetof(Lm, pts) == PIP3D_LM_PTS &&
               offsetof(Lm, n0) == PIP3D_LM_N0 && offsetof(Lm, n1) == PIP3D_LM_N1 && offsetof(Lm, odd) == PIP3D_LM_ODD;
    }

    inline void texRows(void *job, bool cutout = false) noexcept
    {
        if (cutout)
            pip3d_tex_rows_cut(job);
        else
            pip3d_tex_rows(job);
    }
}

#endif

#endif
