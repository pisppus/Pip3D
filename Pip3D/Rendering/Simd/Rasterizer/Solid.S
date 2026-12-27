#include "Rendering/Simd/Asm.h"
#include "Rendering/Simd/Rasterizer/Solid.hpp"

#if PIP3D_SIMD

    .macro flat_head plain
    .if \plain
    ee.vld.128.ip q0, a9, 0
    .endif
    ee.vsr.32     q6, q2
    ee.vsr.32     q5, q3
    .if \plain
    ee.vld.128.ip q1, a10, 0
    .endif
    ee.vunzip.16  q6, q5
    ee.vadds.s32  q2, q2, q4
    ee.vadds.s32  q3, q3, q4
    .endm

    .macro flat_mask plain, reg
    .if \plain
    ee.vld.128.ip q5, \reg, 0
    ee.andq       q6, q6, q5
    .else
    ee.vld.128.ip q0, \reg, 0
    ee.andq       q6, q6, q0
    .endif
    .endm

    .macro flat_tail plain
    .if \plain
    ee.vcmp.gt.s16 q5, q6, q0
    ee.vmax.s16   q0, q0, q6
    ee.vst.128.ip q0, a9, 16
    ee.xorq       q0, q1, q7
    ee.andq       q0, q0, q5
    ee.xorq       q1, q1, q0
    ee.vst.128.ip q1, a10, 16
    .else
    ee.vld.128.ip q0, a9, 0
    ee.vld.128.ip q5, a13, 0
    ee.andq       q1, q0, q5
    ee.vcmp.gt.s16 q5, q6, q1
    ee.xorq       q1, q0, q6
    ee.andq       q1, q1, q5
    ee.xorq       q0, q0, q1
    ee.vst.128.ip q0, a9, 16
    ee.vld.128.ip q0, a10, 0
    ee.xorq       q1, q0, q7
    ee.andq       q1, q1, q5
    ee.xorq       q0, q0, q1
    ee.vst.128.ip q0, a10, 16
    .endif
    .endm

    .macro flat_probe sfx
    movi.n        a13, 6
    blt           a14, a13, .Lprobe_end_\sfx
    l32i          a11, a2, PIP3D_FJ_DZ8
    l32i          a13, a2, PIP3D_FJ_BASE
    addi          a15, a14, 1
    mull          a15, a15, a11
    add           a15, a15, a13
    add           a13, a13, a11
    l32i          a11, a2, PIP3D_FJ_DZDX
    sub           a15, a15, a11
    max           a13, a13, a15
    srai          a13, a13, 14
    s16i          a13, a2, PIP3D_FJ_BASE
    mov.n         a13, a9
    ee.vldbc.16.ip q5, a2, 0
    ee.vld.128.ip q0, a13, 16
    addi          a15, a14, -1
    loopnez       a15, .Lprobe_min_\sfx
    ee.vld.128.ip q1, a13, 16
    ee.vmin.s16   q0, q0, q1
.Lprobe_min_\sfx:
    ee.vcmp.gt.s16 q1, q5, q0
    ee.zero.accx
    ee.vmulas.s16.accx q1, q1
    rur.accx_0    a15
    bnez          a15, .Lprobe_end_\sfx
    slli          a15, a14, 4
    l32i          a13, a2, PIP3D_FJ_DZ8
    add           a9, a9, a15
    add           a10, a10, a15
    mull          a13, a13, a14
    s32i          a13, a2, PIP3D_FJ_BASE
    ee.vldbc.32.ip q5, a2, 0
    ee.vadds.s32  q2, q2, q5
    ee.vadds.s32  q3, q3, q5
    movi.n        a14, 0
.Lprobe_end_\sfx:
    .endm

    .macro flat_pixel off, shadow, skip
    l32i          a11, a2, PIP3D_FJ_DZDX
    l16ui         a15, a10, \off
    add           a9, a9, a11
    .if \shadow
    extui         a15, a15, 0, 15
    .endif
    srai          a11, a9, 14
    bge           a15, a11, \skip
    s16i          a11, a10, \off
    s16i          a12, a14, \off
    .endm

    .macro flat_rows plain, shadow, sfx
.Lrow_\sfx:
    srai          a11, a3, 16
    srai          a12, a4, 16
    l32i          a14, a2, PIP3D_FJ_MINX
    l32i          a13, a2, PIP3D_FJ_MAXX
    max           a11, a11, a14
    min           a12, a12, a13
    blt           a12, a11, .Lnext_\sfx

    sub           a13, a12, a11
    bgeui         a13, 4, .Lvector_\sfx
    l32i          a9, a2, PIP3D_FJ_DZDX
    l32i          a14, a2, PIP3D_FJ_DELTA
    mull          a9, a9, a11
    addx2         a10, a11, a8
    add           a9, a9, a7
    add           a14, a14, a10
    srai          a11, a9, 14
    l16ui         a15, a10, 0
    l32i          a12, a2, PIP3D_FJ_COLOR
    .ifeq \plain
    extui         a15, a15, 0, 15
    .endif
    bge           a15, a11, .Lone_\sfx
    s16i          a11, a10, 0
    s16i          a12, a14, 0
.Lone_\sfx:
    beqz          a13, .Lnext_\sfx
    flat_pixel    2, \shadow, .Ltwo_\sfx
.Ltwo_\sfx:
    beqi          a13, 1, .Lnext_\sfx
    flat_pixel    4, \shadow, .Lthree_\sfx
.Lthree_\sfx:
    beqi          a13, 2, .Lnext_\sfx
    flat_pixel    6, \shadow, .Lnext_\sfx
    j             .Lnext_\sfx

.Lvector_\sfx:
    l32i          a15, a2, PIP3D_FJ_RAMP
    srai          a14, a12, 3
    bnez          a15, .Lramp_\sfx
.Lramped_\sfx:
    srai          a13, a11, 3
    slli          a15, a13, 4
    sub           a14, a14, a13
    add           a9, a8, a15
    l32i          a10, a2, PIP3D_FJ_DELTA
    l32i          a15, a2, PIP3D_FJ_DZ8
    add           a10, a9, a10
    mull          a15, a15, a13
    l32i          a13, a2, PIP3D_FJ_TAB
    add           a15, a15, a7
    s32i          a15, a2, PIP3D_FJ_BASE
    extui         a15, a11, 0, 3
    slli          a15, a15, 4
    add           a11, a13, a15
    extui         a15, a12, 0, 3
    slli          a15, a15, 4
    add           a12, a13, a15
    addi          a12, a12, 128
    addi          a13, a2, PIP3D_FJ_RAMP
    ee.vld.128.ip q2, a13, 16
    ee.vld.128.ip q3, a13, 16
    ee.vldbc.32.ip q5, a2, 0
    .ifeq \plain
    addi          a13, a2, PIP3D_FJ_MASK
    .endif
    ee.vadds.s32  q2, q2, q5
    ee.vadds.s32  q3, q3, q5
    bnez          a14, .Lmulti_\sfx
    flat_head     \plain
    flat_mask     \plain, a11
    flat_mask     \plain, a12
    flat_tail     \plain
    j             .Lnext_\sfx
.Lmulti_\sfx:
    flat_head     \plain
    flat_mask     \plain, a11
    flat_tail     \plain
    addi          a14, a14, -1
    .if \plain
    flat_probe    \sfx
    .endif
    loopnez       a14, .Lend_\sfx
    flat_head     \plain
    flat_tail     \plain
.Lend_\sfx:
    flat_head     \plain
    flat_mask     \plain, a12
    flat_tail     \plain

.Lnext_\sfx:
    l32i          a13, a2, PIP3D_FJ_DZDY
    add           a3, a3, a5
    add           a4, a4, a6
    add           a7, a7, a13
    l32i          a13, a2, PIP3D_FJ_ROWBYTES
    l32i          a15, a2, PIP3D_FJ_ZEND
    add           a8, a8, a13
    bne           a8, a15, .Lrow_\sfx
    l32i          a15, a2, PIP3D_FJ_ZEND2
    beqz          a15, .Ldone_\sfx
    l32i          a3, a2, PIP3D_FJ_XL2
    l32i          a4, a2, PIP3D_FJ_XR2
    l32i          a5, a2, PIP3D_FJ_DXL2
    l32i          a6, a2, PIP3D_FJ_DXR2
    l32i          a7, a2, PIP3D_FJ_ZROW2
    movi.n        a13, 0
    s32i          a15, a2, PIP3D_FJ_ZEND
    s32i          a13, a2, PIP3D_FJ_ZEND2
    j             .Lrow_\sfx
.Lramp_\sfx:
    l32i          a13, a2, PIP3D_FJ_DZDX
    movi.n        a15, 0
    s32i          a15, a2, PIP3D_FJ_RAMP
    s32i          a13, a2, PIP3D_FJ_RAMP + 4
    add           a15, a13, a13
    s32i          a15, a2, PIP3D_FJ_RAMP + 8
    add           a15, a15, a13
    s32i          a15, a2, PIP3D_FJ_RAMP + 12
    add           a15, a15, a13
    s32i          a15, a2, PIP3D_FJ_RAMP + 16
    add           a15, a15, a13
    s32i          a15, a2, PIP3D_FJ_RAMP + 20
    add           a15, a15, a13
    s32i          a15, a2, PIP3D_FJ_RAMP + 24
    add           a15, a15, a13
    s32i          a15, a2, PIP3D_FJ_RAMP + 28
    j             .Lramped_\sfx
.Ldone_\sfx:
    .endm

kernel pip3d_flat_tri, IRAM_LIT, 48
    rsr           a15, sar
    s32i          a15, a1, 0
    l32i          a6, a2, PIP3D_FJ_PA
    beqz          a6, .Lbody
    l32i          a7, a2, PIP3D_FJ_PB
    l32i          a8, a2, PIP3D_FJ_PC
    lsi           f0, a6, 4
    lsi           f1, a7, 4
    lsi           f2, a8, 4
    l32i          a9, a2, PIP3D_FJ_K
    olt.s         b0, f1, f0
    mov.n         a10, a6
    mov.s         f3, f0
    movt          a6, a7, b0
    movt          a7, a10, b0
    movt.s        f0, f1, b0
    movt.s        f1, f3, b0
    olt.s         b0, f2, f1
    mov.n         a10, a7
    mov.s         f3, f1
    movt          a7, a8, b0
    movt          a8, a10, b0
    movt.s        f1, f2, b0
    movt.s        f2, f3, b0
    olt.s         b0, f1, f0
    mov.n         a10, a6
    mov.s         f3, f0
    movt          a6, a7, b0
    movt          a7, a10, b0
    movt.s        f0, f1, b0
    movt.s        f1, f3, b0

    lsi           f15, a2, PIP3D_FJ_BANDTOP
    lsi           f3, a6, 0
    lsi           f5, a8, 0
    sub.s         f0, f0, f15
    sub.s         f1, f1, f15
    sub.s         f2, f2, f15
    lsi           f4, a7, 0
    lsi           f15, a9, 0
    sub.s         f10, f3, f5
    sub.s         f12, f1, f2
    sub.s         f13, f0, f2
    sub.s         f11, f4, f5
    sub.s         f6, f0, f15
    sub.s         f7, f1, f15
    mul.s         f14, f10, f12
    sub.s         f8, f2, f15
    lsi           f9, a9, 4
    ceil.s        a10, f6, 0
    msub.s        f14, f13, f11
    ceil.s        a11, f7, 0
    ceil.s        a12, f8, 0
    sub.s         f6, f2, f0
    abs.s         f15, f14
    l32i          a13, a2, PIP3D_FJ_HEIGHT
    ssi           f14, a1, 16
    olt.s         b0, f15, f9
    olt.s         b1, f6, f9
    bt            b0, .Lculled
    bt            b1, .Lempty
    movi.n        a14, 0
    min           a15, a11, a13
    min           a12, a12, a13
    max           a10, a10, a14
    max           a11, a11, a14
    salt          a3, a10, a15
    salt          a4, a11, a12
    or            a5, a3, a4
    beqz          a5, .Lempty

    lsi           f9, a8, 8
    lsi           f15, a6, 8
    lsi           f7, a7, 8
    ssi           f9, a1, 12
    sub.s         f15, f15, f9
    sub.s         f7, f7, f9
    mul.s         f9, f15, f12
    mul.s         f12, f10, f7
    sub.s         f2, f1, f0
    msub.s        f9, f13, f7
    msub.s        f12, f15, f11
    lsi           f11, a8, 4
    lsi           f13, a2, PIP3D_FJ_BANDTOP
    sub.s         f11, f11, f13
    sub.s         f11, f11, f1
    ssi           f9, a1, 4
    ssi           f12, a1, 8
    mov.s         f7, f2

    recip0.s      f15, f14
    recip0.s      f13, f6
    const.s       f2, 1
    const.s       f9, 1
    msub.s        f2, f14, f15
    msub.s        f9, f6, f13
    recip0.s      f14, f7
    recip0.s      f6, f11
    madd.s        f15, f15, f2
    madd.s        f13, f13, f9
    const.s       f2, 1
    const.s       f9, 1
    msub.s        f2, f7, f14
    msub.s        f9, f11, f6
    lsi           f12, a1, 8
    lsi           f7, a1, 4
    madd.s        f14, f14, f2
    madd.s        f6, f6, f9

    lsi           f9, a2, PIP3D_FJ_GAIN
    mul.s         f7, f7, f15
    mul.s         f12, f12, f15
    neg.s         f10, f10
    sub.s         f11, f4, f3
    sub.s         f2, f5, f4
    mul.s         f7, f7, f9
    mul.s         f12, f12, f9
    mul.s         f10, f10, f13
    mul.s         f11, f11, f14
    mul.s         f2, f2, f6
    float.s       f13, a10, 0
    float.s       f14, a11, 0
    lsi           f15, a9, 0
    trunc.s       a13, f7, 0
    add.s         f6, f13, f15
    sub.s         f13, f13, f8
    add.s         f15, f14, f15
    sub.s         f14, f14, f8
    mul.s         f8, f7, f7
    sub.s         f6, f6, f0
    sub.s         f0, f15, f0
    sub.s         f15, f15, f1
    lsi           f1, a9, 8
    madd.s        f8, f12, f12
    lsi           f9, a2, PIP3D_FJ_GAIN
    olt.s         b0, f8, f1
    lsi           f8, a2, PIP3D_FJ_BIAS
    lsi           f1, a1, 12
    trunc.s       a14, f5, 0
    madd.s        f8, f1, f9
    float.s       f1, a14, 0
    lsi           f9, a9, 0
    sub.s         f1, f5, f1
    movi.n        a5, 0
    movt.s        f1, f5, b0
    movt          a14, a5, b0
    msub.s        f8, f1, f7
    mul.s         f9, f7, f9
    add.s         f8, f8, f9
    mov.s         f9, f8
    madd.s        f9, f12, f13
    madd.s        f8, f12, f14
    lsi           f1, a9, 12
    abs.s         f13, f9
    abs.s         f14, f8
    olt.s         b1, f13, f1
    olt.s         b2, f14, f1
    andb          b1, b1, b2
    bf            b1, .Lfallback

    s32i          a13, a2, PIP3D_FJ_DZDX
    mull          a14, a13, a14
    trunc.s       a6, f9, 0
    trunc.s       a7, f8, 0
    trunc.s       a8, f12, 0
    sub           a6, a6, a14
    sub           a7, a7, a14
    s32i          a8, a2, PIP3D_FJ_DZDY

    mov.s         f9, f3
    mov.s         f13, f3
    madd.s        f9, f11, f6
    madd.s        f13, f10, f6
    madd.s        f4, f2, f15
    madd.s        f3, f10, f0
    l32i          a9, a2, PIP3D_FJ_ROWBYTES
    l32i          a5, a2, PIP3D_FJ_ZROWS
    add.s         f10, f10, f10
    trunc.s       a8, f10, 15
    mull          a10, a10, a9
    mull          a15, a15, a9
    mull          a11, a11, a9
    mull          a12, a12, a9
    add           a10, a10, a5
    add           a15, a15, a5
    add           a11, a11, a5
    add           a12, a12, a5
    add.s         f4, f4, f4
    trunc.s       a5, f4, 15
    add.s         f3, f3, f3
    trunc.s       a9, f3, 15
    add.s         f2, f2, f2
    l32i          a13, a1, 16
    trunc.s       a14, f2, 15
    blti          a13, 1, .Lbottom_ord
    mov.n         a13, a5
    mov.n         a5, a9
    mov.n         a9, a13
    mov.n         a13, a14
    mov.n         a14, a8
    j             .Lbottom_set
.Lbottom_ord:
    mov.n         a13, a8
.Lbottom_set:
    addmi         a5, a5, 32768 - PIP3D_EDGE_OVERLAP
    addmi         a9, a9, PIP3D_EDGE_OVERLAP - 32768
    addi          a5, a5, -1
    addi          a9, a9, -1
    beqz          a3, .Lbottom_only

    s32i          a5, a2, PIP3D_FJ_XL2
    s32i          a9, a2, PIP3D_FJ_XR2
    s32i          a14, a2, PIP3D_FJ_DXL2
    s32i          a13, a2, PIP3D_FJ_DXR2
    s32i          a7, a2, PIP3D_FJ_ZROW2
    movi.n        a13, 0
    moveqz        a12, a13, a4
    s32i          a12, a2, PIP3D_FJ_ZEND2
    add.s         f9, f9, f9
    trunc.s       a5, f9, 15
    add.s         f13, f13, f13
    trunc.s       a9, f13, 15
    add.s         f11, f11, f11
    l32i          a13, a1, 16
    trunc.s       a14, f11, 15
    blti          a13, 1, .Ltop_ord
    mov.n         a13, a5
    mov.n         a5, a9
    mov.n         a9, a13
    mov.n         a13, a14
    mov.n         a14, a8
    j             .Ltop_set
.Ltop_ord:
    mov.n         a13, a8
.Ltop_set:
    addmi         a5, a5, 32768 - PIP3D_EDGE_OVERLAP
    addmi         a9, a9, PIP3D_EDGE_OVERLAP - 32768
    addi          a5, a5, -1
    addi          a9, a9, -1
    s32i          a5, a2, PIP3D_FJ_XL
    s32i          a9, a2, PIP3D_FJ_XR
    s32i          a14, a2, PIP3D_FJ_DXL
    s32i          a13, a2, PIP3D_FJ_DXR
    s32i          a6, a2, PIP3D_FJ_ZROW
    s32i          a10, a2, PIP3D_FJ_ZP
    s32i          a15, a2, PIP3D_FJ_ZEND
    j             .Lramps

.Lbottom_only:
    s32i          a5, a2, PIP3D_FJ_XL
    s32i          a9, a2, PIP3D_FJ_XR
    s32i          a14, a2, PIP3D_FJ_DXL
    s32i          a13, a2, PIP3D_FJ_DXR
    s32i          a7, a2, PIP3D_FJ_ZROW
    s32i          a11, a2, PIP3D_FJ_ZP
    s32i          a12, a2, PIP3D_FJ_ZEND
    movi.n        a13, 0
    s32i          a13, a2, PIP3D_FJ_ZEND2

.Lramps:
    l32i          a3, a2, PIP3D_FJ_DZDX
    movi.n        a4, -1
    slli          a5, a3, 3
    s32i          a4, a2, PIP3D_FJ_RAMP
    s32i          a5, a2, PIP3D_FJ_DZ8

.Lbody:
    l32i          a3, a2, PIP3D_FJ_XL
    l32i          a4, a2, PIP3D_FJ_XR
    l32i          a5, a2, PIP3D_FJ_DXL
    l32i          a6, a2, PIP3D_FJ_DXR
    l32i          a7, a2, PIP3D_FJ_ZROW
    l32i          a8, a2, PIP3D_FJ_ZP
    l32i          a15, a2, PIP3D_FJ_PROBE
    bnez          a15, .Lprobe
    addi          a13, a2, PIP3D_FJ_DZ8
    addi          a14, a2, PIP3D_FJ_COLOR
    ee.vldbc.32.ip q4, a13, 0
    ee.vldbc.16.ip q7, a14, 0
    ssai          14
    l32i          a15, a2, PIP3D_FJ_MODE
    beqz          a15, .Lplain
    flat_rows     0, 1, shadow
    j             .Lempty
.Lplain:
    flat_rows     1, 0, plain
.Lempty:
    movi.n        a2, 0
    j             .Lexit

.Lprobe:
    l32i          a15, a2, PIP3D_FJ_ZEND
    s32i          a15, a1, 4
    l32i          a15, a2, PIP3D_FJ_ZEND2
    s32i          a15, a1, 8
.Lpb_row:
    srai          a11, a3, 16
    srai          a12, a4, 16
    l32i          a14, a2, PIP3D_FJ_MINX
    l32i          a13, a2, PIP3D_FJ_MAXX
    max           a11, a11, a14
    min           a12, a12, a13
    blt           a12, a11, .Lpb_next
    l32i          a9, a2, PIP3D_FJ_DZDX
    sub           a13, a12, a11
    mull          a10, a9, a11
    addx2         a14, a11, a8
    addi          a13, a13, 1
    add           a10, a10, a7
    loopnez       a13, .Lpb_px
    l16ui         a11, a14, 0
    srai          a12, a10, 14
    extui         a11, a11, 0, 15
    add           a10, a10, a9
    blt           a11, a12, .Lvisible
    addi          a14, a14, 2
.Lpb_px:
.Lpb_next:
    l32i          a13, a2, PIP3D_FJ_DZDY
    l32i          a14, a2, PIP3D_FJ_ROWBYTES
    l32i          a15, a1, 4
    add           a3, a3, a5
    add           a4, a4, a6
    add           a7, a7, a13
    add           a8, a8, a14
    bne           a8, a15, .Lpb_row
    l32i          a15, a1, 8
    beqz          a15, .Lhidden
    s32i          a15, a1, 4
    movi.n        a15, 0
    s32i          a15, a1, 8
    l32i          a3, a2, PIP3D_FJ_XL2
    l32i          a4, a2, PIP3D_FJ_XR2
    l32i          a5, a2, PIP3D_FJ_DXL2
    l32i          a6, a2, PIP3D_FJ_DXR2
    l32i          a7, a2, PIP3D_FJ_ZROW2
    j             .Lpb_row
.Lhidden:
    movi.n        a2, 3
    j             .Lexit
.Lvisible:
    movi.n        a2, 0
    wsr.lcount    a2
    movi.n        a2, 4
    j             .Lexit
.Lculled:
    movi.n        a2, 1
    j             .Lexit

.Lfallback:
    movi.n        a2, 2
.Lexit:
    l32i          a15, a1, 0
    wsr.sar       a15
endkernel pip3d_flat_tri

#endif
