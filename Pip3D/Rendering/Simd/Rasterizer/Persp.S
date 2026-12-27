#include "Rendering/Simd/Asm.h"
#include "Rendering/Simd/Rasterizer/Persp.hpp"

#if PIP3D_SIMD

    .macro persp_knot x, z, w, t, u, v
    mov.s         \z, f0
    mov.s         \u, f2
    mov.s         \v, f4
    madd.s        \z, f1, \x
    madd.s        \u, f3, \x
    madd.s        \v, f5, \x
    const.s       \t, 1
    recip0.s      \w, \z
    msub.s        \t, \z, \w
    madd.s        \w, \w, \t
    mul.s         \u, \u, \w
    mul.s         \v, \v, \w
    .endm

    .macro persp_kernel name, where, cut, tile
kernel \name, \where, 80
    rsr           a15, sar
    s32i          a15, a1, 0
    ssai          14
    lsi           f0, a2, PIP3D_PJ_WROW
    lsi           f1, a2, PIP3D_PJ_WGX
    lsi           f2, a2, PIP3D_PJ_UROW
    lsi           f3, a2, PIP3D_PJ_UGX
    lsi           f4, a2, PIP3D_PJ_VROW
    lsi           f5, a2, PIP3D_PJ_VGX
    lsi           f7, a2, PIP3D_PJ_EIGHT
    l32i          a6, a2, PIP3D_PJ_KC
    l32i          a7, a2, PIP3D_PJ_TEX
.Lrow\@:
    l32i          a8, a2, PIP3D_PJ_XL
    l32i          a9, a2, PIP3D_PJ_XR
    l32i          a10, a2, PIP3D_PJ_DXL
    l32i          a11, a2, PIP3D_PJ_DXR
    add           a10, a8, a10
    add           a11, a9, a11
    s32i          a10, a2, PIP3D_PJ_XL
    s32i          a11, a2, PIP3D_PJ_XR
    srai          a8, a8, 16
    srai          a9, a9, 16
    l32i          a10, a2, PIP3D_PJ_LAST_X
    movi.n        a12, 0
    l32i          a13, a2, PIP3D_PJ_MIN_X
    l32i          a14, a2, PIP3D_PJ_MAX_X
    max           a8, a8, a12
    min           a9, a9, a10
    max           a3, a8, a13
    min           a4, a9, a14
    blt           a4, a3, .Lrow_next\@
    srai          a5, a3, 3
    srai          a14, a4, 3
    sub           a14, a14, a5
    slli          a5, a5, 3
    l32i          a15, a2, PIP3D_PJ_MASKS
    extui         a11, a3, 0, 3
    extui         a12, a4, 0, 3
    slli          a11, a11, 4
    slli          a12, a12, 4
    add           a11, a15, a11
    add           a12, a15, a12
    addi          a9, a9, 1
    max           a8, a8, a5
    addi          a10, a5, 8
    min           a10, a10, a9
    float.s       f6, a8, 0
    float.s       f12, a10, 0
    sub           a13, a8, a5
    sub           a10, a10, a8
    l32i          a8, a2, PIP3D_PJ_INV
    addx4         a10, a10, a8
    lsi           f8, a10, 0
    addmi         a12, a12, 256
    addi          a12, a12, -128
    s32i          a12, a1, 4
    beqz          a14, .Lone\@
    addx8         a10, a14, a5
    s32i          a15, a1, 8
    sub           a12, a9, a10
    movi.n        a15, 8
    min           a12, a12, a15
    add           a10, a10, a12
    addx4         a12, a12, a8
    l32i          a12, a12, 0
    float.s       f13, a10, 0
    s32i          a12, a1, 12
    ssi           f13, a1, 40
    l32i          a12, a1, 8
.Lone\@:
    l32i          a8, a2, PIP3D_PJ_DZ
    l32i          a9, a2, PIP3D_PJ_ZROW
    mull          a8, a8, a5
    l32i          a4, a2, PIP3D_PJ_ZP
    l32i          a3, a2, PIP3D_PJ_DELTA
    add           a8, a8, a9
    s32i          a8, a1, 44
    addx2         a4, a5, a4
    add           a3, a3, a4
    addi          a5, a14, 1
    addi          a8, a1, 44
    ee.vldbc.32   q6, a8
    ee.vld.128.ip q4, a2, 16
    ee.vld.128.ip q5, a2, -16
    movi.n        a14, 0
    ee.vadds.s32  q4, q4, q6
    ee.vadds.s32  q5, q5, q6
    bnei          a5, 1, .Lgroup\@
    l32i          a12, a1, 4
    j             .Lgo\@
.Lgroup\@:
    bnei          a5, 1, .Lgo\@
    lsi           f12, a1, 40
    lsi           f8, a1, 12
    l32i          a12, a1, 4
.Lgo\@:
    ee.vld.128.ip q1, a4, 0
    ee.vsr.32     q6, q4
    ee.vsr.32     q0, q5
    ee.vunzip.16  q6, q0
    ee.vld.128.ip q2, a11, 0
    ee.vld.128.ip q3, a12, 0
    ee.vld.128.ip q0, a6, 0
    ee.andq       q3, q2, q3
    ee.andq       q2, q1, q0
    ee.vcmp.gt.s16 q7, q6, q2
    ee.zero.accx
    ee.andq       q7, q7, q3
    ee.vmulas.s16.accx q7, q7
    rur.accx_0    a8
    beqz          a8, .Lhidden\@
    .if \cut
    addi          a8, a1, 16
    ee.vst.128.ip q6, a8, 0
    .else
    ee.xorq       q2, q1, q6
    ee.andq       q2, q2, q7
    ee.xorq       q1, q1, q2
    ee.vst.128.ip q1, a4, 0
    .endif
    bnez          a14, .Lhave\@
    persp_knot    f6, f13, f14, f15, f9, f10
.Lhave\@:
    persp_knot    f12, f14, f15, f6, f11, f13
    sub.s         f14, f11, f9
    sub.s         f15, f13, f10
    trunc.s       a8, f9, 6
    trunc.s       a9, f10, 6
    mul.s         f14, f14, f8
    mul.s         f15, f15, f8
    mov.s         f9, f11
    mov.s         f10, f13
    trunc.s       a10, f14, 8
    trunc.s       a14, f15, 8
    beqz          a13, .Lwhole\@
    mull          a15, a10, a13
    srai          a15, a15, 2
    sub           a8, a8, a15
    mull          a15, a14, a13
    srai          a15, a15, 2
    sub           a9, a9, a15
.Lwhole\@:
    s16i          a10, a1, 36
    l32i          a10, a2, PIP3D_PJ_UMASK
    s16i          a14, a1, 38
    l32i          a14, a2, PIP3D_PJ_VMASK
    and           a8, a8, a10
    and           a9, a9, a14
    s16i          a8, a1, 32
    s16i          a9, a1, 34
    addi          a9, a2, PIP3D_PJ_KS
    addi          a8, a1, 32
    ee.vld.128.ip q1, a9, 0
    ee.vldbc.16.ip q2, a8, 2
    ee.vldbc.16.ip q3, a8, 2
    ee.vldbc.16.ip q6, a8, 2
    ee.vldbc.16.ip q0, a8, 2
    addi          a9, a6, 16
    ee.vmul.s16   q6, q6, q1
    ee.vmul.s16   q0, q0, q1
    ee.vadds.s16  q2, q2, q6
    ee.vadds.s16  q3, q3, q0
    ee.vld.128.ip q1, a9, 16
    ee.vld.128.ip q0, a9, 16
    .if \tile
    ee.xorq       q6, q2, q3
    ee.vmul.u16   q6, q6, q1
    ee.vld.128.ip q1, a9, 16
    ee.andq       q6, q6, q0
    ee.vmul.u16   q0, q3, q1
    ee.vld.128.ip q1, a9, 16
    ee.andq       q0, q0, q1
    ee.vld.128.ip q1, a9, 16
    ee.orq        q6, q6, q0
    ee.vmul.u16   q3, q3, q1
    ee.vld.128.ip q1, a9, 16
    ee.andq       q3, q3, q1
    .else
    ee.vmul.u16   q6, q2, q1
    ee.vmul.u16   q3, q3, q0
    ee.vld.128.ip q1, a9, 16
    ee.vld.128.ip q0, a9, 16
    ee.andq       q6, q6, q1
    ee.andq       q3, q3, q0
    .endif
    ee.orq        q6, q6, q3
    ee.andq       q6, q6, q7
    ee.vld.128.ip q3, a9, 16
    ee.ldxq.32    q0, q6, a7, 0, 0
    ee.ldxq.32    q0, q6, a7, 1, 1
    ee.ldxq.32    q0, q6, a7, 2, 2
    ee.ldxq.32    q0, q6, a7, 3, 3
    ee.ldxq.32    q1, q6, a7, 0, 4
    ee.ldxq.32    q1, q6, a7, 1, 5
    ee.ldxq.32    q1, q6, a7, 2, 6
    ee.ldxq.32    q1, q6, a7, 3, 7
    ee.vld.128.ip q6, a9, 0
    ee.andq       q2, q2, q3
    ee.vunzip.16  q0, q1
    ee.vmul.s16   q2, q2, q6
    ee.xorq       q1, q0, q1
    ee.andq       q1, q1, q2
    ee.xorq       q0, q0, q1
    .if \cut
    addi          a9, a2, PIP3D_PJ_HOLE
    addi          a8, a1, 16
    ee.vld.128.ip q1, a9, 0
    ee.vld.128.ip q6, a8, 0
    ee.vcmp.eq.s16 q1, q0, q1
    ee.andq       q1, q1, q7
    ee.xorq       q7, q7, q1
    ee.vld.128.ip q1, a4, 0
    ee.xorq       q6, q1, q6
    ee.andq       q6, q6, q7
    ee.xorq       q1, q1, q6
    ee.vst.128.ip q1, a4, 0
    .endif
    ee.vld.128.ip q1, a3, 0
    movi.n        a14, 1
    ee.xorq       q2, q1, q0
    ee.andq       q2, q2, q7
    ee.xorq       q1, q1, q2
    ee.vst.128.ip q1, a3, 16
    addi          a5, a5, -1
    beqz          a5, .Lrow_next\@
.Lnext\@:
    addi          a8, a2, PIP3D_PJ_DZ8
    ee.vldbc.32   q6, a8
    lsi           f8, a2, PIP3D_PJ_EIGHTH
    mov.s         f6, f12
    ee.vadds.s32  q4, q4, q6
    ee.vadds.s32  q5, q5, q6
    add.s         f12, f12, f7
    movi.n        a13, 0
    l32i          a11, a2, PIP3D_PJ_MASKS
    addi          a4, a4, 16
    j             .Lgroup\@
.Lhidden\@:
    addi          a3, a3, 16
    movi.n        a14, 0
    addi          a5, a5, -1
    bnez          a5, .Lnext\@
.Lrow_next\@:
    l32i          a8, a2, PIP3D_PJ_ZP
    l32i          a9, a2, PIP3D_PJ_ROW_BYTES
    l32i          a10, a2, PIP3D_PJ_ZROW
    l32i          a11, a2, PIP3D_PJ_DZY
    lsi           f13, a2, PIP3D_PJ_WGY
    lsi           f14, a2, PIP3D_PJ_UGY
    lsi           f15, a2, PIP3D_PJ_VGY
    add           a8, a8, a9
    add           a10, a10, a11
    add.s         f0, f0, f13
    add.s         f2, f2, f14
    add.s         f4, f4, f15
    s32i          a8, a2, PIP3D_PJ_ZP
    s32i          a10, a2, PIP3D_PJ_ZROW
    l32i          a8, a2, PIP3D_PJ_ROWS
    addi          a8, a8, -1
    s32i          a8, a2, PIP3D_PJ_ROWS
    bnez          a8, .Lrow\@
    l32i          a8, a2, PIP3D_PJ_ROWS2
    beqz          a8, .Ldone\@
    movi.n        a9, 0
    s32i          a8, a2, PIP3D_PJ_ROWS
    s32i          a9, a2, PIP3D_PJ_ROWS2
    l32i          a8, a2, PIP3D_PJ_XL2
    l32i          a9, a2, PIP3D_PJ_XR2
    l32i          a10, a2, PIP3D_PJ_DXL2
    l32i          a11, a2, PIP3D_PJ_DXR2
    s32i          a8, a2, PIP3D_PJ_XL
    s32i          a9, a2, PIP3D_PJ_XR
    s32i          a10, a2, PIP3D_PJ_DXL
    s32i          a11, a2, PIP3D_PJ_DXR
    j             .Lrow\@
.Ldone\@:
    l32i          a15, a1, 0
    wsr.sar       a15
    retw
    .size \name, . - \name
    .endm

    persp_kernel  pip3d_persp, FLASH, 0, 0
    persp_kernel  pip3d_persp_cut, FLASH, 1, 0
    persp_kernel  pip3d_persp_tile, IRAM_TEX, 0, 1
    persp_kernel  pip3d_persp_tile_cut, IRAM_TEX, 1, 1

#endif
