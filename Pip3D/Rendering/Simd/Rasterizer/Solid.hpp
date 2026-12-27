#pragma once

#define PIP3D_FJ_BASE 0
#define PIP3D_FJ_DZDX 4
#define PIP3D_FJ_MODE 8
#define PIP3D_FJ_COLOR 12
#define PIP3D_FJ_RAMP 16
#define PIP3D_FJ_MASK 48
#define PIP3D_FJ_XL 64
#define PIP3D_FJ_XR 68
#define PIP3D_FJ_DXL 72
#define PIP3D_FJ_DXR 76
#define PIP3D_FJ_ZROW 80
#define PIP3D_FJ_DZDY 84
#define PIP3D_FJ_DZ8 88
#define PIP3D_FJ_MAXX 92
#define PIP3D_FJ_MINX 96
#define PIP3D_FJ_ZP 100
#define PIP3D_FJ_DELTA 104
#define PIP3D_FJ_ROWBYTES 108
#define PIP3D_FJ_ZEND 112
#define PIP3D_FJ_TAB 116
#define PIP3D_FJ_XL2 120
#define PIP3D_FJ_XR2 124
#define PIP3D_FJ_DXL2 128
#define PIP3D_FJ_DXR2 132
#define PIP3D_FJ_ZROW2 136
#define PIP3D_FJ_ZEND2 140
#define PIP3D_FJ_PA 144
#define PIP3D_FJ_PB 148
#define PIP3D_FJ_PC 152
#define PIP3D_FJ_BANDTOP 156
#define PIP3D_FJ_GAIN 160
#define PIP3D_FJ_BIAS 164
#define PIP3D_FJ_HEIGHT 168
#define PIP3D_FJ_ZROWS 172
#define PIP3D_FJ_K 176
#define PIP3D_FJ_PROBE 180

#define PIP3D_EDGE_OVERLAP 1024

#ifndef __ASSEMBLER__

#include <cstddef>
#include <cstdint>

#include "Core/Platform.hpp"

#if PIP3D_SIMD

extern "C" uint32_t pip3d_flat_tri(void *job);

namespace pip3D::Simd
{
    template <typename Job>
    PIP3D_FORCE_INLINE uint32_t flatTri(Job &job) noexcept
    {
        static_assert(offsetof(Job, base) == PIP3D_FJ_BASE && offsetof(Job, dzdx) == PIP3D_FJ_DZDX &&
                      offsetof(Job, mode) == PIP3D_FJ_MODE && offsetof(Job, color) == PIP3D_FJ_COLOR &&
                      offsetof(Job, ramp0) == PIP3D_FJ_RAMP && offsetof(Job, ramp1) == PIP3D_FJ_RAMP + 16 &&
                      offsetof(Job, depthMask) == PIP3D_FJ_MASK);
        static_assert(offsetof(Job, xl) == PIP3D_FJ_XL && offsetof(Job, xr) == PIP3D_FJ_XR &&
                      offsetof(Job, dxl) == PIP3D_FJ_DXL && offsetof(Job, dxr) == PIP3D_FJ_DXR &&
                      offsetof(Job, zrow) == PIP3D_FJ_ZROW && offsetof(Job, dzdy) == PIP3D_FJ_DZDY &&
                      offsetof(Job, dz8) == PIP3D_FJ_DZ8 && offsetof(Job, maxX) == PIP3D_FJ_MAXX &&
                      offsetof(Job, minX) == PIP3D_FJ_MINX && offsetof(Job, zp) == PIP3D_FJ_ZP &&
                      offsetof(Job, delta) == PIP3D_FJ_DELTA && offsetof(Job, rowBytes) == PIP3D_FJ_ROWBYTES &&
                      offsetof(Job, zEnd) == PIP3D_FJ_ZEND && offsetof(Job, tab) == PIP3D_FJ_TAB);
        static_assert(offsetof(Job, xl2) == PIP3D_FJ_XL2 && offsetof(Job, xr2) == PIP3D_FJ_XR2 &&
                      offsetof(Job, dxl2) == PIP3D_FJ_DXL2 && offsetof(Job, dxr2) == PIP3D_FJ_DXR2 &&
                      offsetof(Job, zrow2) == PIP3D_FJ_ZROW2 && offsetof(Job, zEnd2) == PIP3D_FJ_ZEND2);
        static_assert(offsetof(Job, pa) == PIP3D_FJ_PA && offsetof(Job, pb) == PIP3D_FJ_PB &&
                      offsetof(Job, pc) == PIP3D_FJ_PC && offsetof(Job, bandTop) == PIP3D_FJ_BANDTOP &&
                      offsetof(Job, gain) == PIP3D_FJ_GAIN && offsetof(Job, bias) == PIP3D_FJ_BIAS &&
                      offsetof(Job, height) == PIP3D_FJ_HEIGHT && offsetof(Job, zRows) == PIP3D_FJ_ZROWS &&
                      offsetof(Job, k) == PIP3D_FJ_K && offsetof(Job, probe) == PIP3D_FJ_PROBE);
        return pip3d_flat_tri(&job);
    }
}

#endif

#endif
