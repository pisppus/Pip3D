#pragma once

#define PIP3D_PJ_RAMP0 0
#define PIP3D_PJ_RAMP1 16
#define PIP3D_PJ_KS 32
#define PIP3D_PJ_HOLE 48
#define PIP3D_PJ_KC 64
#define PIP3D_PJ_TEX 68
#define PIP3D_PJ_DELTA 72
#define PIP3D_PJ_ZP 76
#define PIP3D_PJ_MASKS 80
#define PIP3D_PJ_INV 84
#define PIP3D_PJ_DZ 88
#define PIP3D_PJ_ZROW 92
#define PIP3D_PJ_DZ8 96
#define PIP3D_PJ_DZY 100
#define PIP3D_PJ_ROW_BYTES 104
#define PIP3D_PJ_UMASK 108
#define PIP3D_PJ_VMASK 112
#define PIP3D_PJ_WROW 116
#define PIP3D_PJ_WGX 120
#define PIP3D_PJ_UROW 124
#define PIP3D_PJ_UGX 128
#define PIP3D_PJ_VROW 132
#define PIP3D_PJ_VGX 136
#define PIP3D_PJ_WGY 140
#define PIP3D_PJ_UGY 144
#define PIP3D_PJ_VGY 148
#define PIP3D_PJ_XL 152
#define PIP3D_PJ_XR 156
#define PIP3D_PJ_DXL 160
#define PIP3D_PJ_DXR 164
#define PIP3D_PJ_ROWS 168
#define PIP3D_PJ_XL2 172
#define PIP3D_PJ_XR2 176
#define PIP3D_PJ_DXL2 180
#define PIP3D_PJ_DXR2 184
#define PIP3D_PJ_ROWS2 188
#define PIP3D_PJ_MIN_X 192
#define PIP3D_PJ_MAX_X 196
#define PIP3D_PJ_LAST_X 200
#define PIP3D_PJ_EIGHT 204
#define PIP3D_PJ_EIGHTH 208

#ifndef __ASSEMBLER__

#include <cstddef>
#include <cstdint>

#include "Core/Config.hpp"
#include "Core/Platform.hpp"

namespace pip3D::Simd
{
    struct alignas(16) PerspJob
    {
        int32_t ramp0[4], ramp1[4];
        int16_t ks[8];
        uint16_t hole[8];
        const void *kc;
        const uint16_t *tex;
        intptr_t delta, zp;
        const void *masks;
        const float *inv;
        int32_t dz, zrow, dz8, dzy, rowBytes, umask, vmask;
        float wrow, wgx, urow, ugx, vrow, vgx, wgy, ugy, vgy;
        int32_t xl, xr, dxl, dxr, rows;
        int32_t xl2, xr2, dxl2, dxr2, rows2;
        int32_t minX, maxX, lastX;
        float eight, eighth;
        int32_t su;
    };

    static_assert(sizeof(void *) != 4 ||
                      (offsetof(PerspJob, ramp1) == PIP3D_PJ_RAMP1 && offsetof(PerspJob, ks) == PIP3D_PJ_KS && offsetof(PerspJob, hole) == PIP3D_PJ_HOLE &&
                       offsetof(PerspJob, kc) == PIP3D_PJ_KC && offsetof(PerspJob, tex) == PIP3D_PJ_TEX && offsetof(PerspJob, delta) == PIP3D_PJ_DELTA &&
                       offsetof(PerspJob, zp) == PIP3D_PJ_ZP && offsetof(PerspJob, masks) == PIP3D_PJ_MASKS &&
                       offsetof(PerspJob, inv) == PIP3D_PJ_INV && offsetof(PerspJob, dz) == PIP3D_PJ_DZ && offsetof(PerspJob, zrow) == PIP3D_PJ_ZROW &&
                       offsetof(PerspJob, dz8) == PIP3D_PJ_DZ8 && offsetof(PerspJob, dzy) == PIP3D_PJ_DZY && offsetof(PerspJob, rowBytes) == PIP3D_PJ_ROW_BYTES &&
                       offsetof(PerspJob, umask) == PIP3D_PJ_UMASK && offsetof(PerspJob, vmask) == PIP3D_PJ_VMASK && offsetof(PerspJob, wrow) == PIP3D_PJ_WROW &&
                       offsetof(PerspJob, wgx) == PIP3D_PJ_WGX && offsetof(PerspJob, urow) == PIP3D_PJ_UROW && offsetof(PerspJob, ugx) == PIP3D_PJ_UGX &&
                       offsetof(PerspJob, vrow) == PIP3D_PJ_VROW && offsetof(PerspJob, vgx) == PIP3D_PJ_VGX && offsetof(PerspJob, wgy) == PIP3D_PJ_WGY &&
                       offsetof(PerspJob, ugy) == PIP3D_PJ_UGY && offsetof(PerspJob, vgy) == PIP3D_PJ_VGY && offsetof(PerspJob, xl) == PIP3D_PJ_XL &&
                       offsetof(PerspJob, xr) == PIP3D_PJ_XR && offsetof(PerspJob, dxl) == PIP3D_PJ_DXL && offsetof(PerspJob, dxr) == PIP3D_PJ_DXR &&
                       offsetof(PerspJob, rows) == PIP3D_PJ_ROWS && offsetof(PerspJob, xl2) == PIP3D_PJ_XL2 && offsetof(PerspJob, xr2) == PIP3D_PJ_XR2 &&
                       offsetof(PerspJob, dxl2) == PIP3D_PJ_DXL2 && offsetof(PerspJob, dxr2) == PIP3D_PJ_DXR2 && offsetof(PerspJob, rows2) == PIP3D_PJ_ROWS2 &&
                       offsetof(PerspJob, minX) == PIP3D_PJ_MIN_X && offsetof(PerspJob, maxX) == PIP3D_PJ_MAX_X && offsetof(PerspJob, lastX) == PIP3D_PJ_LAST_X &&
                       offsetof(PerspJob, eight) == PIP3D_PJ_EIGHT && offsetof(PerspJob, eighth) == PIP3D_PJ_EIGHTH),
                  "the kernel expects this layout of PerspJob");

#if PIP3D_SIMD
    extern "C" void pip3d_persp(PerspJob *job);
    extern "C" void pip3d_persp_cut(PerspJob *job);
    extern "C" void pip3d_persp_tile(PerspJob *job);
    extern "C" void pip3d_persp_tile_cut(PerspJob *job);

    PIP3D_FORCE_INLINE void persp(PerspJob &job, bool cut, bool tile) noexcept
    {
        if (tile)
            cut ? pip3d_persp_tile_cut(&job) : pip3d_persp_tile(&job);
        else if (cut)
            pip3d_persp_cut(&job);
        else
            pip3d_persp(&job);
    }
#endif
}

#endif
