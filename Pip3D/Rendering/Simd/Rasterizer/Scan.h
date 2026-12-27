#pragma once

#include "Rendering/Simd/Rasterizer/Triangle.hpp"

#if PIP3D_SIMD

    .macro tri_advance r0, r1, r2, r3, r4, r5
    l32i          \r0, a2, PIP3D_TT_ZROW
    l32i          \r1, a2, PIP3D_TT_DZY
    l32i          \r2, a2, PIP3D_TT_UROW
    l32i          \r3, a2, PIP3D_TT_DUY
    l32i          \r4, a2, PIP3D_TT_VROW
    l32i          \r5, a2, PIP3D_TT_DVY
    add           \r0, \r0, \r1
    add           \r2, \r2, \r3
    add           \r4, \r4, \r5
    s32i          \r0, a2, PIP3D_TT_ZROW
    s32i          \r2, a2, PIP3D_TT_UROW
    s32i          \r4, a2, PIP3D_TT_VROW
    .endm

    .macro tri_next_row row, done
    l32i          a3, a2, PIP3D_TT_ZP
    l32i          a5, a2, PIP3D_TT_ROW_BYTES
    l32i          a7, a2, PIP3D_TT_Z_END
    add           a3, a3, a5
    s32i          a3, a2, PIP3D_TT_ZP
    bne           a3, a7, \row
    l32i          a3, a2, PIP3D_TT_Z_END2
    beqz          a3, \done
    movi.n        a5, 0
    s32i          a3, a2, PIP3D_TT_Z_END
    s32i          a5, a2, PIP3D_TT_Z_END2
    l32i          a3, a2, PIP3D_TT_XL2
    l32i          a5, a2, PIP3D_TT_XR2
    l32i          a7, a2, PIP3D_TT_DXL2
    l32i          a9, a2, PIP3D_TT_DXR2
    s32i          a3, a2, PIP3D_TT_XL
    s32i          a5, a2, PIP3D_TT_XR
    s32i          a7, a2, PIP3D_TT_DXL
    s32i          a9, a2, PIP3D_TT_DXR
    j             \row
    .endm

#endif
