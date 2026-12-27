#include "Rendering/Simd/Asm.h"
#include "Rendering/Simd/Rasterizer/Triangle.hpp"
#include "Rendering/Simd/Rasterizer/Scan.h"

#if PIP3D_SIMD

#ifndef PIP3D_TRI_CUT
#define PIP3D_TRI_CUT 0
#define PIP3D_TRI_KERNEL pip3d_tex_tri
#define PIP3D_TRI_SECTION IRAM
#endif

    .macro skip_hole texel, tmp, target
    addmi         \tmp, \texel, 2048
    addi          \tmp, \tmp, PIP3D_TEX_HOLE_GAP - 2048
    extui         \tmp, \tmp, 0, 16
    beqz          \tmp, \target
    .endm

kernel PIP3D_TRI_KERNEL, PIP3D_TRI_SECTION, 32
    rsr           a15, sar
    s32i          a15, a1, 0

    l32i          a6, a2, PIP3D_TF_V0
    l32i          a7, a2, PIP3D_TF_V1
    l32i          a8, a2, PIP3D_TF_V2
    lsi           f0, a6, PIP3D_TV_Y
    lsi           f1, a7, PIP3D_TV_Y
    lsi           f2, a8, PIP3D_TV_Y
    olt.s         b1, f1, f0
    olt.s         b3, f2, f1
    olt.s         b2, f2, f0
    andbc         b5, b1, b3
    mov.n         a3, a8
    orb           b4, b1, b2
    andbc         b6, b3, b1
    movt          a3, a7, b5
    mov.n         a5, a8
    add           a4, a6, a7
    andb          b7, b1, b2
    movf          a3, a6, b4
    movt          a5, a7, b6
    add           a4, a4, a8
    movt          a5, a6, b7
    sub           a4, a4, a3
    sub           a4, a4, a5
    l32i          a9, a2, PIP3D_TF_SKIP_PERSP
    bnez          a9, .Lcull
    lsi           f4, a4, PIP3D_TV_X
    mov.s         f13, f4
    mov.s         f12, f4
    lsi           f3, a3, PIP3D_TV_X
    olt.s         b1, f4, f3
    olt.s         b3, f3, f4
    movt.s        f13, f3, b1
    movt.s        f12, f3, b3
    lsi           f5, a5, PIP3D_TV_X
    mov.s         f14, f5
    mov.s         f15, f5
    lsi           f7, a4, PIP3D_TV_Z
    mov.s         f9, f7
    olt.s         b2, f5, f13
    olt.s         b4, f12, f5
    lsi           f6, a3, PIP3D_TV_Z
    olt.s         b6, f6, f7
    movt.s        f14, f13, b2
    movt.s        f15, f12, b4
    movt.s        f9, f6, b6
    mov.s         f10, f7
    olt.s         b8, f7, f6
    lsi           f0, a3, PIP3D_TV_Y
    lsi           f2, a5, PIP3D_TV_Y
    sub.s         f13, f14, f15
    lsi           f8, a5, PIP3D_TV_Z
    sub.s         f14, f2, f0
    olt.s         b7, f8, f9
    movt.s        f10, f6, b8
    movt.s        f9, f8, b7
    olt.s         b5, f13, f14
    lsi           f11, a2, PIP3D_TF_Z_EPS
    olt.s         b9, f10, f8
    movt.s        f13, f14, b5
    movt.s        f10, f8, b9
    olt.s         b10, f11, f9
    bf            b10, .Lcull
    lsi           f11, a2, PIP3D_TF_PERSP_K
    mul.s         f11, f11, f13
    sub.s         f12, f10, f9
    mul.s         f11, f11, f12
    lsi           f12, a2, PIP3D_TF_PERSP_TOL
    mul.s         f12, f12, f9
    olt.s         b11, f12, f11
    bt            b11, .Lstatus_perspective

.Lcull:
    lsi           f0, a3, PIP3D_TV_Y
    lsi           f2, a5, PIP3D_TV_Y
    lsi           f6, a2, PIP3D_TF_BAND_TOP
    sub.s         f0, f0, f6
    sub.s         f2, f2, f6
    lsi           f3, a3, PIP3D_TV_X
    lsi           f4, a4, PIP3D_TV_X
    lsi           f5, a5, PIP3D_TV_X
    oeq.s         b2, f3, f4
    oeq.s         b3, f4, f5
    oeq.s         b1, f0, f2
    lsi           f1, a4, PIP3D_TV_Y
    andb          b2, b2, b3
    sub.s         f1, f1, f6
    orb           b1, b1, b2
    bt            b1, .Lstatus_culled
    lsi           f11, a2, PIP3D_TF_HALF
    sub.s         f6, f3, f5
    sub.s         f7, f1, f2
    sub.s         f12, f0, f11
    sub.s         f13, f1, f11
    sub.s         f14, f2, f11
    sub.s         f8, f0, f2
    sub.s         f9, f4, f5
    mul.s         f10, f6, f7
    trunc.s       a6, f12, 0
    trunc.s       a7, f13, 0
    trunc.s       a8, f14, 0
    float.s       f15, a6, 0
    msub.s        f10, f8, f9
    float.s       f6, a7, 0
    float.s       f9, a8, 0
    olt.s         b1, f15, f12
    addi          a9, a6, 1
    olt.s         b2, f6, f13
    olt.s         b3, f9, f14
    movt          a6, a9, b1
    addi          a12, a7, 1
    addi          a13, a8, 1
    l32i          a9, a2, PIP3D_TF_HEIGHT
    abs.s         f11, f10
    movt          a7, a12, b2
    movt          a8, a13, b3
    movi.n        a15, 0
    min           a10, a7, a9
    min           a8, a8, a9
    max           a6, a6, a15
    max           a11, a7, a15
    salt          a12, a6, a10
    salt          a13, a11, a8
    lsi           f15, a2, PIP3D_TF_EPS
    or            a14, a12, a13
    olt.s         b1, f11, f15
    bt            b1, .Lstatus_culled
    beqz          a14, .Lstatus_empty

    sub.s         f11, f0, f2
    recip0.s      f6, f10
    const.s       f8, 1
    msub.s        f8, f10, f6
    neg.s         f11, f11
    const.s       f9, 1
    sub.s         f12, f1, f0
    madd.s        f6, f6, f8
    recip0.s      f7, f11
    sub.s         f13, f1, f2
    msub.s        f9, f11, f7
    ssi           f6, a2, PIP3D_TF_SCRATCH+8
    recip0.s      f14, f12
    sub.s         f6, f5, f3
    madd.s        f7, f7, f9
    neg.s         f13, f13
    const.s       f8, 1
    msub.s        f8, f12, f14
    l32i          a7, a2, PIP3D_TF_JOB
    mul.s         f7, f6, f7
    recip0.s      f15, f13
    l32i          a9, a7, PIP3D_TT_ROW_BYTES
    const.s       f9, 1
    madd.s        f14, f14, f8
    s32i          a3, a2, PIP3D_TF_SCRATCH+12
    s32i          a4, a2, PIP3D_TF_SCRATCH+16
    s32i          a5, a2, PIP3D_TF_SCRATCH+20
    msub.s        f9, f13, f15
    l32i          a15, a2, PIP3D_TF_Z_ROWS
    lsi           f8, a2, PIP3D_TF_C65536
    mull          a3, a6, a9
    mull          a4, a10, a9
    mull          a5, a11, a9
    mull          a14, a8, a9
    mul.s         f6, f7, f8
    add           a3, a3, a15
    add           a4, a4, a15
    add           a5, a5, a15
    add           a14, a14, a15
    and           a9, a12, a13
    movi.n        a15, 0
    madd.s        f15, f15, f9
    movnez        a15, a14, a9
    moveqz        a4, a14, a12
    float.s       f10, a6, 0
    lsi           f9, a2, PIP3D_TF_HALF
    trunc.s       a14, f6, 0
    add.s         f10, f10, f9
    sub.s         f6, f4, f3
    mov.s         f12, f3
    float.s       f11, a11, 0
    sub.s         f10, f10, f0
    mul.s         f6, f6, f14
    add.s         f11, f11, f9
    sub.s         f14, f5, f4
    moveqz        a3, a5, a12
    madd.s        f12, f6, f10
    mul.s         f6, f6, f8
    mov.s         f13, f3
    ssi           f2, a2, PIP3D_TF_SCRATCH+24
    mul.s         f12, f12, f8
    s32i          a3, a7, PIP3D_TT_ZP
    trunc.s       a5, f6, 0
    sub.s         f2, f11, f1
    trunc.s       a3, f12, 0
    mul.s         f14, f14, f15
    mov.s         f6, f4
    sub.s         f11, f11, f0
    mov.s         f12, f3
    madd.s        f13, f7, f10
    madd.s        f6, f14, f2
    s32i          a4, a7, PIP3D_TT_Z_END
    madd.s        f12, f7, f11
    mul.s         f13, f13, f8
    mul.s         f6, f6, f8
    mov.n         a9, a6
    mul.s         f12, f12, f8
    trunc.s       a4, f13, 0
    mul.s         f14, f14, f8
    moveqz        a9, a11, a12
    s32i          a12, a2, PIP3D_TF_SCRATCH+28
    s32i          a15, a7, PIP3D_TT_Z_END2
    s32i          a9, a7, PIP3D_TT_ROW0
    trunc.s       a8, f6, 0
    trunc.s       a9, f12, 0
    l32i          a15, a2, PIP3D_TF_SCRATCH+8
    mov.n         a12, a14
    neg           a15, a15
    trunc.s       a10, f14, 0
    mov.n         a13, a5
    movltz        a12, a5, a15
    movltz        a13, a14, a15
    s32i          a12, a7, PIP3D_TT_DXR
    s32i          a13, a7, PIP3D_TT_DXL
    mov.n         a12, a14
    l32i          a6, a2, PIP3D_TF_LEFT_BIAS
    l32i          a11, a2, PIP3D_TF_RIGHT_BIAS
    mov.n         a5, a3
    mov.n         a13, a10
    movltz        a12, a10, a15
    movltz        a5, a4, a15
    movltz        a4, a3, a15
    add           a5, a5, a6
    add           a4, a4, a11
    s32i          a5, a7, PIP3D_TT_XL
    s32i          a4, a7, PIP3D_TT_XR
    movltz        a13, a14, a15
    mov.n         a10, a8
    movltz        a10, a9, a15
    movltz        a9, a8, a15
    add           a10, a10, a6
    add           a9, a9, a11
    s32i          a12, a7, PIP3D_TT_DXR2
    s32i          a10, a7, PIP3D_TT_XL2
    s32i          a9, a7, PIP3D_TT_XR2
    s32i          a13, a7, PIP3D_TT_DXL2
    l32i          a12, a2, PIP3D_TF_SCRATCH+28
    lsi           f2, a2, PIP3D_TF_SCRATCH+24
    lsi           f6, a2, PIP3D_TF_SCRATCH+8
    l32i          a3, a2, PIP3D_TF_SCRATCH+12
    l32i          a4, a2, PIP3D_TF_SCRATCH+16
    l32i          a5, a2, PIP3D_TF_SCRATCH+20
    bnez          a12, .Lscales
    l32i          a8, a7, PIP3D_TT_XL2
    l32i          a9, a7, PIP3D_TT_XR2
    l32i          a10, a7, PIP3D_TT_DXL2
    l32i          a11, a7, PIP3D_TT_DXR2
    s32i          a8, a7, PIP3D_TT_XL
    s32i          a9, a7, PIP3D_TT_XR
    s32i          a10, a7, PIP3D_TT_DXL
    s32i          a11, a7, PIP3D_TT_DXR

.Lscales:
    mov.s         f13, f4
    mov.s         f12, f4
    olt.s         b1, f4, f3
    olt.s         b3, f3, f4
    movt.s        f13, f3, b1
    movt.s        f12, f3, b3
    mov.s         f14, f5
    mov.s         f15, f5
    olt.s         b2, f5, f13
    olt.s         b4, f12, f5
    movt.s        f14, f13, b2
    movt.s        f15, f12, b4
    sub.s         f10, f4, f5
    sub.s         f7, f3, f5
    sub.s         f8, f1, f2
    sub.s         f14, f14, f15
    sub.s         f9, f0, f2
    trunc.s       a8, f5, 0
    trunc.s       a9, f2, 0
    ssi           f14, a7, PIP3D_TT_BBOX_W
    mul.s         f14, f10, f6
    mul.s         f11, f8, f6
    mul.s         f12, f9, f6
    mul.s         f13, f7, f6
    float.s       f15, a8, 0
    float.s       f10, a9, 0
    lsi           f6, a2, PIP3D_TF_HALF
    add.s         f15, f15, f6
    add.s         f10, f10, f6
    l32i          a6, a7, PIP3D_TT_ROW0
    s32i          a8, a2, PIP3D_TF_SCRATCH+4
    sub           a6, a6, a9
    sub.s         f15, f15, f5
    sub.s         f10, f10, f2
    s32i          a6, a2, PIP3D_TF_SCRATCH
    l32i          a10, a2, PIP3D_TF_MAX_LEVEL
    bnez          a10, .Lmip

    lsi           f0, a3, PIP3D_TV_Z
    lsi           f2, a5, PIP3D_TV_Z
    sub.s         f0, f0, f2
    lsi           f1, a4, PIP3D_TV_Z
    sub.s         f1, f1, f2
    lsi           f3, a2, PIP3D_TF_Z_SCALE
    mul.s         f0, f0, f3
    mul.s         f1, f1, f3
    mul.s         f2, f2, f3
    lsi           f3, a2, PIP3D_TF_Z_ADD
    add.s         f2, f2, f3
    lsi           f5, a3, PIP3D_TV_U
    mul.s         f3, f0, f11
    lsi           f7, a5, PIP3D_TV_U
    mul.s         f4, f1, f13
    lsi           f8, a2, PIP3D_TF_TEX_W
    msub.s        f3, f1, f12
    mul.s         f5, f5, f8
    msub.s        f4, f0, f14
    mul.s         f7, f7, f8
    madd.s        f2, f15, f3
    lsi           f6, a4, PIP3D_TV_U
    trunc.s       a10, f3, 14
    mul.s         f6, f6, f8
    madd.s        f2, f10, f4
    sub.s         f5, f5, f7
    lsi           f0, a3, PIP3D_TV_V
    lsi           f3, a2, PIP3D_TF_TEX_H
    trunc.s       a12, f2, 14
    lsi           f2, a5, PIP3D_TV_V
    mul.s         f0, f0, f3
    mul.s         f2, f2, f3
    sub.s         f6, f6, f7
    mul.s         f8, f5, f11
    lsi           f1, a4, PIP3D_TV_V
    mul.s         f1, f1, f3
    sub.s         f0, f0, f2
    mul.s         f9, f6, f13
    msub.s        f8, f6, f12
    sub.s         f1, f1, f2
    mul.s         f3, f0, f11
    msub.s        f9, f5, f14
    madd.s        f7, f15, f8
    trunc.s       a11, f4, 14
    mul.s         f4, f1, f13
    msub.s        f3, f1, f12
    madd.s        f7, f10, f9
    l32i          a6, a2, PIP3D_TF_SCRATCH
    add.s         f9, f9, f9
    msub.s        f4, f0, f14
    madd.s        f2, f15, f3
    mull          a9, a11, a6
    add.s         f7, f7, f7
    l32i          a8, a2, PIP3D_TF_SCRATCH+4
    add.s         f8, f8, f8
    add           a12, a12, a9
    trunc.s       a14, f9, 15
    madd.s        f2, f10, f4
    mull          a9, a10, a8
    trunc.s       a15, f7, 15
    add.s         f4, f4, f4
    sub           a12, a12, a9
    trunc.s       a13, f8, 15
    mull          a9, a14, a6
    add.s         f2, f2, f2
    add.s         f3, f3, f3
    add           a15, a15, a9
    trunc.s       a4, f4, 15
    mull          a9, a13, a8
    trunc.s       a5, f2, 15
    sub           a15, a15, a9
    trunc.s       a3, f3, 15
    mull          a9, a4, a6
    s32i          a4, a7, PIP3D_TT_DVYU
    add           a5, a5, a9
    mull          a9, a3, a8
    l32i          a8, a2, PIP3D_TF_LEVEL
    sub           a5, a5, a9
    s32i          a8, a7, PIP3D_TT_DATA
    l32i          a8, a2, PIP3D_TF_LEVEL+4
    l32i          a9, a2, PIP3D_TF_LEVEL+12
    s32i          a8, a7, PIP3D_TT_MU
    l32i          a8, a2, PIP3D_TF_LEVEL+8
    s32i          a3, a7, PIP3D_TT_DVU
    s32i          a8, a7, PIP3D_TT_MVS
    l32i          a8, a2, PIP3D_TF_LEVEL+16
    s32i          a5, a7, PIP3D_TT_VROWU
    s32i          a8, a7, PIP3D_TT_SV
    movi.n        a8, 0
    s32i          a8, a7, PIP3D_TT_SX
    ssl           a9
    sll           a3, a3
    sll           a4, a4
    sll           a5, a5
    movi.n        a8, 1
    s32i          a10, a7, PIP3D_TT_DZ
    s32i          a11, a7, PIP3D_TT_DZY
    s32i          a12, a7, PIP3D_TT_ZROW
    s32i          a13, a7, PIP3D_TT_DU
    s32i          a14, a7, PIP3D_TT_DUY
    s32i          a15, a7, PIP3D_TT_UROW
    s32i          a9, a7, PIP3D_TT_SU
    s32i          a3, a7, PIP3D_TT_DV
    s32i          a4, a7, PIP3D_TT_DVY
    s32i          a5, a7, PIP3D_TT_VROW
    s32i          a8, a2, PIP3D_TF_STATUS
    j             .Lsetup_done

.Lmip:
    lsi           f0, a3, PIP3D_TV_Z
    lsi           f2, a5, PIP3D_TV_Z
    sub.s         f0, f0, f2
    lsi           f1, a4, PIP3D_TV_Z
    sub.s         f1, f1, f2
    lsi           f3, a2, PIP3D_TF_Z_SCALE
    mul.s         f0, f0, f3
    mul.s         f1, f1, f3
    mul.s         f2, f2, f3
    lsi           f3, a2, PIP3D_TF_Z_ADD
    add.s         f2, f2, f3
    lsi           f6, a4, PIP3D_TV_U
    mul.s         f3, f0, f11
    lsi           f7, a5, PIP3D_TV_U
    mul.s         f4, f1, f13
    lsi           f8, a2, PIP3D_TF_TEX_W
    msub.s        f3, f1, f12
    lsi           f1, a4, PIP3D_TV_V
    msub.s        f4, f0, f14
    lsi           f0, a3, PIP3D_TV_V
    madd.s        f2, f15, f3
    trunc.s       a10, f3, 14
    lsi           f3, a2, PIP3D_TF_TEX_H
    mul.s         f0, f0, f3
    madd.s        f2, f10, f4
    mul.s         f1, f1, f3
    mul.s         f6, f6, f8
    mul.s         f7, f7, f8
    trunc.s       a12, f2, 14
    lsi           f2, a5, PIP3D_TV_V
    mul.s         f2, f2, f3
    lsi           f5, a3, PIP3D_TV_U
    mul.s         f5, f5, f8
    trunc.s       a11, f4, 14
    sub.s         f0, f0, f2
    sub.s         f1, f1, f2
    sub.s         f6, f6, f7
    sub.s         f5, f5, f7
    mul.s         f3, f0, f11
    mul.s         f4, f1, f13
    mul.s         f9, f6, f13
    mul.s         f8, f5, f11
    msub.s        f3, f1, f12
    msub.s        f4, f0, f14
    msub.s        f9, f5, f14
    msub.s        f8, f6, f12
    madd.s        f2, f15, f3
    ssi           f3, a2, PIP3D_TF_SCRATCH+20
    ssi           f4, a2, PIP3D_TF_SCRATCH+24
    lsi           f3, a2, PIP3D_TF_SCRATCH+24
    madd.s        f2, f10, f4
    ssi           f9, a2, PIP3D_TF_SCRATCH+12
    abs.s         f3, f3
    lsi           f1, a2, PIP3D_TF_SCRATCH+20
    ssi           f2, a2, PIP3D_TF_SCRATCH+28
    lsi           f2, a2, PIP3D_TF_SCRATCH+12
    ssi           f8, a2, PIP3D_TF_SCRATCH+8
    abs.s         f1, f1
    abs.s         f2, f2
    lsi           f0, a2, PIP3D_TF_SCRATCH+8
    abs.s         f0, f0
    mov.s         f5, f3
    mov.s         f4, f1
    olt.s         b2, f3, f2
    olt.s         b1, f1, f0
    movt.s        f5, f2, b2
    madd.s        f7, f15, f8
    movt.s        f4, f0, b1
    movi.n        a6, 0
    mov.s         f6, f5
    madd.s        f7, f10, f9
    olt.s         b3, f5, f4
    movt.s        f6, f4, b3
    ssi           f7, a2, PIP3D_TF_SCRATCH+16
    const.s       f7, 1
    ole.s         b4, f6, f7
    bt            b4, .Lmip_level
    rfr           a9, f6
    lsi           f2, a2, PIP3D_TF_INV256
    srli          a3, a9, 23
    extui         a3, a3, 0, 8
    addi          a3, a3, -127
    extui         a4, a9, 15, 8
    float.s       f0, a3, 0
    float.s       f1, a4, 0
    movi.n        a9, 0
    madd.s        f0, f1, f2
    lsi           f1, a2, PIP3D_TF_MIP_BIAS
    l32i          a8, a2, PIP3D_TF_MAX_LEVEL
    add.s         f0, f0, f1
    lsi           f1, a2, PIP3D_TF_HALF
    add.s         f0, f0, f1
    trunc.s       a6, f0, 0
    max           a6, a6, a9
    min           a6, a6, a8
.Lmip_level:
    slli          a8, a6, 2
    add           a8, a8, a2
    lsi           f0, a8, PIP3D_TF_LEVEL_SCALE
    lsi           f1, a2, PIP3D_TF_SCRATCH+8
    mul.s         f1, f1, f0
    l32i          a9, a2, PIP3D_TF_SCRATCH
    s32i          a6, a7, PIP3D_TT_SX
    mull          a6, a11, a9
    trunc.s       a13, f1, 0
    lsi           f1, a2, PIP3D_TF_SCRATCH+12
    mul.s         f1, f1, f0
    l32i          a8, a2, PIP3D_TF_SCRATCH+4
    add           a12, a12, a6
    mull          a6, a10, a8
    trunc.s       a14, f1, 0
    lsi           f1, a2, PIP3D_TF_SCRATCH+16
    mul.s         f1, f1, f0
    sub           a12, a12, a6
    mull          a6, a14, a9
    s32i          a10, a7, PIP3D_TT_DZ
    trunc.s       a15, f1, 0
    lsi           f1, a2, PIP3D_TF_SCRATCH+20
    mul.s         f1, f1, f0
    add           a15, a15, a6
    mull          a6, a13, a8
    s32i          a11, a7, PIP3D_TT_DZY
    trunc.s       a3, f1, 0
    lsi           f1, a2, PIP3D_TF_SCRATCH+24
    mul.s         f1, f1, f0
    sub           a15, a15, a6
    s32i          a3, a7, PIP3D_TT_DVU
    s32i          a12, a7, PIP3D_TT_ZROW
    trunc.s       a4, f1, 0
    lsi           f1, a2, PIP3D_TF_SCRATCH+28
    mul.s         f1, f1, f0
    mull          a6, a4, a9
    s32i          a4, a7, PIP3D_TT_DVYU
    s32i          a13, a7, PIP3D_TT_DU
    trunc.s       a5, f1, 0
    s32i          a14, a7, PIP3D_TT_DUY
    s32i          a15, a7, PIP3D_TT_UROW
    add           a5, a5, a6
    mull          a6, a3, a8
    sub           a5, a5, a6
    l32i          a6, a7, PIP3D_TT_SX
    s32i          a5, a7, PIP3D_TT_VROWU
    slli          a6, a6, 5
    add           a6, a6, a2
    l32i          a8, a6, PIP3D_TF_LEVEL+0
    l32i          a9, a6, PIP3D_TF_LEVEL+12
    s32i          a8, a7, PIP3D_TT_DATA
    l32i          a8, a6, PIP3D_TF_LEVEL+4
    ssl           a9
    s32i          a8, a7, PIP3D_TT_MU
    l32i          a8, a6, PIP3D_TF_LEVEL+8
    sll           a3, a3
    s32i          a8, a7, PIP3D_TT_MVS
    l32i          a8, a6, PIP3D_TF_LEVEL+16
    sll           a4, a4
    s32i          a8, a7, PIP3D_TT_SV
    sll           a5, a5
    movi.n        a8, 1
    s32i          a9, a7, PIP3D_TT_SU
    s32i          a3, a7, PIP3D_TT_DV
    s32i          a4, a7, PIP3D_TT_DVY
    s32i          a5, a7, PIP3D_TT_VROW
    s32i          a8, a2, PIP3D_TF_STATUS
    j             .Lsetup_done

.Lstatus_empty:
    movi.n        a3, 0
    j             .Lstatus_store
.Lstatus_culled:
    movi.n        a3, 2
    j             .Lstatus_store
.Lstatus_perspective:
    movi.n        a3, 3
.Lstatus_store:
    s32i          a3, a2, PIP3D_TF_STATUS
.Lsetup_done:

    l32i          a3, a2, PIP3D_TF_STATUS
    bnei          a3, 1, .Lexit
    l32i          a3, a2, PIP3D_TF_JOB
    l32i          a4, a2, PIP3D_TF_SCALAR_OK
    beqz          a4, .Lscan_denied
    lsi           f0, a3, PIP3D_TT_BBOX_W
    lsi           f1, a2, PIP3D_TF_MIN_WIDTH
    olt.s         b0, f0, f1
    bt            b0, .Lvector_rows
    l32i          a4, a2, PIP3D_TF_SIMD_OK
    beqz          a4, .Lvector_rows
    l32i          a5, a3, PIP3D_TT_DU
    l32i          a6, a3, PIP3D_TT_DVU
    abs           a5, a5
    abs           a6, a6
    max           a5, a5, a6
    l32i          a6, a2, PIP3D_TF_STEP_LIMIT
    blt           a5, a6, .Lscan_denied
.Lvector_rows:
    movi.n        a4, 0
    s32i          a4, a2, PIP3D_TF_STATUS
    l32i          a5, a2, PIP3D_TF_SCALAR_OK
    mov.n         a2, a3

    beqi          a5, 2, .Lfiltered_scan
    beqi          a5, 3, .Ltiled_scan
    l32i          a4, a2, PIP3D_TT_DZ
    l32i          a6, a2, PIP3D_TT_DU
    l32i          a8, a2, PIP3D_TT_DV
    l32i          a11, a2, PIP3D_TT_DATA
    l32i          a12, a2, PIP3D_TT_MU
    l32i          a13, a2, PIP3D_TT_MVS
.Lscan_row:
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
    blt           a15, a14, .Lscan_next_row
    sub           a15, a15, a14
    addi          a15, a15, 1
    mull          a3, a4, a14
    mull          a5, a6, a14
    mull          a7, a8, a14
    l32i          a9, a2, PIP3D_TT_ZROW
    l32i          a10, a2, PIP3D_TT_UROW
    add           a3, a3, a9
    add           a5, a5, a10
    l32i          a9, a2, PIP3D_TT_VROW
    add           a7, a7, a9
    l32i          a9, a2, PIP3D_TT_ZP
    l32i          a10, a2, PIP3D_TT_DELTA
    addx2         a9, a14, a9
    add           a10, a9, a10
    addi          a9, a9, -2
    addi          a10, a10, -2
    loop          a15, .Lscan_loop_end
    addi          a9, a9, 2
    extui         a14, a3, 14, 16
    l16ui         a15, a9, 0
    add           a3, a3, a4
    addi          a10, a10, 2
    extui         a15, a15, 0, 15
    bgeu          a15, a14, .Lscan_skip
#if !PIP3D_TRI_CUT
    s16i          a14, a9, 0
#endif
    srai          a14, a7, 16
    srai          a15, a5, 16
    and           a14, a14, a13
    and           a15, a15, a12
    or            a14, a14, a15
    addx2         a14, a14, a11
    l16ui         a14, a14, 0
#if PIP3D_TRI_CUT
    skip_hole     a14, a15, .Lscan_skip
    s16i          a14, a10, 0
    sub           a14, a3, a4
    extui         a14, a14, 14, 16
    s16i          a14, a9, 0
#else
    s16i          a14, a10, 0
#endif
.Lscan_skip:
    add           a5, a5, a6
    add           a7, a7, a8
.Lscan_loop_end:
.Lscan_next_row:
    tri_advance   a3, a5, a7, a9, a10, a14
    tri_next_row  .Lscan_row, .Lscan_done
.Ltiled_scan:
    l32i          a4, a2, PIP3D_TT_DZ
    l32i          a6, a2, PIP3D_TT_DU
    l32i          a8, a2, PIP3D_TT_DV
    l32i          a11, a2, PIP3D_TT_DATA
    l32i          a12, a2, PIP3D_TT_MU
    l32i          a13, a2, PIP3D_TT_MVS
    l32i          a14, a2, PIP3D_TT_SV
    ssl           a14
.Ltiled_row:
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
    blt           a15, a14, .Ltiled_next_row
    sub           a15, a15, a14
    addi          a15, a15, 1
    mull          a3, a4, a14
    mull          a5, a6, a14
    mull          a7, a8, a14
    l32i          a9, a2, PIP3D_TT_ZROW
    l32i          a10, a2, PIP3D_TT_UROW
    add           a3, a3, a9
    add           a5, a5, a10
    l32i          a9, a2, PIP3D_TT_VROW
    add           a7, a7, a9
    l32i          a9, a2, PIP3D_TT_ZP
    l32i          a10, a2, PIP3D_TT_DELTA
    addx2         a9, a14, a9
    add           a10, a9, a10
    addi          a9, a9, -2
    addi          a10, a10, -2
    s32i          a2, a1, 4
    loop          a15, .Ltiled_loop_end
    addi          a9, a9, 2
    extui         a14, a3, 14, 16
    l16ui         a15, a9, 0
    add           a3, a3, a4
    addi          a10, a10, 2
    extui         a15, a15, 0, 15
    bgeu          a15, a14, .Ltiled_skip
#if !PIP3D_TRI_CUT
    s16i          a14, a9, 0
#endif
    srai          a14, a7, 16
    srai          a15, a5, 16
    and           a14, a14, a13
    xor           a2, a14, a15
    extui         a15, a15, 0, 1
    and           a2, a2, a12
    addx4         a15, a2, a15
    extui         a2, a14, 0, 2
    sub           a14, a14, a2
    addx2         a15, a2, a15
    sll           a14, a14
    add           a14, a14, a15
    addx2         a14, a14, a11
    l16ui         a14, a14, 0
#if PIP3D_TRI_CUT
    skip_hole     a14, a15, .Ltiled_skip
    s16i          a14, a10, 0
    sub           a14, a3, a4
    extui         a14, a14, 14, 16
    s16i          a14, a9, 0
#else
    s16i          a14, a10, 0
#endif
.Ltiled_skip:
    add           a5, a5, a6
    add           a7, a7, a8
.Ltiled_loop_end:
    l32i          a2, a1, 4
.Ltiled_next_row:
    tri_advance   a3, a5, a7, a9, a10, a14
    tri_next_row  .Ltiled_row, .Lscan_done
.Lfiltered_scan:
    l32i          a10, a2, PIP3D_TT_TK
    l32i          a11, a2, PIP3D_TT_TG
    l32i          a4, a2, PIP3D_TT_DZ
    l32i          a6, a2, PIP3D_TT_DU
    l32i          a8, a2, PIP3D_TT_DV
    l32i          a13, a2, PIP3D_TT_MVS
    l32i          a12, a2, PIP3D_TT_SU
    movi.n        a14, 16
    sub           a14, a14, a12
    ssl           a14
    sll           a6, a6
    l32i          a15, a2, PIP3D_TT_UROW
    sll           a15, a15
    s32i          a15, a2, PIP3D_TT_UROW
    l32i          a15, a2, PIP3D_TT_DUY
    sll           a15, a15
    s32i          a15, a2, PIP3D_TT_DUY
    movi.n        a14, 32
    sub           a14, a14, a12
    ssr           a14
.Lfiltered_row:
    l32i          a14, a2, PIP3D_TT_XL
    l32i          a12, a2, PIP3D_TT_DXL
    add           a15, a14, a12
    s32i          a15, a2, PIP3D_TT_XL
    srai          a14, a14, 16
    l32i          a15, a2, PIP3D_TT_XR
    l32i          a12, a2, PIP3D_TT_DXR
    add           a12, a15, a12
    s32i          a12, a2, PIP3D_TT_XR
    srai          a15, a15, 16
    l32i          a12, a2, PIP3D_TT_MAX_X
    l32i          a5, a2, PIP3D_TT_MIN_X
    max           a14, a14, a5
    min           a15, a15, a12
    blt           a15, a14, .Lfiltered_next_row
    sub           a15, a15, a14
    addi          a15, a15, 1
    mull          a3, a4, a14
    mull          a5, a6, a14
    mull          a7, a8, a14
    l32i          a12, a2, PIP3D_TT_ZROW
    add           a3, a3, a12
    l32i          a12, a2, PIP3D_TT_UROW
    add           a5, a5, a12
    l32i          a12, a2, PIP3D_TT_VROW
    add           a7, a7, a12
    sub           a5, a5, a6
    sub           a7, a7, a8
    l32i          a9, a2, PIP3D_TT_ZP
    addx2         a9, a14, a9
    addi          a9, a9, -2
    loop          a15, .Lfiltered_loop_end
    addi          a9, a9, 2
    l16ui         a15, a9, 0
    add           a5, a5, a6
    extui         a12, a3, 14, 16
    add           a7, a7, a8
    extui         a15, a15, 0, 15
    bgeu          a15, a12, .Lfiltered_skip
    srai          a14, a7, 16
    and           a14, a14, a13
    srl           a15, a5
    or            a14, a14, a15
    l32i          a15, a2, PIP3D_TT_DATA
#if !PIP3D_TRI_CUT
    s16i          a12, a9, 0
#endif
    addx2         a14, a14, a15
    l16ui         a14, a14, 0
#if PIP3D_TRI_CUT
    skip_hole     a14, a15, .Lfiltered_skip
    s16i          a12, a9, 0
#endif
    extui         a15, a14, 5, 6
    slli          a12, a15, 5
    mull          a15, a15, a11
    sub           a14, a14, a12
    mull          a14, a14, a10
    srli          a15, a15, 6
    slli          a15, a15, 5
    srli          a12, a14, 27
    extui         a14, a14, 5, 5
    slli          a12, a12, 11
    or            a15, a15, a12
    l32i          a12, a2, PIP3D_TT_DELTA
    or            a15, a15, a14
    add           a12, a12, a9
    s16i          a15, a12, 0
.Lfiltered_skip:
    add           a3, a3, a4
.Lfiltered_loop_end:
.Lfiltered_next_row:
    tri_advance   a3, a5, a7, a9, a12, a14
    tri_next_row  .Lfiltered_row, .Lscan_done
.Lscan_done:
    j             .Lexit
.Lscan_denied:
    movi.n        a4, 4
    s32i          a4, a2, PIP3D_TF_STATUS
.Lexit:
    l32i          a15, a1, 0
    wsr.sar       a15
endkernel PIP3D_TRI_KERNEL

#endif
