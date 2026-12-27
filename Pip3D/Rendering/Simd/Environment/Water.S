#include "Rendering/Simd/Asm.h"
#include "Rendering/Simd/Environment/Water.hpp"

#if PIP3D_SIMD

    .macro splat v
    .rept 8
    .short \v
    .endr
    .endm

    .section .rodata.pip3d_water, "a", @progbits
    .align 16
pip3d_water_k:
    .short 0, 1, 2, 3, 4, 5, 6, 7
    splat         0x7FFF
    splat         0x7FFE
    splat         32
    splat         64
    splat         8
    splat         0x7C0
    splat         0x7E0
    splat         2047
    splat         255
    splat         -255
    splat         256
    splat         16
    splat         0x1F
    splat         0xF800
    splat         0x8000
    splat         16384

    .set K_IOTA, 0
    .set K_7FFF, 16
    .set K_7FFE, 32
    .set K_32, 48
    .set K_64, 64
    .set K_8, 80
    .set K_7C0, 96
    .set K_7E0, 112
    .set K_2047, 128
    .set K_255, 144
    .set K_N255, 160
    .set K_256, 176
    .set K_16, 192
    .set K_1F, 208
    .set K_F800, 224
    .set K_8000, 240
    .set K_16384, 256

    .set F_D, 0
    .set F_ZM, 16
    .set F_PASS, 32
    .set F_X, 48
    .set F_SH, 64
    .set F_TMP, 64
    .set F_T, 80
    .set F_X1, 80
    .set F_ZD, 96
    .set F_SEQ, 112
    .set F_SAR, 252
    .set F2_XEND, 224
    .set F2_GXA, 228
    .set F2_GXB, 232
    .set F_H, 1280

    .macro kvec q, off
    movi          a12, pip3d_water_k + \off
    ee.vld.128.ip \q, a12, 0
    .endm

    .macro rowvec q, off
    addi          a12, a4, \off
    ee.vldbc.16   \q, a12
    .endm

    .macro putk off
    kvec          q1, \off
    ee.vst.128.ip q1, a14, 16
    .endm

    .macro putrow off
    rowvec        q1, \off
    ee.vst.128.ip q1, a14, 16
    .endm

    .macro putdith off, dq
    rowvec        q1, \off
    ee.vadds.s16  q1, q1, \dq
    ee.vst.128.ip q1, a14, 16
    .endm

    .macro putscalar ar
    s16i          \ar, a1, F_TMP
    addi          a12, a1, F_TMP
    ee.vldbc.16   q1, a12
    ee.vst.128.ip q1, a14, 16
    .endm

    .macro scratch op, q, off
    addi          a12, a1, \off
    ee.\op\().128.ip \q, a12, 0
    .endm

    .macro shadd qa
    ssai          15
    ee.vld.128.ip q1, a13, 16
    ee.vmul.s16   q1, \qa, q1
    scratch       vld, q4, F_SH
    ee.vadds.s16  q4, q4, q1
    scratch       vst, q4, F_SH
    ssai          0
    .endm

    .macro wave0 glint
    ee.vld.128.ip q1, a8, 16
    ee.vadds.s16.ld.incp q2, a8, q1, q0, q1
    ssai          0
    ee.vmul.u16.ld.incp q3, a8, q1, q1, q2
    ee.vld.128.ip q4, a8, 16
    ee.vsubs.s16.ld.incp q5, a8, q2, q6, q1
    ee.vmax.s16.ld.incp q7, a8, q2, q1, q2
    ee.vmulas.s16.qacc q2, q3
    ee.vmulas.s16.qacc q5, q7
    ssai          15
    ee.vmul.s16   q4, q2, q4
    .if \glint
    ee.vld.128.ip q5, a13, 16
    ee.vld.128.ip q7, a13, 16
    ee.vmul.s16   q7, q2, q7
    ee.vadds.s16  q5, q5, q7
    scratch       vst, q5, F_SH
    .endif
    scratch       vst, q0, F_X
    ssai          0
    ee.vadds.s16  q0, q0, q4
    .endm

    .macro pair glint
    ee.vld.128.ip q1, a8, 16
    ee.vld.128.ip q4, a8, 16
    ee.vadds.s16.ld.incp q2, a8, q1, q0, q1
    ee.vadds.s16.ld.incp q5, a8, q4, q0, q4
    ee.vmul.u16.ld.incp q3, a8, q1, q1, q2
    ee.vmul.u16.ld.incp q7, a8, q4, q4, q5
    ee.vsubs.s16  q2, q6, q1
    ee.vsubs.s16  q5, q6, q4
    ee.vmax.s16   q2, q1, q2
    ee.vmax.s16   q5, q4, q5
    ee.vmulas.s16.qacc q2, q3
    ee.vmulas.s16.qacc q5, q7
    .if \glint
    shadd         q2
    shadd         q5
    .endif
    .endm

    .macro single glint
    ee.vld.128.ip q1, a8, 16
    ee.vadds.s16.ld.incp q2, a8, q1, q0, q1
    ee.vmul.u16.ld.incp q3, a8, q1, q1, q2
    ee.vsubs.s16  q2, q6, q1
    ee.vmax.s16   q2, q1, q2
    ee.vmulas.s16.qacc q2, q3
    .if \glint
    shadd         q2
    .endif
    .endm

    .macro genwave glint
    ee.vld.128.ip q1, a8, 16
    ee.vadds.s16.ld.incp q2, a8, q1, q0, q1
    ee.vmul.u16.ld.incp q3, a8, q1, q1, q2
    ee.vld.128.ip q4, a8, 16
    ee.vsubs.s16  q2, q6, q1
    ee.vmax.s16   q2, q1, q2
    ee.vmulas.s16.qacc q2, q3
    ssai          15
    ee.vmul.s16   q4, q2, q4
    .if \glint
    ee.vld.128.ip q5, a13, 16
    ee.vmul.s16   q5, q2, q5
    scratch       vld, q7, F_SH
    ee.vadds.s16  q7, q7, q5
    scratch       vst, q7, F_SH
    .endif
    scratch       vst, q0, F_X1
    ssai          0
    ee.vadds.s16  q0, q0, q4
    .endm

    .macro waves glint
    wave0         \glint
    beqz          a5, 23f
    genwave       \glint
    bltui         a5, 5, 22f
    pair          \glint
    single        \glint
22:
    scratch       vld, q0, F_X1
    bgeui         a5, 4, 24f
    single        \glint
    j             25f
24:
    pair          \glint
    single        \glint
25:
23:
    scratch       vld, q0, F_X
    .endm

kernel pip3d_water_span, IRAM_LIT, 1440
    rsr           a13, sar
    addmi         a12, a1, 1024
    s32i          a13, a12, F_SAR
    l16si         a6, a5, WS_XA
    l16si         a7, a5, WS_XB
    l32i          a9, a5, WS_DEPTH
    l32i          a10, a5, WS_DSTEP

    addi          a14, a1, F_SEQ
    movi          a11, 0
    .set i, 0
    .rept 8
    srai          a12, a11, 14
    s16i          a12, a14, i
    add           a11, a11, a10
    .set i, i + 2
    .endr
    addi          a14, a14, 16
    putk          K_7FFE
    putk          K_7FFF
    addi          a5, a6, -1
    putscalar     a5
    addi          a5, a7, 1
    putscalar     a5

    putrow        WR_X0
    putrow        WR_STEP
    putrow        WR_W
    putrow        WR_KW
    putk          K_16384
    putrow        WR_BIAS
    l8ui          a5, a4, WR_NW
    beqz          a5, 2f
    putrow        WR_X0+2
    putrow        WR_STEP+2
    putrow        WR_W+2
    putrow        WR_KW2
    bltui         a5, 5, 3f
    putrow        WR_X0+10
    putrow        WR_X0+12
    putrow        WR_STEP+10
    putrow        WR_STEP+12
    putrow        WR_W+10
    putrow        WR_W+12
    putrow        WR_X0+14
    putrow        WR_STEP+14
    putrow        WR_W+14
3:
    bgeui         a5, 4, 4f
    putrow        WR_X0+4
    putrow        WR_STEP+4
    putrow        WR_W+4
    j             2f
4:
    putrow        WR_X0+4
    putrow        WR_X0+6
    putrow        WR_STEP+4
    putrow        WR_STEP+6
    putrow        WR_W+4
    putrow        WR_W+6
    putrow        WR_X0+8
    putrow        WR_STEP+8
    putrow        WR_W+8
2:
    putk          K_32
    putk          K_64

    l16si         a15, a4, WR_GLY
    movi          a12, WATER_NO_GLINT
    sub           a15, a15, a12
    beqz          a15, 3f
    mov           a11, a14
    addmi         a14, a1, F_H
    putrow        WR_HB
    putrow        WR_H
    beqz          a5, 5f
    putrow        WR_H+2
    bltui         a5, 5, 6f
    putrow        WR_H+10
    putrow        WR_H+12
    putrow        WR_H+14
6:
    bgeui         a5, 4, 7f
    putrow        WR_H+4
    j             5f
7:
    putrow        WR_H+4
    putrow        WR_H+6
    putrow        WR_H+8
5:
    mov           a14, a11
    putrow        WR_GX
    putrow        WR_GK
    putk          K_255
    putk          K_N255
    putrow        WR_GLY
    putrow        WR_GV
    putk          K_256
    putrow        WR_GI
3:
    addi          a12, a4, WR_DITH
    ee.vld.l.64.ip q4, a12, 0
    ee.vld.h.64.ip q4, a12, 0
    addi          a12, a4, WR_DITHG
    ee.vld.l.64.ip q5, a12, 0
    ee.vld.h.64.ip q5, a12, 0
    putrow        WR_D
    putdith       WR_A, q4
    putrow        WR_D+2
    putdith       WR_A+2, q5
    putrow        WR_D+4
    putdith       WR_A+4, q4
    beqz          a15, 4f
    putrow        WR_SUN
    putrow        WR_SUN+2
    putrow        WR_SUN+4
    putk          K_2047
4:
    putk          K_7C0
    putk          K_8000
    putk          K_7E0
    putk          K_16
    putk          K_8000
    putk          K_8
    addi          a14, a14, -16

    movi          a12, -8
    and           a11, a6, a12
    and           a12, a7, a12
    addmi         a13, a1, 1024
    s32i          a12, a13, F2_XEND
    sub           a7, a12, a11
    srai          a7, a7, 3
    addi          a7, a7, 1
    sub           a12, a11, a6
    mull          a12, a12, a10
    add           a6, a9, a12
    slli          a9, a10, 3
    add           a2, a2, a11
    add           a2, a2, a11
    add           a3, a3, a11
    add           a3, a3, a11
    s16i          a11, a1, F_TMP
    addi          a12, a1, F_TMP
    ee.vldbc.16   q0, a12
    kvec          q1, K_IOTA
    ee.vadds.s16  q0, q0, q1
    mov           a10, a15
    beqz          a10, 17f
    l16si         a12, a4, WR_GXA
    s32i          a12, a13, F2_GXA
    l16si         a12, a4, WR_GXB
    s32i          a12, a13, F2_GXB
17:
    l16si         a11, a4, WR_DEEP
    l16si         a15, a4, WR_FOAM

    j             1f
20:
    addmi         a12, a1, 1024
    l32i          a13, a12, F2_XEND
    slli          a10, a7, 3
    sub           a10, a13, a10
    addi          a10, a10, 8
    l32i          a13, a12, F2_GXB
    blt           a13, a10, 16f
    l32i          a13, a12, F2_GXA
    addi          a10, a10, 7
    blt           a10, a13, 16f
    movi          a10, 1
    j             2f
16:
    movi          a10, -1
    j             2f
1:
    bnez          a10, 20b
2:
    addi          a8, a1, F_SEQ
    srai          a12, a6, 14
    s16i          a12, a1, F_TMP
    addi          a12, a1, F_TMP
    ee.vldbc.16   q1, a12
    ee.vld.128.ip q2, a8, 16
    ee.vld.128.ip q3, a3, 0
    ee.vadds.s16.ld.incp q4, a8, q1, q1, q2
    ee.vmin.s16.ld.incp q5, a8, q1, q1, q4
    ee.vld.128.ip q2, a8, 16
    ee.andq       q3, q3, q5
    ee.vcmp.gt.s16 q4, q1, q3
    ee.vcmp.gt.s16 q2, q0, q2
    ee.vld.128.ip q5, a8, 16
    ee.andq       q4, q4, q2
    ee.vcmp.gt.s16 q2, q5, q0
    ee.andq       q4, q4, q2
    ee.zero.accx
    ee.vmulas.s16.accx q4, q4
    rur.accx_0    a12
    beqz          a12, 8f
    scratch       vst, q1, F_D
    scratch       vst, q3, F_ZM
    scratch       vst, q4, F_PASS

    ee.zero.qacc
    ee.zero.q     q6
    bgei          a10, 1, 6f
    waves         0
    j             7f
6:
    addmi         a13, a1, F_H
    waves         1
7:
    movi          a12, 15
    ee.srcmb.s16.qacc q5, a12, 0
    ee.vld.128.ip q6, a8, 16
    ee.zero.q     q1
    ee.vadds.s16.ld.incp q2, a8, q6, q5, q6
    ee.vmax.s16   q6, q6, q1
    ee.vmin.s16   q6, q6, q2

    bgei          a10, 1, 9f
    beqz          a10, 10f
    addi          a8, a8, 128
    j             10f
9:
    scratch       vld, q4, F_SH
    ee.vld.128.ip q1, a8, 16
    ee.vsubs.s16.ld.incp q2, a8, q1, q0, q1
    ssai          8
    ee.vmul.s16   q1, q1, q2
    ee.vld.128.ip q2, a8, 16
    ee.vadds.s16.ld.incp q3, a8, q1, q1, q4
    ee.vmin.s16.ld.incp q4, a8, q1, q1, q2
    ee.vmax.s16.ld.incp q7, a8, q1, q1, q3
    ee.vmul.s16   q7, q5, q7
    ee.vmul.s16   q1, q1, q1
    ee.vadds.s16  q4, q4, q7
    ee.vmin.s16   q4, q4, q2
    ee.vmax.s16   q4, q4, q3
    ee.vmul.s16   q4, q4, q4
    ee.vld.128.ip q2, a8, 16
    ee.vadds.s16  q1, q1, q4
    ee.zero.q     q3
    ee.vsubs.s16.ld.incp q4, a8, q1, q2, q1
    ee.vmax.s16   q1, q1, q3
    ee.vmul.s16   q1, q1, q1
    ee.vmul.s16   q1, q1, q4
    scratch       vst, q1, F_SH
10:
    ssai          6
    ee.vld.128.ip q1, a8, 16
    ee.vmul.s16.ld.incp q4, a8, q1, q1, q6
    ee.vld.128.ip q2, a8, 16
    ee.vadds.s16.ld.incp q5, a8, q1, q1, q4
    ee.vmul.s16   q2, q2, q6
    ee.vld.128.ip q3, a8, 16
    ee.vadds.s16.ld.incp q4, a8, q2, q2, q5
    ee.vmul.s16   q3, q3, q6
    ee.vadds.s16  q3, q3, q4

    bgei          a10, 1, 11f
    beqz          a10, 12f
    addi          a8, a8, 64
    j             12f
11:
    scratch       vld, q5, F_SH
    ssai          8
    ee.vld.128.ip q4, a8, 16
    ee.vmul.s16.ld.incp q7, a8, q4, q4, q5
    ee.vadds.s16  q1, q1, q4
    ee.vmul.s16.ld.incp q4, a8, q7, q7, q5
    ee.vadds.s16  q2, q2, q7
    ee.vmul.s16.ld.incp q7, a8, q4, q4, q5
    ee.vadds.s16  q3, q3, q4
    ee.vmin.s16   q1, q1, q7
    ee.vmin.s16   q2, q2, q7
    ee.vmin.s16   q3, q3, q7
12:
    blti          a11, 1, 13f
    scratch       vld, q4, F_D
    scratch       vld, q5, F_ZM
    l16si         a12, a4, WR_KR
    beqz          a12, 14f
    scratch       vst, q6, F_T
    rowvec        q7, WR_KNEE
    ee.vsubs.s16  q6, q7, q5
    ee.zero.q     q7
    ee.vmax.s16   q6, q6, q7
    rowvec        q7, WR_KR
    ssai          15
    ee.vmul.s16   q6, q6, q7
    rowvec        q7, WR_KNEE
    ee.vsubs.s16  q6, q7, q6
    ee.vmax.s16   q5, q5, q6
    scratch       vld, q6, F_T
14:
    ee.vsubs.s16  q4, q4, q5
    rowvec        q5, WR_DEEP
    ee.vsubs.s16  q5, q5, q4
    ee.zero.q     q7
    ee.vmax.s16   q5, q5, q7
    scratch       vld, q7, F_PASS
    ee.andq       q7, q7, q5
    ee.zero.accx
    ee.vmulas.s16.accx q7, q7
    rur.accx_0    a12
    beqz          a12, 13f
    scratch       vst, q4, F_ZD
    scratch       vst, q6, F_T
    ssai          15
    rowvec        q7, WR_MULQ
    ee.vmul.u16   q5, q5, q7
    ssai          6
    ee.vmul.s16   q5, q5, q5
    rowvec        q7, WR_FK
    ee.vmul.s16   q5, q5, q7
    ee.vld.128.ip q7, a2, 0

    kvec          q4, K_1F
    ee.andq       q4, q7, q4
    rowvec        q6, WR_TINT
    ssai          5
    ee.vmul.u16   q4, q4, q6
    rowvec        q6, WR_BODY
    ee.vsubs.s16  q4, q4, q6
    ssai          6
    ee.vmul.s16   q4, q4, q5
    ee.vadds.s16  q1, q1, q4

    kvec          q4, K_7E0
    ee.andq       q4, q7, q4
    rowvec        q6, WR_TINT+2
    ssai          11
    ee.vmul.u16   q4, q4, q6
    ssai          6
    rowvec        q6, WR_BODY+2
    ee.vsubs.s16  q4, q4, q6
    ee.vmul.s16   q4, q4, q5
    ee.vadds.s16  q2, q2, q4

    kvec          q4, K_F800
    ee.andq       q4, q7, q4
    rowvec        q6, WR_TINT+4
    ssai          16
    ee.vmul.u16   q4, q4, q6
    rowvec        q6, WR_BODY+4
    ee.vsubs.s16  q4, q4, q6
    ssai          6
    ee.vmul.s16   q4, q4, q5
    ee.vadds.s16  q3, q3, q4

    ee.zero.q     q6
    kvec          q4, K_2047
    ee.vmax.s16   q1, q1, q6
    ee.vmax.s16   q2, q2, q6
    ee.vmax.s16   q3, q3, q6
    ee.vmin.s16   q1, q1, q4
    ee.vmin.s16   q2, q2, q4
    ee.vmin.s16   q3, q3, q4

    blti          a15, 1, 13f
    scratch       vld, q4, F_ZD
    rowvec        q5, WR_FOAM
    ee.vsubs.s16  q5, q5, q4
    ee.vmax.s16   q5, q5, q6
    ee.zero.accx
    ee.vmulas.s16.accx q5, q5
    rur.accx_0    a12
    beqz          a12, 13f
    ssai          15
    rowvec        q6, WR_MULF
    ee.vmul.u16   q5, q5, q6
    scratch       vld, q6, F_T
    kvec          q4, K_16
    ee.vadds.s16  q6, q6, q4
    ssai          6
    ee.vmul.s16   q5, q5, q6
    kvec          q6, K_64
    ee.vmin.s16   q5, q5, q6
    rowvec        q4, WR_FOAMC
    ee.vsubs.s16  q4, q4, q1
    ee.vmul.s16   q4, q4, q5
    ee.vadds.s16  q1, q1, q4
    rowvec        q4, WR_FOAMC+2
    ee.vsubs.s16  q4, q4, q2
    ee.vmul.s16   q4, q4, q5
    ee.vadds.s16  q2, q2, q4
    rowvec        q4, WR_FOAMC+4
    ee.vsubs.s16  q4, q4, q3
    ee.vmul.s16   q4, q4, q5
    ee.vadds.s16  q3, q3, q4
13:
    ee.vld.128.ip q4, a8, 16
    ee.vld.128.ip q5, a8, 16
    ee.andq       q3, q3, q4
    ssai          10
    ee.vmul.u16.ld.incp q4, a8, q3, q3, q5
    ee.vld.128.ip q5, a8, 16
    ee.andq       q2, q2, q4
    ee.vmul.u16   q1, q1, q5
    scratch       vld, q5, F_PASS
    ee.orq        q1, q1, q2
    ee.vld.128.ip q4, a2, 0
    ee.orq        q1, q1, q3
    ee.xorq       q1, q1, q4
    ee.andq       q1, q1, q5
    ee.xorq       q1, q1, q4
    ee.vst.128.ip q1, a2, 0
    scratch       vld, q1, F_D
    ee.vld.128.ip q4, a8, 16
    ee.vld.128.ip q2, a3, 0
    ee.orq        q1, q1, q4
    ee.xorq       q1, q1, q2
    ee.andq       q1, q1, q5
    ee.xorq       q1, q1, q2
    ee.vst.128.ip q1, a3, 0
8:
    ee.vld.128.ip q4, a14, 0
    ee.vadds.s16  q0, q0, q4
    addi          a2, a2, 16
    addi          a3, a3, 16
    add           a6, a6, a9
    addi          a7, a7, -1
    bnez          a7, 1b
    addmi         a12, a1, 1024
    l32i          a13, a12, F_SAR
    wsr.sar       a13
endkernel pip3d_water_span

#endif
