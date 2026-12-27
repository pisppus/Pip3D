#include "Rendering/Simd/Asm.h"
#include "Rendering/Simd/Rasterizer/Triangle.hpp"
#include "Rendering/Simd/Rasterizer/Scan.h"

#if PIP3D_SIMD

#ifndef PIP3D_LIT_SECTION
#define PIP3D_LIT_SECTION FLASH
#endif

    .macro lit_clip name, reg, maxshift
.Lclip_\name:
    bgez          \reg, .Lmax_\name
    movi.n        \reg, 0
    j             .L\name
.Lmax_\name:
    movi.n        \reg, 1
    slli          \reg, \reg, \maxshift
    j             .L\name
    .endm

kernel pip3d_tex_lit_scan, PIP3D_LIT_SECTION, 32
.Lrow:
    l32i          a14, a2, PIP3D_TT_XL
    l32i          a15, a2, PIP3D_TT_XR
    l32i          a9, a2, PIP3D_TT_DXL
    l32i          a10, a2, PIP3D_TT_DXR
    add           a3, a14, a9
    add           a5, a15, a10
    s32i          a3, a2, PIP3D_TT_XL
    s32i          a5, a2, PIP3D_TT_XR
    srai          a14, a14, 16
    srai          a15, a15, 16
    l32i          a3, a2, PIP3D_TT_MAX_X
    l32i          a5, a2, PIP3D_TT_MIN_X
    max           a14, a14, a5
    min           a15, a15, a3
    blt           a15, a14, .Lnext_row
    sub           a15, a15, a14
    addi          a15, a15, 1
    l32i          a3, a2, PIP3D_TT_DZ
    l32i          a5, a2, PIP3D_TT_DU
    l32i          a6, a2, PIP3D_TT_DV
    mull          a3, a3, a14
    mull          a5, a5, a14
    mull          a6, a6, a14
    l32i          a9, a2, PIP3D_TT_ZROW
    l32i          a10, a2, PIP3D_TT_UROW
    l32i          a11, a2, PIP3D_TT_VROW
    add           a3, a3, a9
    add           a5, a5, a10
    add           a6, a6, a11
    l32i          a10, a2, PIP3D_TT_LX
    l32i          a11, a2, PIP3D_TT_LX+4
    l32i          a12, a2, PIP3D_TT_LX+8
    mull          a10, a10, a14
    mull          a11, a11, a14
    mull          a12, a12, a14
    l32i          a9, a2, PIP3D_TT_LROW
    l32i          a7, a2, PIP3D_TT_LROW+4
    l32i          a13, a2, PIP3D_TT_LROW+8
    add           a10, a10, a9
    add           a11, a11, a7
    add           a12, a12, a13
    l32i          a4, a2, PIP3D_TT_ZP
    addx2         a4, a14, a4
    l32i          a8, a2, PIP3D_TT_ROW0
    extui         a8, a8, 0, 2
    slli          a8, a8, 4
    l32i          a9, a2, PIP3D_TT_BAYER
    add           a8, a8, a9
    movi.n        a13, 0
    s32i          a13, a1, 0
    loop          a15, .Lend
    extui         a7, a3, 14, 16
    l16ui         a9, a4, 0
    l32i          a13, a2, PIP3D_TT_DZ
    extui         a9, a9, 0, 15
    add           a3, a3, a13
    bltu          a9, a7, .Lvisible
    l32i          a13, a1, 0
    addi          a13, a13, 1
    s32i          a13, a1, 0
    j             .Ltail
.Lvisible:
    s16i          a7, a4, 0
    l32i          a13, a1, 0
    beqz          a13, .Lsynced
    l32i          a14, a2, PIP3D_TT_DU
    l32i          a15, a2, PIP3D_TT_DV
    mull          a14, a14, a13
    mull          a15, a15, a13
    add           a5, a5, a14
    add           a6, a6, a15
    l32i          a14, a2, PIP3D_TT_LX
    l32i          a15, a2, PIP3D_TT_LX+4
    mull          a14, a14, a13
    mull          a15, a15, a13
    add           a10, a10, a14
    add           a11, a11, a15
    l32i          a14, a2, PIP3D_TT_LX+8
    mull          a14, a14, a13
    add           a12, a12, a14
    movi.n        a13, 0
    s32i          a13, a1, 0
.Lsynced:
    l32i          a13, a2, PIP3D_TT_MVS
    srai          a9, a6, 16
    srai          a14, a5, 16
    and           a9, a9, a13
    l32i          a13, a2, PIP3D_TT_MU
    and           a14, a14, a13
    or            a9, a9, a14
    l32i          a13, a2, PIP3D_TT_DATA
    addx2         a9, a9, a13
    l16ui         a9, a9, 0
    extui         a13, a4, 1, 2
    addx2         a13, a13, a8
    l16ui         a13, a13, 0
    srli          a14, a13, 5
    srai          a7, a10, 9
    bgeui         a7, 32768, .Lclip_r
    srli          a7, a7, 2
.Lr:
    srli          a15, a9, 11
    mull          a7, a7, a15
    srli          a7, a7, 3
    add           a7, a7, a13
    srli          a7, a7, 10
    slli          a7, a7, 11
    srai          a15, a11, 9
    bgeui         a15, 32768, .Lclip_g
    srli          a15, a15, 1
.Lg:
    extui         a13, a9, 5, 6
    mull          a15, a15, a13
    srli          a15, a15, 9
    add           a15, a15, a14
    srli          a15, a15, 5
    slli          a15, a15, 5
    or            a7, a7, a15
    srai          a15, a12, 9
    bgeui         a15, 32768, .Lclip_b
    srli          a15, a15, 3
.Lb:
    extui         a13, a9, 0, 5
    mull          a15, a15, a13
    srli          a15, a15, 7
    add           a15, a15, a14
    srli          a15, a15, 5
    or            a7, a7, a15
    l32i          a13, a2, PIP3D_TT_DELTA
    add           a13, a13, a4
    s16i          a7, a13, 0
    l32i          a14, a2, PIP3D_TT_DU
    l32i          a15, a2, PIP3D_TT_DV
    add           a5, a5, a14
    add           a6, a6, a15
    l32i          a13, a2, PIP3D_TT_LX
    l32i          a14, a2, PIP3D_TT_LX+4
    l32i          a15, a2, PIP3D_TT_LX+8
    add           a10, a10, a13
    add           a11, a11, a14
    add           a12, a12, a15
.Ltail:
    addi          a4, a4, 2
.Lend:
    j             .Lnext_row
    lit_clip      r, a7, 13
    lit_clip      g, a15, 14
    lit_clip      b, a15, 12
.Lnext_row:
    tri_advance   a3, a5, a7, a9, a10, a14
    l32i          a3, a2, PIP3D_TT_LROW
    l32i          a5, a2, PIP3D_TT_LY
    l32i          a7, a2, PIP3D_TT_LROW+4
    l32i          a9, a2, PIP3D_TT_LY+4
    l32i          a10, a2, PIP3D_TT_LROW+8
    l32i          a14, a2, PIP3D_TT_LY+8
    add           a3, a3, a5
    add           a7, a7, a9
    add           a10, a10, a14
    s32i          a3, a2, PIP3D_TT_LROW
    s32i          a7, a2, PIP3D_TT_LROW+4
    s32i          a10, a2, PIP3D_TT_LROW+8
    l32i          a3, a2, PIP3D_TT_ROW0
    addi          a3, a3, 1
    s32i          a3, a2, PIP3D_TT_ROW0
    tri_next_row  .Lrow, .Ldone
.Ldone:
endkernel pip3d_tex_lit_scan

#endif
