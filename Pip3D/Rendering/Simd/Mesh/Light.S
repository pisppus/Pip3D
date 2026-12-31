#include "Rendering/Simd/Asm.h"
#include "Rendering/Simd/Mesh/Light.hpp"

#if PIP3D_SIMD

    .macro light_head
    l32i          a3, a2, PIP3D_LJ_REC
    l32i          a4, a2, PIP3D_LJ_POS
    l32i          a5, a2, PIP3D_LJ_COUNT
    l32i          a6, a2, PIP3D_LJ_OUT
    l32i          a7, a2, PIP3D_LJ_ENV
    l32i          a8, a2, PIP3D_LJ_NM
    l32i          a9, a2, PIP3D_LJ_STRIDE
    .endm

    .macro face_points load, at1, at2
    l8ui          a10, a3, 0
    l8ui          a11, a3, 1
    l8ui          a12, a3, 2
    add           a3, a3, a9
    addx2         a10, a10, a10
    addx2         a11, a11, a11
    addx2         a12, a12, a12
.if \at1 == 2
    slli          a10, a10, 1
    slli          a11, a11, 1
    slli          a12, a12, 1
.endif
    add           a10, a4, a10
    add           a11, a4, a11
    add           a12, a4, a12
    \load         a13, a10, 0
    \load         a14, a10, \at1
    \load         a15, a10, \at2
    ufloat.s      f3, a13, 0
    ufloat.s      f4, a14, 0
    ufloat.s      f5, a15, 0
    \load         a13, a11, 0
    \load         a14, a11, \at1
    \load         a15, a11, \at2
    ufloat.s      f6, a13, 0
    ufloat.s      f7, a14, 0
    ufloat.s      f8, a15, 0
    \load         a13, a12, 0
    \load         a14, a12, \at1
    \load         a15, a12, \at2
    ufloat.s      f9, a13, 0
    ufloat.s      f10, a14, 0
    ufloat.s      f11, a15, 0
    sub.s         f6, f6, f3
    sub.s         f7, f7, f4
    sub.s         f8, f8, f5
    sub.s         f9, f9, f3
    sub.s         f10, f10, f4
    sub.s         f11, f11, f5
    mul.s         f0, f7, f11
    mul.s         f1, f8, f9
    mul.s         f2, f6, f10
    msub.s        f0, f8, f10
    msub.s        f1, f6, f11
    msub.s        f2, f7, f9
    .endm

    .macro oct_normal
    l16ui         a10, a3, 0
    add           a3, a3, a9
    oct_decode    PIP3D_LJ_OCT
    .endm

    .macro oct_decode scale
    extui         a11, a10, 0, 8
    srli          a10, a10, 8
    lsi           f3, a2, \scale
    ufloat.s      f0, a10, 0
    ufloat.s      f1, a11, 0
    const.s       f4, 1
    mul.s         f0, f0, f3
    mul.s         f1, f1, f3
    const.s       f6, 0
    sub.s         f0, f0, f4
    sub.s         f1, f1, f4
    abs.s         f2, f0
    abs.s         f5, f1
    sub.s         f7, f4, f2
    sub.s         f8, f4, f5
    sub.s         f2, f7, f5
    neg.s         f9, f8
    neg.s         f10, f7
    olt.s         b0, f0, f6
    movf.s        f9, f8, b0
    olt.s         b1, f1, f6
    movf.s        f10, f7, b1
    olt.s         b0, f2, f6
    movt.s        f0, f9, b0
    movt.s        f1, f10, b0
    .endm

    .macro world_normal minlen
    lsi           f3, a8, 0
    lsi           f4, a8, 4
    lsi           f5, a8, 8
    lsi           f6, a8, 12
    lsi           f7, a8, 16
    lsi           f8, a8, 20
    lsi           f9, a8, 24
    lsi           f10, a8, 28
    lsi           f11, a8, 32
    mul.s         f12, f4, f1
    mul.s         f13, f7, f1
    mul.s         f14, f10, f1
    madd.s        f12, f3, f0
    madd.s        f13, f6, f0
    madd.s        f14, f9, f0
    madd.s        f12, f5, f2
    madd.s        f13, f8, f2
    madd.s        f14, f11, f2
    mul.s         f15, f12, f12
    madd.s        f15, f13, f13
    madd.s        f15, f14, f14
    rsqrt0.s      f3, f15
    mul.s         f4, f15, f3
    const.s       f5, 3
    mul.s         f5, f5, f3
    const.s       f6, 1
    msub.s        f6, f4, f3
    lsi           f4, a2, \minlen
    maddn.s       f3, f5, f6
    olt.s         b0, f4, f15
    const.s       f5, 0
    movf.s        f3, f5, b0
    mul.s         f0, f12, f3
    mul.s         f1, f13, f3
    mul.s         f2, f14, f3
    .endm

    .macro go_if_false label
    bt            b0, .Lstay\@
    j             \label
.Lstay\@:
    .endm

    .macro unit_clamp reg, tmp
    const.s       \tmp, 0
    olt.s         b0, \reg, \tmp
    movt.s        \reg, \tmp, b0
    const.s       \tmp, 1
    olt.s         b0, \tmp, \reg
    movt.s        \reg, \tmp, b0
    .endm

    .macro light_shade
    world_normal  PIP3D_LJ_MINLEN
    lsi           f3, a7, PIP3D_LE_HEMISCALE
    lsi           f4, a7, PIP3D_LE_HEMIBASE
    lsi           f5, a7, PIP3D_LE_INVHEMI
    lsi           f6, a2, PIP3D_LJ_HEMIEPS
    madd.s        f4, f1, f3
    l32i          a10, a7, PIP3D_LE_COUNT
    const.s       f12, 0
    const.s       f13, 1
    const.s       f14, 2
    mul.s         f9, f4, f5
    beqz          a10, 3f
    lsi           f5, a7, PIP3D_LE_LX
    lsi           f7, a7, PIP3D_LE_LY
    lsi           f10, a7, PIP3D_LE_LZ
    mul.s         f8, f0, f5
    madd.s        f8, f1, f7
    lsi           f7, a7, PIP3D_LE_WRAP
    madd.s        f8, f2, f10
    lsi           f10, a2, PIP3D_LJ_DIFFEPS
    olt.s         b0, f9, f12
    movt.s        f9, f12, b0
    add.s         f8, f8, f7
    lsi           f7, a7, PIP3D_LE_INVDIFF
    olt.s         b0, f13, f9
    movt.s        f9, f13, b0
    mul.s         f11, f8, f7
    sub.s         f15, f14, f9
    mul.s         f9, f9, f9
    lsi           f3, a7, PIP3D_LE_AMBIENT
    olt.s         b0, f11, f12
    movt.s        f11, f12, b0
    mul.s         f9, f9, f15
    olt.s         b0, f13, f11
    movt.s        f11, f13, b0
    sub.s         f5, f14, f11
    mul.s         f9, f9, f6
    mul.s         f11, f11, f11
    lsi           f7, a7, PIP3D_LE_DIFFSCALE
    mul.s         f11, f11, f5
    ole.s         b0, f6, f4
    movt.s        f9, f4, b0
    mul.s         f11, f11, f10
    mul.s         f9, f9, f3
    lsi           f6, a7, PIP3D_LE_WEIGHT
    ole.s         b0, f10, f8
    movt.s        f11, f8, b0
    mov.s         f3, f9
    mov.s         f4, f9
    mul.s         f11, f11, f7
    mov.s         f5, f9
    lsi           f7, a7, PIP3D_LE_LR
    lsi           f8, a7, PIP3D_LE_LG
    mul.s         f11, f11, f6
    lsi           f6, a7, PIP3D_LE_LB
    madd.s        f3, f11, f7
    madd.s        f4, f11, f8
    madd.s        f5, f11, f6
    addi          a10, a10, -1
    mov           a11, a7
    beqz          a10, 5f
2:
    addi          a11, a11, 4
    lsi           f6, a11, PIP3D_LE_LX
    lsi           f7, a11, PIP3D_LE_LY
    lsi           f8, a11, PIP3D_LE_LZ
    mul.s         f9, f0, f6
    lsi           f6, a7, PIP3D_LE_WRAP
    madd.s        f9, f1, f7
    lsi           f7, a7, PIP3D_LE_INVDIFF
    madd.s        f9, f2, f8
    lsi           f8, a2, PIP3D_LJ_DIFFEPS
    add.s         f9, f9, f6
    mul.s         f10, f9, f7
    olt.s         b0, f10, f12
    movt.s        f10, f12, b0
    olt.s         b0, f13, f10
    movt.s        f10, f13, b0
    sub.s         f11, f14, f10
    mul.s         f10, f10, f10
    lsi           f6, a7, PIP3D_LE_DIFFSCALE
    lsi           f7, a11, PIP3D_LE_WEIGHT
    mul.s         f10, f10, f11
    mul.s         f10, f10, f8
    ole.s         b0, f8, f9
    movt.s        f10, f9, b0
    mul.s         f10, f10, f6
    lsi           f6, a11, PIP3D_LE_LR
    lsi           f8, a11, PIP3D_LE_LG
    mul.s         f10, f10, f7
    lsi           f7, a11, PIP3D_LE_LB
    madd.s        f3, f10, f6
    madd.s        f4, f10, f8
    madd.s        f5, f10, f7
    addi          a10, a10, -1
    bnez          a10, 2b
    j             5f
3:
    olt.s         b0, f9, f12
    movt.s        f9, f12, b0
    olt.s         b0, f13, f9
    movt.s        f9, f13, b0
    sub.s         f15, f14, f9
    mul.s         f9, f9, f9
    lsi           f3, a7, PIP3D_LE_AMBIENT
    mul.s         f9, f9, f15
    mul.s         f9, f9, f6
    ole.s         b0, f6, f4
    movt.s        f9, f4, b0
    mul.s         f9, f9, f3
    mov.s         f3, f9
    mov.s         f4, f9
    mov.s         f5, f9
5:
    lsi           f6, a2, PIP3D_LJ_BASE
    lsi           f7, a2, PIP3D_LJ_BASE + 4
    lsi           f8, a2, PIP3D_LJ_BASE + 8
    mul.s         f3, f6, f3
    mul.s         f4, f7, f4
    mul.s         f5, f8, f5
    lsi           f6, a7, PIP3D_LE_KNEE
    const.s       f15, 1
    add.s         f9, f6, f3
    add.s         f10, f6, f4
    add.s         f11, f6, f5
    const.s       f7, 1
    recip0.s      f12, f9
    recip0.s      f13, f10
    recip0.s      f14, f11
    const.s       f8, 1
    msub.s        f15, f9, f12
    msub.s        f7, f10, f13
    msub.s        f8, f11, f14
    lsi           f6, a7, PIP3D_LE_EXPOSURE
    madd.s        f12, f12, f15
    madd.s        f13, f13, f7
    madd.s        f14, f14, f8
    mul.s         f3, f3, f6
    mul.s         f4, f4, f6
    mul.s         f5, f5, f6
    lsi           f6, a2, PIP3D_LJ_LUM
    lsi           f7, a2, PIP3D_LJ_LUM + 4
    mul.s         f3, f3, f12
    mul.s         f4, f4, f13
    mul.s         f5, f5, f14
    lsi           f8, a2, PIP3D_LJ_LUM + 8
    mul.s         f9, f3, f6
    lsi           f6, a7, PIP3D_LE_SAT
    madd.s        f9, f4, f7
    madd.s        f9, f5, f8
    lsi           f7, a2, PIP3D_LJ_SCALE
    sub.s         f10, f3, f9
    sub.s         f11, f4, f9
    sub.s         f12, f5, f9
    lsi           f8, a2, PIP3D_LJ_SCALE + 4
    madd.s        f3, f10, f6
    madd.s        f4, f11, f6
    madd.s        f5, f12, f6
    lsi           f9, a2, PIP3D_LJ_SCALE + 8
    const.s       f10, 3
    const.s       f11, 3
    const.s       f12, 3
    madd.s        f10, f3, f7
    madd.s        f11, f4, f8
    madd.s        f12, f5, f9
    movi          a14, 0
    trunc.s       a10, f10, 0
    trunc.s       a11, f11, 0
    trunc.s       a12, f12, 0
    .endm

    .macro store_565
    movi          a13, 31
    movi          a15, 63
    max           a10, a10, a14
    max           a11, a11, a14
    max           a12, a12, a14
    min           a10, a10, a13
    min           a11, a11, a15
    min           a12, a12, a13
    bne           a10, a12, 7f
    bgeui         a10, 7, 7f
    sub           a13, a11, a10
    sub           a13, a13, a10
    addi          a13, a13, 1
    bltui         a13, 3, 6f
    bnez          a10, 7f
    bgeui         a11, 4, 7f
    movi          a11, 0
    j             7f
6:
    add           a11, a10, a10
7:
    slli          a10, a10, 11
    slli          a11, a11, 5
    or            a10, a10, a11
    or            a10, a10, a12
    movi          a13, -1
    extui         a13, a13, 0, 16
    movi          a15, -33
    sub           a13, a10, a13
    moveqz        a10, a15, a13
    s16i          a10, a6, 0
    addi          a6, a6, 2
    .endm

    .macro store_at_a6
    movi          a13, 1023
    max           a10, a10, a14
    max           a11, a11, a14
    max           a12, a12, a14
    min           a10, a10, a13
    min           a11, a11, a13
    min           a12, a12, a13
    slli          a11, a11, 10
    slli          a12, a12, 20
    or            a10, a10, a11
    or            a10, a10, a12
    s32i          a10, a6, 0
    .endm

    .macro store_101010
    movi          a13, 1023
    max           a10, a10, a14
    max           a11, a11, a14
    max           a12, a12, a14
    min           a10, a10, a13
    min           a11, a11, a13
    min           a12, a12, a13
    slli          a11, a11, 10
    slli          a12, a12, 20
    or            a10, a10, a11
    or            a10, a10, a12
    s32i          a10, a6, 0
    addi          a6, a6, 4
    .endm

kernel pip3d_light_view, FLASH, 64
    l32i          a3, a2, PIP3D_SV_PAIRS
    l32i          a4, a2, PIP3D_SV_COUNT
    l32i          a8, a2, PIP3D_SV_NM
    l32i          a9, a2, PIP3D_SV_XF
    beqz          a4, 99f
1:
    l16ui         a12, a3, 0
    l32i          a14, a2, 4
    extui         a13, a12, 8, 8
    mull          a14, a14, a13
    l32i          a15, a2, 0
    add           a14, a14, a15
    l16ui         a10, a14, 0
    lsi           f3, a2, 136
    extui         a11, a10, 0, 8
    srli          a10, a10, 8
    ufloat.s      f0, a10, 0
    ufloat.s      f1, a11, 0
    const.s       f4, 1
    const.s       f6, 0
    mul.s         f0, f0, f3
    mul.s         f1, f1, f3
    lsi           f3, a8, 0
    lsi           f11, a8, 32
    sub.s         f0, f0, f4
    sub.s         f1, f1, f4
    l32i          a14, a2, 24
    addx4         a13, a13, a14
    abs.s         f2, f0
    sub.s         f7, f4, f2
    abs.s         f5, f1
    sub.s         f8, f4, f5
    olt.s         b0, f0, f6
    sub.s         f2, f7, f5
    neg.s         f10, f7
    neg.s         f9, f8
    movf.s        f9, f8, b0
    olt.s         b1, f1, f6
    movf.s        f10, f7, b1
    olt.s         b0, f2, f6
    lsi           f4, a8, 4
    movt.s        f1, f10, b0
    mul.s         f12, f4, f1
    lsi           f7, a8, 16
    movt.s        f0, f9, b0
    mul.s         f13, f7, f1
    madd.s        f12, f3, f0
    lsi           f5, a8, 8
    lsi           f6, a8, 12
    lsi           f10, a8, 28
    madd.s        f13, f6, f0
    mul.s         f14, f10, f1
    madd.s        f12, f5, f2
    lsi           f8, a8, 20
    lsi           f9, a8, 24
    madd.s        f13, f8, f2
    madd.s        f14, f9, f0
    mul.s         f15, f12, f12
    const.s       f5, 3
    const.s       f6, 1
    madd.s        f14, f11, f2
    madd.s        f15, f13, f13
    extui         a12, a12, 0, 8
    l32i          a14, a2, 12
    mull          a12, a12, a14
    madd.s        f15, f14, f14
    l32i          a15, a2, 8
    addi          a3, a3, 2
    add           a12, a12, a15
    rsqrt0.s      f3, f15
    mul.s         f4, f15, f3
    mul.s         f5, f5, f3
    msub.s        f6, f4, f3
    lsi           f4, a2, 156
    olt.s         b0, f4, f15
    maddn.s       f3, f5, f6
    const.s       f5, 0
    movf.s        f3, f5, b0
    mul.s         f0, f12, f3
    mul.s         f1, f13, f3
    mul.s         f2, f14, f3
    beqi          a14, 3, 2f
    l16ui         a14, a12, 0
    l16ui         a15, a12, 2
    l16ui         a12, a12, 4
    j             3f
2:
    l8ui          a14, a12, 0
    l8ui          a15, a12, 1
    l8ui          a12, a12, 2
3:
    ufloat.s      f9, a14, 0
    lsi           f12, a9, 0
    ufloat.s      f10, a15, 0
    lsi           f13, a9, 4
    mul.s         f3, f12, f9
    lsi           f12, a9, 12
    ufloat.s      f11, a12, 0
    mul.s         f4, f13, f9
    madd.s        f3, f12, f10
    lsi           f14, a9, 8
    lsi           f13, a9, 16
    lsi           f12, a9, 24
    mul.s         f5, f14, f9
    madd.s        f4, f13, f10
    madd.s        f3, f12, f11
    lsi           f14, a9, 20
    lsi           f13, a9, 28
    lsi           f12, a9, 36
    madd.s        f5, f14, f10
    madd.s        f4, f13, f11
    add.s         f3, f3, f12
    lsi           f14, a9, 32
    lsi           f13, a9, 40
    lsi           f12, a2, 48
    madd.s        f5, f14, f11
    add.s         f4, f4, f13
    ssi           f3, a1, 0
    sub.s         f3, f12, f3
    lsi           f14, a9, 44
    lsi           f13, a2, 52
    add.s         f5, f5, f14
    ssi           f4, a1, 4
    sub.s         f4, f13, f4
    mul.s         f15, f3, f3
    lsi           f14, a2, 56
    ssi           f5, a1, 8
    sub.s         f5, f14, f5
    madd.s        f15, f4, f4
    const.s       f14, 3
    const.s       f10, 1
    const.s       f11, 0
    madd.s        f15, f5, f5
    l32i          a5, a2, 40
    l32i          a6, a2, 44
    rsqrt0.s      f12, f15
    mul.s         f13, f15, f12
    mul.s         f14, f14, f12
    msub.s        f10, f13, f12
    lsi           f13, a2, 152
    olt.s         b0, f13, f15
    maddn.s       f12, f14, f10
    const.s       f14, 0
    lsi           f10, a2, 140
    movf.s        f12, f14, b0
    mul.s         f3, f3, f12
    mul.s         f4, f4, f12
    mul.s         f5, f5, f12
    const.s       f12, 2
    mul.s         f9, f0, f3
    madd.s        f9, f1, f4
    madd.s        f9, f2, f5
    mul.s         f10, f9, f10
    ssi           f9, a1, 28
    lsi           f9, a2, 72
    olt.s         b0, f10, f11
    movt.s        f10, f11, b0
    const.s       f11, 1
    olt.s         b0, f11, f10
    movt.s        f10, f11, b0
    mul.s         f12, f12, f10
    lsi           f11, a2, 144
    sub.s         f11, f11, f12
    mul.s         f12, f10, f10
    lsi           f10, a2, 76
    madd.s        f10, f1, f9
    mul.s         f12, f12, f11
    lsi           f11, a2, 92
    const.s       f9, 0
    mul.s         f13, f10, f11
    const.s       f11, 0
    ssi           f12, a1, 12
    lsi           f12, a2, 100
    olt.s         b0, f13, f11
    movt.s        f13, f11, b0
    const.s       f11, 1
    olt.s         b0, f11, f13
    movt.s        f13, f11, b0
    const.s       f11, 2
    sub.s         f11, f11, f13
    mul.s         f13, f13, f13
    ole.s         b0, f12, f10
    ssi           f9, a1, 16
    ssi           f9, a1, 20
    mul.s         f13, f13, f11
    lsi           f11, a2, 80
    ssi           f9, a1, 24
    mul.s         f13, f13, f12
    movt.s        f13, f10, b0
    mul.s         f6, f13, f11
    mov.s         f7, f6
    mov.s         f8, f6
    beqz          a6, 50f
4:
    l32i          a14, a5, 36
    lsi           f9, a5, 0
    lsi           f10, a5, 4
    lsi           f11, a5, 8
    lsi           f15, a5, 12
    beqz          a14, 6f
    lsi           f12, a1, 0
    lsi           f13, a1, 4
    lsi           f14, a1, 8
    sub.s         f9, f9, f12
    sub.s         f10, f10, f13
    sub.s         f11, f11, f14
    mul.s         f12, f9, f9
    madd.s        f12, f10, f10
    madd.s        f12, f11, f11
    bnei          a14, 1, 5f
    lsi           f13, a5, 28
    ole.s         b0, f12, f13
    go_if_false   49f
5:
    lsi           f13, a2, PIP3D_SV_TINY
    olt.s         b0, f13, f12
    bf            b0, 6f
    ssi           f12, a1, 32
    rsqrt0.s      f13, f12
    mul.s         f14, f12, f13
    const.s       f15, 3
    mul.s         f15, f15, f13
    const.s       f12, 1
    msub.s        f12, f14, f13
    maddn.s       f13, f15, f12
    mul.s         f9, f9, f13
    mul.s         f10, f10, f13
    mul.s         f11, f11, f13
    lsi           f15, a5, 12
    bnei          a14, 1, 6f
    lsi           f12, a1, 32
    lsi           f13, a5, 32
    mul.s         f12, f12, f13
    const.s       f13, 1
    add.s         f12, f13, f12
    recip0.s      f13, f12
    const.s       f14, 1
    msub.s        f14, f12, f13
    madd.s        f13, f13, f14
    mul.s         f15, f15, f13
6:
    const.s       f12, 0
    olt.s         b0, f12, f15
    go_if_false   49f
    mul.s         f12, f0, f9
    madd.s        f12, f1, f10
    madd.s        f12, f2, f11
    ssi           f12, a1, 36
    lsi           f13, a2, PIP3D_SV_WRAP
    add.s         f13, f12, f13
    lsi           f14, a2, PIP3D_SV_INVDIFF
    mul.s         f14, f13, f14
    unit_clamp    f14, f12
    const.s       f12, 2
    sub.s         f12, f12, f14
    mul.s         f14, f14, f14
    mul.s         f14, f14, f12
    lsi           f12, a2, PIP3D_SV_DIFFEPS
    mul.s         f14, f14, f12
    ole.s         b0, f12, f13
    movt.s        f14, f13, b0
    lsi           f12, a2, PIP3D_SV_DIFFSCALE
    mul.s         f14, f14, f12
    mul.s         f14, f14, f15
    lsi           f12, a5, 16
    lsi           f13, a5, 20
    madd.s        f6, f14, f12
    lsi           f12, a5, 24
    madd.s        f7, f14, f13
    madd.s        f8, f14, f12
    l32i          a14, a2, PIP3D_SV_SPEC
    beqz          a14, 49f
    lsi           f12, a1, 36
    const.s       f13, 0
    olt.s         b0, f13, f12
    go_if_false   49f
    lsi           f14, a1, 12
    olt.s         b0, f13, f14
    go_if_false   49f
    add.s         f9, f9, f3
    add.s         f10, f10, f4
    add.s         f11, f11, f5
    mul.s         f12, f9, f9
    madd.s        f12, f10, f10
    madd.s        f12, f11, f11
    lsi           f13, a2, PIP3D_SV_HALFMIN
    olt.s         b0, f13, f12
    go_if_false   49f
    ssi           f15, a1, 40
    rsqrt0.s      f13, f12
    mul.s         f14, f12, f13
    const.s       f15, 3
    mul.s         f15, f15, f13
    const.s       f12, 1
    msub.s        f12, f14, f13
    maddn.s       f13, f15, f12
    mul.s         f12, f0, f9
    madd.s        f12, f1, f10
    madd.s        f12, f2, f11
    mul.s         f12, f12, f13
    const.s       f13, 0
    olt.s         b0, f13, f12
    go_if_false   49f
    lsi           f13, a2, PIP3D_SV_TABLEMAX
    mul.s         f14, f12, f13
    const.s       f15, 1
    ole.s         b0, f15, f12
    movt.s        f14, f13, b0
    trunc.s       a15, f14, 0
    float.s       f13, a15, 0
    sub.s         f14, f14, f13
    addx4         a15, a15, a14
    lsi           f12, a15, 0
    lsi           f13, a15, 4
    sub.s         f13, f13, f12
    madd.s        f12, f13, f14
    lsi           f13, a1, 40
    mul.s         f12, f12, f13
    lsi           f13, a1, 12
    mul.s         f12, f12, f13
    lsi           f13, a1, 16
    lsi           f14, a5, 16
    lsi           f15, a1, 20
    lsi           f9, a5, 20
    lsi           f10, a1, 24
    lsi           f11, a5, 24
    madd.s        f13, f12, f14
    madd.s        f15, f12, f9
    madd.s        f10, f12, f11
    ssi           f13, a1, 16
    ssi           f15, a1, 20
    ssi           f10, a1, 24
49:
    addi          a5, a5, PIP3D_SL_SIZE
    addi          a6, a6, -1
    bnez          a6, 4b
50:
    lsi           f12, a1, 28
    const.s       f13, 0
    olt.s         b0, f12, f13
    movt.s        f12, f13, b0
    const.s       f13, 1
    sub.s         f13, f13, f12
    mul.s         f13, f13, f13
    lsi           f12, a2, PIP3D_SV_RIM
    mul.s         f13, f13, f12
    lsi           f12, a2, PIP3D_SV_AMBIENT
    mul.s         f13, f13, f12
    add.s         f6, f6, f13
    add.s         f7, f7, f13
    add.s         f8, f8, f13
    lsi           f9, a2, PIP3D_SV_BASE
    lsi           f10, a2, PIP3D_SV_BASE + 4
    lsi           f11, a2, PIP3D_SV_BASE + 8
    mul.s         f6, f9, f6
    mul.s         f7, f10, f7
    mul.s         f8, f11, f8
    lsi           f9, a1, 16
    lsi           f10, a1, 20
    lsi           f11, a1, 24
    add.s         f6, f6, f9
    add.s         f7, f7, f10
    add.s         f8, f8, f11
    lsi           f9, a2, PIP3D_SV_KNEE
    const.s       f3, 1
    add.s         f10, f9, f6
    add.s         f11, f9, f7
    add.s         f12, f9, f8
    const.s       f4, 1
    recip0.s      f13, f10
    recip0.s      f14, f11
    recip0.s      f15, f12
    const.s       f5, 1
    msub.s        f3, f10, f13
    msub.s        f4, f11, f14
    msub.s        f5, f12, f15
    lsi           f9, a2, PIP3D_SV_EXPOSURE
    madd.s        f13, f13, f3
    madd.s        f14, f14, f4
    madd.s        f15, f15, f5
    mul.s         f6, f6, f9
    mul.s         f7, f7, f9
    mul.s         f8, f8, f9
    lsi           f9, a2, PIP3D_SV_LUM
    lsi           f10, a2, PIP3D_SV_LUM + 4
    mul.s         f6, f6, f13
    mul.s         f7, f7, f14
    mul.s         f8, f8, f15
    lsi           f11, a2, PIP3D_SV_LUM + 8
    mul.s         f12, f6, f9
    lsi           f9, a2, PIP3D_SV_SAT
    madd.s        f12, f7, f10
    madd.s        f12, f8, f11
    sub.s         f13, f6, f12
    sub.s         f14, f7, f12
    sub.s         f15, f8, f12
    lsi           f10, a2, PIP3D_SV_SCALE
    madd.s        f6, f13, f9
    madd.s        f7, f14, f9
    madd.s        f8, f15, f9
    const.s       f13, 3
    const.s       f14, 3
    const.s       f15, 3
    madd.s        f13, f6, f10
    madd.s        f14, f7, f10
    madd.s        f15, f8, f10
    movi          a14, 0
    trunc.s       a10, f13, 0
    trunc.s       a11, f14, 0
    trunc.s       a12, f15, 0
    mov           a6, a13
    store_at_a6
    addi          a4, a4, -1
    beqz          a4, 99f
    j             1b
99:
endkernel pip3d_light_view

    .macro box_axis a, r, p
    abs.s         f14, \r
    lsi           f15, a2, PIP3D_EJ_EPS
    olt.s         b0, f15, f14
    bf            b0, .Lskip\@
    recip0.s      f14, \r
    const.s       f15, 1
    msub.s        f15, \r, f14
    madd.s        f14, f14, f15
    lsi           f15, a14, 12 + 4 * \a
    const.s       f6, 0
    olt.s         b0, f6, \r
    neg.s         f6, f15
    movt.s        f6, f15, b0
    lsi           f15, a14, 4 * \a
    add.s         f6, f15, f6
    sub.s         f6, f6, \p
    mul.s         f6, f6, f14
    const.s       f14, 0
    olt.s         b0, f14, f6
    bf            b0, .Lskip\@
    olt.s         b0, f6, f13
    movt.s        f13, f6, b0
.Lskip\@:
    .endm

    .macro box_move a, r, p
    lsi           f14, a14, 24 + 4 * \a
    mov.s         f15, \p
    madd.s        f15, \r, f13
    sub.s         \r, f15, f14
    .endm

kernel pip3d_env_view, FLASH, 32
    rsr           a5, sar
    s32i          a5, a1, 0
    l32i          a3, a2, PIP3D_EJ_PAIRS
    l32i          a4, a2, PIP3D_EJ_COUNT
    l32i          a6, a2, PIP3D_EJ_STRIDE
    l32i          a7, a2, PIP3D_EJ_WHITE
    l32i          a8, a2, PIP3D_EJ_NM
    l32i          a9, a2, PIP3D_EJ_XF
    beqz          a4, 99f
1:
    l16ui         a12, a3, 0
    addi          a3, a3, 2
    extui         a13, a12, 8, 8
    extui         a12, a12, 0, 8
    l32i          a15, a2, PIP3D_EJ_ATTR
    mull          a14, a6, a13
    add           a14, a14, a15
    l16ui         a10, a14, 0
    l32i          a14, a2, PIP3D_EJ_OUT
    addx2         a13, a13, a14
    oct_decode    PIP3D_EJ_OCT
    world_normal  PIP3D_EJ_NORMMIN
    l32i          a14, a2, PIP3D_EJ_POSREC
    l32i          a15, a2, PIP3D_EJ_POS
    mull          a12, a12, a14
    add           a12, a12, a15
    beqi          a14, 3, 2f
    l16ui         a14, a12, 0
    l16ui         a15, a12, 2
    l16ui         a12, a12, 4
    j             3f
2:
    l8ui          a14, a12, 0
    l8ui          a15, a12, 1
    l8ui          a12, a12, 2
3:
    ufloat.s      f9, a14, 0
    ufloat.s      f10, a15, 0
    ufloat.s      f11, a12, 0
    lsi           f12, a9, 0
    lsi           f13, a9, 4
    lsi           f14, a9, 8
    mul.s         f3, f12, f9
    mul.s         f4, f13, f9
    mul.s         f5, f14, f9
    lsi           f12, a9, 12
    lsi           f13, a9, 16
    lsi           f14, a9, 20
    madd.s        f3, f12, f10
    madd.s        f4, f13, f10
    madd.s        f5, f14, f10
    lsi           f12, a9, 24
    lsi           f13, a9, 28
    lsi           f14, a9, 32
    madd.s        f3, f12, f11
    madd.s        f4, f13, f11
    madd.s        f5, f14, f11
    lsi           f12, a9, 36
    lsi           f13, a9, 40
    lsi           f14, a9, 44
    add.s         f3, f3, f12
    add.s         f4, f4, f13
    add.s         f5, f5, f14
    lsi           f6, a2, PIP3D_EJ_CAM
    lsi           f7, a2, PIP3D_EJ_CAM + 4
    lsi           f8, a2, PIP3D_EJ_CAM + 8
    sub.s         f6, f6, f3
    sub.s         f7, f7, f4
    sub.s         f8, f8, f5
    mul.s         f9, f0, f6
    madd.s        f9, f1, f7
    madd.s        f9, f2, f8
    add.s         f9, f9, f9
    mul.s         f10, f9, f0
    mul.s         f11, f9, f1
    mul.s         f12, f9, f2
    sub.s         f10, f10, f6
    sub.s         f11, f11, f7
    sub.s         f12, f12, f8
    l32i          a14, a2, PIP3D_EJ_BOX
    beqz          a14, 30f
    lsi           f13, a2, PIP3D_EJ_BIG
    box_axis      0, f10, f3
    box_axis      1, f11, f4
    box_axis      2, f12, f5
    lsi           f14, a2, PIP3D_EJ_BIG29
    olt.s         b0, f13, f14
    bf            b0, 30f
    box_move      0, f10, f3
    box_move      1, f11, f4
    box_move      2, f12, f5
30:
    abs.s         f6, f10
    abs.s         f7, f11
    abs.s         f8, f12
    const.s       f9, 0
    ole.s         b0, f7, f6
    bf            b0, 31f
    ole.s         b0, f8, f6
    bf            b0, 31f
    olt.s         b0, f9, f10
    movi          a14, 1
    movi          a15, 0
    movt          a14, a15, b0
    neg.s         f13, f12
    mov.s         f14, f12
    movt.s        f14, f13, b0
    neg.s         f15, f11
    j             33f
31:
    ole.s         b0, f8, f7
    bf            b0, 32f
    olt.s         b0, f9, f11
    movi          a14, 3
    movi          a15, 2
    movt          a14, a15, b0
    mov.s         f14, f10
    neg.s         f13, f12
    mov.s         f15, f12
    movf.s        f15, f13, b0
    mov.s         f6, f7
    j             33f
32:
    olt.s         b0, f9, f12
    movi          a14, 5
    movi          a15, 4
    movt          a14, a15, b0
    neg.s         f13, f10
    mov.s         f14, f10
    movf.s        f14, f13, b0
    neg.s         f15, f11
    mov.s         f6, f8
33:
    lsi           f7, a2, PIP3D_EJ_TINY
    olt.s         b0, f7, f6
    movf.s        f6, f7, b0
    recip0.s      f7, f6
    const.s       f8, 1
    msub.s        f8, f6, f7
    madd.s        f7, f7, f8
    const.s       f8, 3
    mul.s         f7, f8, f7
    const.s       f9, 3
    const.s       f10, 3
    madd.s        f9, f14, f7
    madd.s        f10, f15, f7
    unit_clamp    f9, f11
    unit_clamp    f10, f11
    lsi           f11, a2, PIP3D_EJ_SIZE
    mul.s         f9, f9, f11
    mul.s         f10, f10, f11
    trunc.s       a10, f9, 0
    trunc.s       a11, f10, 0
    l32i          a15, a2, PIP3D_EJ_LAST
    minu          a10, a10, a15
    minu          a11, a11, a15
    l32i          a15, a2, PIP3D_EJ_SHIFT
    ssl           a15
    sll           a11, a11
    or            a10, a10, a11
    sll           a14, a14
    sll           a14, a14
    add           a10, a10, a14
    l32i          a15, a2, PIP3D_EJ_DATA
    addx2         a10, a10, a15
    l16ui         a10, a10, 0
    bnez          a7, 40f
    extui         a11, a10, 11, 5
    extui         a12, a10, 5, 6
    extui         a10, a10, 0, 5
    ufloat.s      f6, a11, 0
    ufloat.s      f7, a12, 0
    ufloat.s      f8, a10, 0
    lsi           f9, a2, PIP3D_EJ_MUL
    lsi           f10, a2, PIP3D_EJ_MUL + 4
    lsi           f11, a2, PIP3D_EJ_MUL + 8
    mul.s         f6, f6, f9
    mul.s         f7, f7, f10
    mul.s         f8, f8, f11
    unit_clamp    f6, f9
    unit_clamp    f7, f9
    unit_clamp    f8, f9
    lsi           f9, a2, PIP3D_EJ_FIVE
    lsi           f10, a2, PIP3D_EJ_SIX
    const.s       f12, 3
    const.s       f13, 3
    const.s       f14, 3
    madd.s        f12, f6, f9
    madd.s        f13, f7, f10
    madd.s        f14, f8, f9
    trunc.s       a10, f12, 0
    trunc.s       a11, f13, 0
    trunc.s       a12, f14, 0
    slli          a10, a10, 11
    slli          a11, a11, 5
    or            a10, a10, a11
    or            a10, a10, a12
40:
    movi          a14, -1
    extui         a14, a14, 0, 16
    bne           a10, a14, 41f
    addi          a10, a10, -1
41:
    s16i          a10, a13, 0
    addi          a4, a4, -1
    beqz          a4, 99f
    j             1b
99:
    l32i          a5, a1, 0
    wsr.sar       a5
endkernel pip3d_env_view

kernel pip3d_light_faces8, FLASH, 16
    light_head
    beqz          a5, 9f
1:
    face_points   l8ui, 1, 2
    light_shade
    store_565
    addi          a5, a5, -1
    beqz          a5, 9f
    j             1b
9:
endkernel pip3d_light_faces8

kernel pip3d_light_faces16, FLASH, 16
    light_head
    beqz          a5, 9f
1:
    face_points   l16ui, 2, 4
    light_shade
    store_565
    addi          a5, a5, -1
    beqz          a5, 9f
    j             1b
9:
endkernel pip3d_light_faces16

kernel pip3d_light_normals, FLASH, 16
    light_head
    beqz          a5, 9f
1:
    oct_normal
    light_shade
    store_101010
    addi          a5, a5, -1
    beqz          a5, 9f
    j             1b
9:
endkernel pip3d_light_normals

#endif
