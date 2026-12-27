#include "Rendering/Simd/Asm.h"
#include "Rendering/Simd/Rasterizer/Gouraud.hpp"

#if PIP3D_SIMD

    .macro gouraud_advance_depth
    ee.vld.128.ip q0, a15, 16
    ee.vld.128.ip q1, a15, 0
    ee.vld.128.ip q4, a2, 16
    ee.vadds.s32  q2, q0, q4
    ee.vadds.s32  q3, q1, q4
    ee.vunzip.16  q0, q1
    ee.vst.128.ip q3, a15, -16
    ee.vst.128.ip q2, a15, 0
    .endm

    .macro gouraud_depth_test
    ee.vld.128.ip q0, a9, 0
    ee.vcmp.gt.s16 q4, q1, q0
    ee.vmax.s16   q0, q0, q1
    ee.vst.128.ip q0, a9, 16
    .endm

    .macro gouraud_channel acc
    ee.vadds.s16  q1, \acc, q0
    ee.zero.q     q2
    ee.vmax.s16   q1, q1, q2
    ee.vld.128.ip q2, a13, 16
    ee.vmin.s16   q1, q1, q2
    ee.vld.128.ip q2, a13, 16
    ee.vmul.s16   q1, q1, q2
    .endm

    .macro gouraud_color
    ee.vld.128.ip q0, a14, 0
    gouraud_channel q5
    ee.vld.128.ip q2, a13, 16
    ee.andq       q3, q1, q2
    ee.vld.128.ip q2, a2, 16
    ee.vadds.s16  q5, q5, q2
    gouraud_channel q6
    ee.vld.128.ip q2, a13, 16
    ee.andq       q1, q1, q2
    ee.orq        q3, q3, q1
    ee.vld.128.ip q2, a2, 16
    ee.vadds.s16  q6, q6, q2
    ee.vadds.s16  q1, q7, q0
    ee.zero.q     q2
    ee.vmax.s16   q1, q1, q2
    ee.vld.128.ip q2, a13, 16
    ee.vmin.s16   q1, q1, q2
    ee.vld.128.ip q2, a13, -112
    ee.vmul.s16   q1, q1, q2
    ee.orq        q3, q3, q1
    ee.vld.128.ip q2, a2, -48
    ee.vadds.s16  q7, q7, q2
    .endm

    .macro gouraud_blend
    ee.vld.128.ip q1, a10, 0
    ee.xorq       q2, q1, q3
    ee.andq       q2, q2, q4
    ee.xorq       q1, q1, q2
    ee.vst.128.ip q1, a10, 16
    .endm

    .macro gouraud_block ml=0, mr=0
    gouraud_advance_depth
    .if \ml
    ee.vld.128.ip q0, a11, 0
    ee.andq       q1, q1, q0
    .endif
    .if \mr
    ee.vld.128.ip q0, a12, 0
    ee.andq       q1, q1, q0
    .endif
    gouraud_depth_test
    gouraud_color
    gouraud_blend
    .endm

    .macro gouraud_plane_base idx, off
    l32i          a9, a2, PIP3D_GJ_STEP32 + 4 * \idx
    mull          a9, a9, a14
    l32i          a10, a2, PIP3D_GJ_ROW + 4 * \idx
    add           a9, a9, a10
    addi          a9, a9, 2
    srai          a9, a9, 2
    s16i          a9, a2, PIP3D_GJ_BASE + \off
    .endm

    .macro gouraud_tiny_chan acc, pre, bits, pos, first
    add           a10, \acc, a8
    srai          a10, a10, \pre
    addmi         a10, a10, -2048
    clamps        a10, a10, 11
    addmi         a10, a10, 2048
    srli          a10, a10, \bits
    .if \pos
    slli          a10, a10, \pos
    .endif
    .if \first
    mov.n         a4, a10
    .else
    or            a4, a4, a10
    .endif
    .endm

    .macro gouraud_tiny_pixel off, skip
    srai          a10, a11, 14
    l16ui         a4, a9, \off
    extui         a10, a10, 0, 16
    l32i          a8, a1, 8
    extui         a4, a4, 0, 15
    bgeu          a4, a10, \skip
    l16ui         a8, a8, \off
    s16i          a10, a9, \off
    slli          a8, a8, 2
    gouraud_tiny_chan a12, 3, 7, 11, 1
    gouraud_tiny_chan a14, 4, 6, 5, 0
    add           a10, a15, a8
    l32i          a8, a1, 12
    srai          a10, a10, 3
    addmi         a10, a10, -2048
    clamps        a10, a10, 11
    addmi         a10, a10, 2048
    srli          a10, a10, 7
    or            a4, a4, a10
    s16i          a4, a8, \off
\skip:
    .endm

    .macro gouraud_tiny_step
    l32i          a10, a2, PIP3D_GJ_STEP32
    l32i          a4, a2, PIP3D_GJ_STEP32 + 4
    l32i          a8, a2, PIP3D_GJ_STEP32 + 8
    add           a11, a11, a10
    l32i          a10, a2, PIP3D_GJ_STEP32 + 12
    add           a12, a12, a4
    add           a14, a14, a8
    add           a15, a15, a10
    .endm

kernel pip3d_gouraud_tri, IRAM_LIT, 32
    rsr           a15, sar
    s32i          a15, a1, 0
    movi.n        a15, 0
    s32i          a15, a2, PIP3D_GJ_PREP
    l32i          a5, a2, PIP3D_GJ_XL
    l32i          a6, a2, PIP3D_GJ_XR
    l32i          a7, a2, PIP3D_GJ_ZP
    l32i          a8, a2, PIP3D_GJ_ROWS
    l32i          a3, a2, PIP3D_GJ_DITH0
.Lrow:
    srai          a9, a5, 16
    srai          a10, a6, 16
    sub           a15, a10, a9
    l32i          a11, a2, PIP3D_GJ_MINX
    l32i          a12, a2, PIP3D_GJ_MAXX
    max           a9, a9, a11
    min           a10, a10, a12
    bge           a10, a9, 3f
    j             .Lnext
3:
    bgeui         a15, 4, 5f
    sub           a13, a10, a9
    j             .Ltiny
5:
    l32i          a15, a2, PIP3D_GJ_PREP
    bnez          a15, 6f
    l32i          a15, a2, PIP3D_GJ_KC
    addi          a13, a2, PIP3D_GJ_SC
    ee.vldbc.16.ip q5, a13, 2
    ee.vldbc.16.ip q6, a13, 2
    ee.vldbc.16.ip q7, a13, 4
    ee.vldbc.32.ip q3, a13, 0
    ee.vld.128.ip q4, a15, 0
    ssai          2
    ee.vmul.s16   q0, q5, q4
    ee.vmul.s16   q1, q6, q4
    ee.vmul.s16   q2, q7, q4
    addi          a13, a2, PIP3D_GJ_CRAMP
    ee.vst.128.ip q0, a13, 16
    ee.vst.128.ip q1, a13, 16
    ee.vst.128.ip q2, a13, 16
    ee.vadds.s16  q5, q5, q5
    ee.vadds.s16  q6, q6, q6
    ee.vadds.s16  q7, q7, q7
    addi          a13, a2, PIP3D_GJ_STEP_R
    ee.vst.128.ip q5, a13, 16
    ee.vst.128.ip q6, a13, 16
    ee.vst.128.ip q7, a13, 0
    ssai          5
    ee.vsl.32     q3, q3
    ee.vst.128.ip q3, a2, 0
    l32i          a15, a2, PIP3D_GJ_STEP32
    slli          a15, a15, 2
    movi.n        a13, 0
    s32i          a13, a2, PIP3D_GJ_ZRAMP + 0
    add           a13, a13, a15
    s32i          a13, a2, PIP3D_GJ_ZRAMP + 4
    add           a13, a13, a15
    s32i          a13, a2, PIP3D_GJ_ZRAMP + 8
    add           a13, a13, a15
    s32i          a13, a2, PIP3D_GJ_ZRAMP + 12
    add           a13, a13, a15
    s32i          a13, a2, PIP3D_GJ_ZRAMP + 16
    add           a13, a13, a15
    s32i          a13, a2, PIP3D_GJ_ZRAMP + 20
    add           a13, a13, a15
    s32i          a13, a2, PIP3D_GJ_ZRAMP + 24
    add           a13, a13, a15
    s32i          a13, a2, PIP3D_GJ_ZRAMP + 28
    ssai          8
    movi.n        a15, 1
    s32i          a15, a2, PIP3D_GJ_PREP
6:
    movi.n        a11, -8
    and           a14, a9, a11
    and           a13, a10, a11
    sub           a13, a13, a14
    srli          a13, a13, 3
    addi          a4, a13, 1
    l32i          a15, a2, PIP3D_GJ_LEFT
    extui         a9, a9, 0, 3
    slli          a9, a9, 4
    add           a11, a15, a9
    extui         a10, a10, 0, 3
    slli          a10, a10, 4
    add           a12, a15, a10
    addi          a12, a12, 128
    l32i          a9, a2, PIP3D_GJ_STEP32
    mull          a9, a9, a14
    l32i          a10, a2, PIP3D_GJ_ROW
    add           a9, a9, a10
    slli          a9, a9, 2
    s32i          a9, a2, PIP3D_GJ_ZBASE
    gouraud_plane_base 1, 0
    gouraud_plane_base 2, 2
    gouraud_plane_base 3, 4
    slli          a14, a14, 1
    add           a9, a7, a14
    l32i          a10, a2, PIP3D_GJ_DELTA
    add           a10, a9, a10
    l32i          a14, a2, PIP3D_GJ_DITH
    add           a14, a14, a3
    l32i          a13, a2, PIP3D_GJ_KC
    addi          a13, a13, 16
    addi          a15, a2, PIP3D_GJ_ZBASE
    ee.vldbc.32.ip q0, a15, 4
    ee.vldbc.16.ip q5, a15, 2
    ee.vldbc.16.ip q6, a15, 2
    ee.vldbc.16.ip q7, a15, 8
    ee.vld.128.ip q1, a15, 16
    ee.vadds.s32  q2, q0, q1
    ee.vld.128.ip q1, a15, 16
    ee.vadds.s32  q3, q0, q1
    ee.vld.128.ip q1, a15, 16
    ee.vadds.s16  q5, q5, q1
    ee.vld.128.ip q1, a15, 16
    ee.vadds.s16  q6, q6, q1
    ee.vld.128.ip q1, a15, 16
    ee.vadds.s16  q7, q7, q1
    ee.vst.128.ip q2, a15, 16
    ee.vst.128.ip q3, a15, -16
    beqi          a4, 1, 1f
    gouraud_block 1, 0
    addi          a4, a4, -2
    loopnez       a4, 2f
    gouraud_block 0, 0
2:
    gouraud_block 0, 1
    j             .Lnext
1:
    gouraud_block 1, 1
.Lnext:
    addi          a13, a2, PIP3D_GJ_ROW
    ee.vld.128.ip q0, a13, 16
    ee.vld.128.ip q1, a13, -16
    l32i          a9, a2, PIP3D_GJ_DXL
    add           a5, a5, a9
    l32i          a9, a2, PIP3D_GJ_DXR
    ee.vadds.s32  q0, q0, q1
    add           a6, a6, a9
    ee.vst.128.ip q0, a13, 0
    l32i          a9, a2, PIP3D_GJ_ROWBYTES
    add           a7, a7, a9
    addi          a3, a3, 16
    extui         a3, a3, 0, 6
    addi          a8, a8, -1
    bnez          a8, .Lrow
    l32i          a8, a2, PIP3D_GJ_ROWS2
    beqz          a8, .Ldone
    l32i          a5, a2, PIP3D_GJ_XL2
    l32i          a6, a2, PIP3D_GJ_XR2
    l32i          a9, a2, PIP3D_GJ_DXL2
    s32i          a9, a2, PIP3D_GJ_DXL
    l32i          a9, a2, PIP3D_GJ_DXR2
    s32i          a9, a2, PIP3D_GJ_DXR
    movi.n        a9, 0
    s32i          a9, a2, PIP3D_GJ_ROWS2
    j             .Lrow
.Ldone:
    l32i          a15, a1, 0
    wsr.sar       a15
    retw
.Ltiny:
    s32i          a8, a1, 4
    l32i          a10, a2, PIP3D_GJ_STEP32
    l32i          a4, a2, PIP3D_GJ_STEP32 + 4
    mull          a10, a10, a9
    l32i          a11, a2, PIP3D_GJ_ROW
    mull          a4, a4, a9
    l32i          a12, a2, PIP3D_GJ_ROW + 4
    add           a11, a11, a10
    l32i          a10, a2, PIP3D_GJ_STEP32 + 8
    add           a12, a12, a4
    l32i          a4, a2, PIP3D_GJ_STEP32 + 12
    mull          a10, a10, a9
    l32i          a14, a2, PIP3D_GJ_ROW + 8
    mull          a4, a4, a9
    l32i          a15, a2, PIP3D_GJ_ROW + 12
    add           a14, a14, a10
    extui         a10, a9, 0, 2
    add           a15, a15, a4
    addx2         a9, a9, a7
    l32i          a4, a2, PIP3D_GJ_DITH
    l32i          a8, a2, PIP3D_GJ_DELTA
    add           a4, a4, a3
    add           a8, a8, a9
    addx2         a4, a10, a4
    s32i          a8, a1, 12
    s32i          a4, a1, 8
    gouraud_tiny_pixel 0, .Lt0
    beqz          a13, .Ltend
    gouraud_tiny_step
    gouraud_tiny_pixel 2, .Lt1
    beqi          a13, 1, .Ltend
    gouraud_tiny_step
    gouraud_tiny_pixel 4, .Lt2
    beqi          a13, 2, .Ltend
    gouraud_tiny_step
    gouraud_tiny_pixel 6, .Lt3
.Ltend:
    l32i          a8, a1, 4
    j             .Lnext
endkernel pip3d_gouraud_tri

#endif
