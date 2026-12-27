#pragma once

#define PIP3D_TEX_HOLE_GAP 2017
#define PIP3D_TF_V0 0
#define PIP3D_TF_V1 4
#define PIP3D_TF_V2 8
#define PIP3D_TF_BAND_TOP 12
#define PIP3D_TF_TEX_W 16
#define PIP3D_TF_TEX_H 20
#define PIP3D_TF_HEIGHT 24
#define PIP3D_TF_MAX_LEVEL 28
#define PIP3D_TF_MIP_BIAS 32
#define PIP3D_TF_Z_ROWS 36
#define PIP3D_TF_JOB 40
#define PIP3D_TF_EPS 44
#define PIP3D_TF_HALF 48
#define PIP3D_TF_C65536 52
#define PIP3D_TF_Z_SCALE 56
#define PIP3D_TF_INV256 60
#define PIP3D_TF_LEFT_BIAS 64
#define PIP3D_TF_RIGHT_BIAS 68
#define PIP3D_TF_SCRATCH 72
#define PIP3D_TF_STATUS 168
#define PIP3D_TF_LEVEL_SCALE 172
#define PIP3D_TF_LEVEL 208
#define PIP3D_TF_SKIP_PERSP 496
#define PIP3D_TF_Z_EPS 500
#define PIP3D_TF_PERSP_K 504
#define PIP3D_TF_PERSP_TOL 508
#define PIP3D_TF_SCALAR_OK 512
#define PIP3D_TF_SIMD_OK 516
#define PIP3D_TF_MIN_WIDTH 520
#define PIP3D_TF_STEP_LIMIT 524
#define PIP3D_TF_Z_ADD 528

#define PIP3D_TT_DZ 0
#define PIP3D_TT_DU 4
#define PIP3D_TT_DV 8
#define PIP3D_TT_DATA 12
#define PIP3D_TT_MU 16
#define PIP3D_TT_MVS 20
#define PIP3D_TT_MAX_X 24
#define PIP3D_TT_DELTA 28
#define PIP3D_TT_ROW_BYTES 32
#define PIP3D_TT_DZY 36
#define PIP3D_TT_DUY 40
#define PIP3D_TT_DVY 44
#define PIP3D_TT_ZROW 48
#define PIP3D_TT_UROW 52
#define PIP3D_TT_VROW 56
#define PIP3D_TT_ZP 60
#define PIP3D_TT_Z_END 64
#define PIP3D_TT_XL 68
#define PIP3D_TT_XR 72
#define PIP3D_TT_DXL 76
#define PIP3D_TT_DXR 80
#define PIP3D_TT_Z_END2 84
#define PIP3D_TT_XL2 88
#define PIP3D_TT_XR2 92
#define PIP3D_TT_DXL2 96
#define PIP3D_TT_DXR2 100
#define PIP3D_TT_WR 104
#define PIP3D_TT_WG 108
#define PIP3D_TT_WB 112
#define PIP3D_TT_ROW0 116
#define PIP3D_TT_LROW 120
#define PIP3D_TT_LX 132
#define PIP3D_TT_LY 144
#define PIP3D_TT_SU 156
#define PIP3D_TT_SV 160
#define PIP3D_TT_FOG_LEVEL 164
#define PIP3D_TT_BBOX_W 168
#define PIP3D_TT_DVU 172
#define PIP3D_TT_DVYU 176
#define PIP3D_TT_VROWU 180
#define PIP3D_TT_SX 184
#define PIP3D_TT_TK 188
#define PIP3D_TT_TG 192
#define PIP3D_TT_MIN_X 196
#define PIP3D_TT_BAYER 200

#define PIP3D_TV_X 0
#define PIP3D_TV_Y 4
#define PIP3D_TV_Z 8
#define PIP3D_TV_U 12
#define PIP3D_TV_V 16

#ifndef __ASSEMBLER__

#include <cstddef>
#include <cstdint>

#include "Core/Platform.hpp"

#if PIP3D_SIMD

extern "C" void pip3d_tex_tri(void *ctx);
extern "C" void pip3d_tex_tri_cut(void *ctx);
extern "C" void pip3d_tex_lit_scan(void *job);

namespace pip3D::Simd
{
    template <typename Front, typename Tri, typename Vertex>
    constexpr bool texTriLayoutMatches() noexcept
    {
        return true
               && offsetof(Front, v0) == PIP3D_TF_V0
               && offsetof(Front, v1) == PIP3D_TF_V1
               && offsetof(Front, v2) == PIP3D_TF_V2
               && offsetof(Front, bandTop) == PIP3D_TF_BAND_TOP
               && offsetof(Front, texW) == PIP3D_TF_TEX_W
               && offsetof(Front, texH) == PIP3D_TF_TEX_H
               && offsetof(Front, height) == PIP3D_TF_HEIGHT
               && offsetof(Front, maxLevel) == PIP3D_TF_MAX_LEVEL
               && offsetof(Front, mipBias) == PIP3D_TF_MIP_BIAS
               && offsetof(Front, zRows) == PIP3D_TF_Z_ROWS
               && offsetof(Front, job) == PIP3D_TF_JOB
               && offsetof(Front, eps) == PIP3D_TF_EPS
               && offsetof(Front, half) == PIP3D_TF_HALF
               && offsetof(Front, c65536) == PIP3D_TF_C65536
               && offsetof(Front, zScale) == PIP3D_TF_Z_SCALE
               && offsetof(Front, inv256) == PIP3D_TF_INV256
               && offsetof(Front, leftBias) == PIP3D_TF_LEFT_BIAS
               && offsetof(Front, rightBias) == PIP3D_TF_RIGHT_BIAS
               && offsetof(Front, scratch) == PIP3D_TF_SCRATCH
               && offsetof(Front, status) == PIP3D_TF_STATUS
               && offsetof(Front, levelScale) == PIP3D_TF_LEVEL_SCALE
               && offsetof(Front, level) == PIP3D_TF_LEVEL
               && offsetof(Front, skipPersp) == PIP3D_TF_SKIP_PERSP
               && offsetof(Front, zEps) == PIP3D_TF_Z_EPS
               && offsetof(Front, perspK) == PIP3D_TF_PERSP_K
               && offsetof(Front, perspTol) == PIP3D_TF_PERSP_TOL
               && offsetof(Front, scalarOk) == PIP3D_TF_SCALAR_OK
               && offsetof(Front, simdOk) == PIP3D_TF_SIMD_OK
               && offsetof(Front, minWidth) == PIP3D_TF_MIN_WIDTH
               && offsetof(Front, stepLimit) == PIP3D_TF_STEP_LIMIT
               && offsetof(Front, zAdd) == PIP3D_TF_Z_ADD
               && offsetof(Tri, dz) == PIP3D_TT_DZ
               && offsetof(Tri, du) == PIP3D_TT_DU
               && offsetof(Tri, dv) == PIP3D_TT_DV
               && offsetof(Tri, data) == PIP3D_TT_DATA
               && offsetof(Tri, mu) == PIP3D_TT_MU
               && offsetof(Tri, mvs) == PIP3D_TT_MVS
               && offsetof(Tri, maxX) == PIP3D_TT_MAX_X
               && offsetof(Tri, delta) == PIP3D_TT_DELTA
               && offsetof(Tri, rowBytes) == PIP3D_TT_ROW_BYTES
               && offsetof(Tri, dzy) == PIP3D_TT_DZY
               && offsetof(Tri, duy) == PIP3D_TT_DUY
               && offsetof(Tri, dvy) == PIP3D_TT_DVY
               && offsetof(Tri, zrow) == PIP3D_TT_ZROW
               && offsetof(Tri, urow) == PIP3D_TT_UROW
               && offsetof(Tri, vrow) == PIP3D_TT_VROW
               && offsetof(Tri, zp) == PIP3D_TT_ZP
               && offsetof(Tri, zEnd) == PIP3D_TT_Z_END
               && offsetof(Tri, xl) == PIP3D_TT_XL
               && offsetof(Tri, xr) == PIP3D_TT_XR
               && offsetof(Tri, dxl) == PIP3D_TT_DXL
               && offsetof(Tri, dxr) == PIP3D_TT_DXR
               && offsetof(Tri, zEnd2) == PIP3D_TT_Z_END2
               && offsetof(Tri, xl2) == PIP3D_TT_XL2
               && offsetof(Tri, xr2) == PIP3D_TT_XR2
               && offsetof(Tri, dxl2) == PIP3D_TT_DXL2
               && offsetof(Tri, dxr2) == PIP3D_TT_DXR2
               && offsetof(Tri, wr) == PIP3D_TT_WR
               && offsetof(Tri, wg) == PIP3D_TT_WG
               && offsetof(Tri, wb) == PIP3D_TT_WB
               && offsetof(Tri, row0) == PIP3D_TT_ROW0
               && offsetof(Tri, lrow) == PIP3D_TT_LROW
               && offsetof(Tri, lx) == PIP3D_TT_LX
               && offsetof(Tri, ly) == PIP3D_TT_LY
               && offsetof(Tri, su) == PIP3D_TT_SU
               && offsetof(Tri, sv) == PIP3D_TT_SV
               && offsetof(Tri, fogLevel) == PIP3D_TT_FOG_LEVEL
               && offsetof(Tri, bboxW) == PIP3D_TT_BBOX_W
               && offsetof(Tri, dvu) == PIP3D_TT_DVU
               && offsetof(Tri, dvyu) == PIP3D_TT_DVYU
               && offsetof(Tri, vrowu) == PIP3D_TT_VROWU
               && offsetof(Tri, sx) == PIP3D_TT_SX
               && offsetof(Tri, tk) == PIP3D_TT_TK
               && offsetof(Tri, tg) == PIP3D_TT_TG
               && offsetof(Tri, minX) == PIP3D_TT_MIN_X
               && offsetof(Tri, bayer) == PIP3D_TT_BAYER
               && offsetof(Vertex, x) == PIP3D_TV_X
               && offsetof(Vertex, y) == PIP3D_TV_Y
               && offsetof(Vertex, z) == PIP3D_TV_Z
               && offsetof(Vertex, u) == PIP3D_TV_U
               && offsetof(Vertex, v) == PIP3D_TV_V;
    }

    inline void texLitScan(void *job) noexcept
    {
        pip3d_tex_lit_scan(job);
    }

    inline void texTri(void *ctx, bool cutout = false) noexcept
    {
        if (cutout)
            pip3d_tex_tri_cut(ctx);
        else
            pip3d_tex_tri(ctx);
    }
}

#endif

#endif
