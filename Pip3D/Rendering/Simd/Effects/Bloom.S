#include "Rendering/Simd/Asm.h"

#if PIP3D_SIMD

    .macro bloom_full_body
    ee.andq       q1, q0, q2
    ee.vmax.s16   q1, q1, q3
    ee.vmulas.s16.accx q1, q6
    ee.vsr.32     q1, q0
    ee.andq       q1, q1, q2
    ee.vmax.s16   q1, q1, q3
    ee.vmulas.s16.qacc q1, q6
    ee.andq       q1, q0, q4
    ee.vmax.s16   q1, q1, q5
    .endm

    .macro bloom_full_row
    bloom_full_body
    ee.vmulas.s16.accx.ld.xp q0, a8, a4, q1, q7
    .endm

    .macro bloom_full_last
    bloom_full_body
    ee.vmulas.s16.accx q1, q7
    .endm

    .macro bloom_pre_row
    ee.vld.128.xp q0, a8, a4
    ee.andq       q0, q0, q7
    ee.orq        q3, q3, q0
    .endm

    .macro bloom_exact_row
    ee.vld.128.xp q0, a8, a4
    ee.andq       q7, q0, q4
    ee.vmax.s16   q1, q1, q7
    ee.andq       q7, q0, q5
    ee.vmax.s16   q2, q2, q7
    ee.vsr.32     q7, q0
    ee.andq       q7, q7, q4
    ee.vmax.s16   q3, q3, q7
    .endm

kernel pip3d_bloom_bright, FLASH
    movi          a11, 0
    rsr           a10, sar
    ssai          11
2:
    mov           a7, a5
    l32i          a9, a5, 120
    beqz          a9, 5f
    addi          a7, a5, 96
    ee.vld.128.ip q7, a7, 0
    ee.zero.q     q3
    mov           a8, a2
    .rept 8
    bloom_pre_row
    .endr
    ee.zero.accx
    ee.vmulas.s16.accx q3, q3
    rur.accx_0    a9
    rur.accx_1    a8
    or            a9, a9, a8
    beqz          a9, 7f
    l32i          a9, a5, 124
    beqz          a9, 8f
    mov           a7, a5
    ee.vld.128.ip q4, a7, 0
    addi          a7, a5, 48
    ee.vld.128.ip q5, a7, 0
    ee.zero.q     q1
    ee.zero.q     q2
    ee.zero.q     q3
    mov           a8, a2
    .rept 8
    bloom_exact_row
    .endr
    addi          a7, a5, 16
    ee.vld.128.ip q6, a7, 0
    addi          a7, a5, 64
    ee.vld.128.ip q7, a7, 0
    ee.vmax.s16   q3, q3, q1
    ee.vsubs.s16  q3, q3, q6
    ee.vsubs.s16  q2, q2, q7
    ee.vmax.s16   q3, q3, q2
    ee.zero.q     q6
    ee.vmax.s16   q3, q3, q6
    ee.zero.accx
    ee.vmulas.s16.accx q3, q3
    rur.accx_0    a9
    beqz          a9, 7f
8:
    mov           a7, a5
5:
    addi          a11, a11, 1
    ee.vld.128.ip q2, a7, 16
    ee.vld.128.ip q3, a7, 16
    ee.vld.128.ip q6, a7, 16
    ee.vld.128.ip q4, a7, 16
    ee.vld.128.ip q5, a7, 0
    addi          a7, a5, 128
    ee.vld.128.ip q7, a7, 0
    ee.zero.accx
    ee.zero.qacc
    mov           a8, a2
    ee.vld.128.xp q0, a8, a4
    .rept 7
    bloom_full_row
    .endr
    bloom_full_last
    rur.accx_0    a9
    extui         a8, a9, 0, 11
    sub           a9, a9, a8
    srli          a9, a9, 6
    s32i          a8, a6, 8
    s32i          a9, a6, 4
    movi          a8, 0
    ee.srcmb.s16.qacc q1, a8, 0
    ee.zero.accx
    ee.vmulas.s16.accx q1, q6
    rur.accx_0    a9
    s32i          a9, a6, 0
    j             6f
7:
    l32i          a9, a5, 112
    s32i          a9, a6, 0
    s32i          a9, a6, 8
    l32i          a9, a5, 116
    s32i          a9, a6, 4
6:
    addi          a6, a6, 12
    addi          a2, a2, 16
    addi          a3, a3, -1
    bnez          a3, 2b
    wsr.sar       a10
    mov           a2, a11
endkernel pip3d_bloom_bright

    .macro lerp_channel
    ee.vld.128.ip q3, a8, 16
    loopnez       a6, 1f
    ee.zero.qacc
    ee.vmulas.s16.qacc.ld.ip q4, a9, 16, q3, q0
    ee.vmulas.s16.qacc.ld.ip q5, a10, 16, q4, q1
    ee.vmulas.s16.qacc.ld.ip q3, a8, 16, q5, q2
    ee.srcmb.s16.qacc q6, a14, 0
    ee.vst.128.ip q6, a11, 16
1:
    add           a3, a3, a7
    add           a4, a4, a7
    add           a5, a5, a7
    add           a2, a2, a12
    mov           a8, a3
    mov           a9, a4
    mov           a10, a5
    mov           a11, a2
    .endm

kernel pip3d_bloom_lerp, FLASH
    l32i          a12, a1, 16
    l32i          a13, a1, 20
    movi          a14, 3
    ee.vldbc.16.ip q0, a13, 2
    ee.vldbc.16.ip q1, a13, 2
    ee.vldbc.16.ip q2, a13, 0
    mov           a8, a3
    mov           a9, a4
    mov           a10, a5
    mov           a11, a2
    lerp_channel
    lerp_channel
    lerp_channel
endkernel pip3d_bloom_lerp

kernel pip3d_bloom_add, FLASH
    l32i          a10, a1, 16
    l32i          a11, a1, 20
    l32i          a12, a1, 24
    addi          a8, a7, 48
    addi          a9, a7, 64
    movi          a13, 3
    movi          a14, 4
    rsr           a15, sar
    ee.vld.128.ip q0, a7, 16
    ee.vld.128.ip q1, a7, 16
    ee.vld.128.ip q7, a7, 0
    loopnez       a3, 1f
    ee.vldbc.16.ip q2, a4, 2
    ee.zero.qacc
    ee.vmulas.s16.qacc.ldbc.incp q3, a4, q0, q2
    ee.vld.128.ip q4, a2, 0
    ee.vmulas.s16.qacc.ldbc.incp q2, a4, q1, q3
    ssai          1
    ee.vmulas.s16.qacc.ld.ip q6, a10, 0, q7, q2
    ee.srcmb.s16.qacc q3, a13, 0
    ee.vsr.32     q2, q4
    ee.vadds.s16  q3, q3, q6
    ee.vld.128.ip q6, a8, 0
    ee.zero.qacc
    ee.andq       q2, q2, q6
    ee.vadds.s16  q2, q2, q3
    ee.andq       q2, q2, q6
    ee.vsl.32     q5, q2
    ee.vldbc.16.ip q2, a5, 2
    ssai          4
    ee.vmulas.s16.qacc.ldbc.incp q3, a5, q0, q2
    addi          a4, a4, -4
    ee.vmulas.s16.qacc.ldbc.incp q2, a5, q1, q3
    ee.vmulas.s16.qacc.ld.ip q6, a11, 0, q7, q2
    ee.srcmb.s16.qacc q3, a14, 0
    ee.vsl.32     q2, q4
    ee.vadds.s16  q3, q3, q6
    ee.vld.128.ip q6, a9, 0
    ee.zero.qacc
    ee.andq       q2, q2, q6
    ee.vadds.s16  q2, q2, q3
    ee.andq       q2, q2, q6
    ee.vsr.32     q2, q2
    ee.orq        q5, q5, q2
    ee.vldbc.16.ip q2, a6, 2
    ssai          10
    ee.vmulas.s16.qacc.ldbc.incp q3, a6, q0, q2
    addi          a5, a5, -4
    ee.vmulas.s16.qacc.ldbc.incp q2, a6, q1, q3
    ee.vmulas.s16.qacc.ld.ip q6, a12, 0, q7, q2
    ee.srcmb.s16.qacc q3, a13, 0
    ee.vsl.32     q2, q4
    ee.vadds.s16  q3, q3, q6
    ee.vld.128.ip q6, a8, 0
    addi          a6, a6, -4
    ee.andq       q2, q2, q6
    ee.vadds.s16  q2, q2, q3
    ee.andq       q2, q2, q6
    ee.vsr.32     q2, q2
    ee.orq        q5, q5, q2
    ee.vst.128.ip q5, a2, 16
1:
    wsr.sar       a15
endkernel pip3d_bloom_add

kernel pip3d_bloom_tri, FLASH
    rsr           a8, sar
    ssai          2
    ee.vld.128.ip q6, a7, 16
    ee.vld.128.ip q7, a7, 0
    loopnez       a6, 1f
    ee.vld.128.ip q0, a3, 16
    ee.vld.128.ip q2, a5, 16
    ee.vld.128.ip q1, a4, 16
    ee.vadds.s32  q0, q0, q2
    ee.vadds.s32  q0, q0, q1
    ee.vadds.s32  q0, q0, q1
    ee.vadds.s32  q0, q0, q6
    ee.vsr.32     q0, q0
    ee.andq       q0, q0, q7
    ee.vst.128.ip q0, a2, 16
1:
    wsr.sar       a8
endkernel pip3d_bloom_tri

kernel pip3d_bloom_zip, FLASH
    loopnez       a5, 1f
    ee.vld.128.ip q0, a3, 16
    ee.vld.128.ip q1, a4, 16
    ee.vzip.32    q0, q1
    ee.vst.128.ip q0, a2, 16
    ee.vst.128.ip q1, a2, 16
1:
endkernel pip3d_bloom_zip

kernel pip3d_bloom_span, FLASH
    loopnez       a5, 1f
    ee.vld.128.ip q0, a2, 16
    ee.vld.128.ip q1, a3, 16
    ee.vld.128.ip q2, a4, 16
    ee.orq        q0, q0, q1
    ee.orq        q0, q0, q2
    ee.zero.accx
    ee.vmulas.s16.accx q0, q0
    rur.accx_0    a7
    movi          a8, 0
    beqz          a7, 2f
    movi          a8, 1
2:
    s8i           a8, a6, 0
    addi          a6, a6, 1
1:
endkernel pip3d_bloom_span

kernel pip3d_bloom_nodes, FLASH, 16
    l32i          a11, a1, 16
    addi          a8, a7, 12
    rsr           a10, sar
    ee.vld.128.ip q4, a11, 0
    ee.vldbc.16   q7, a8
    ee.zero.q     q3
    mov           a9,a5
    ee.vldbc.16.ip q5,a7,2
    ee.vldbc.16.ip q6,a7,2
    ssai          8
    loopnez       a6, 1f
    ee.vld.128.ip q0, a9, 16
    ee.vld.128.ip q2, a2, 0
    ee.vld.128.ip q1, a9, 16
    ee.andq       q0, q0, q4
    ee.andq       q1, q1, q4
    ee.vmul.s16   q0, q0, q5
    ee.vmul.s16   q1, q1, q5
    ee.vunzip.16  q0, q1
    ee.vadds.s16  q0, q0, q2
    ee.vmin.s16   q0, q0, q6
    ee.vsubs.s16  q0, q0, q7
    ee.vmax.s16   q0, q0, q3
    ee.vst.128.ip q0, a2, 16
1:
    mov           a9,a5
    ee.vldbc.16.ip q5,a7,2
    ee.vldbc.16.ip q6,a7,2
    loopnez       a6, 2f
    ee.vld.128.ip q0, a9, 16
    ssai          10
    ee.vld.128.ip q1, a9, 16
    ee.vsr.32     q0, q0
    ee.vsr.32     q1, q1
    ssai          8
    ee.andq       q0, q0, q4
    ee.andq       q1, q1, q4
    ee.vmul.s16   q0, q0, q5
    ee.vmul.s16   q1, q1, q5
    ee.vld.128.ip q2, a3, 0
    ee.vunzip.16  q0, q1
    ee.vadds.s16  q0, q0, q2
    ee.vmin.s16   q0, q0, q6
    ee.vsubs.s16  q0, q0, q7
    ee.vmax.s16   q0, q0, q3
    ee.vst.128.ip q0, a3, 16
2:
    mov           a9,a5
    ee.vldbc.16.ip q5,a7,2
    ee.vldbc.16.ip q6,a7,2
    loopnez       a6, 3f
    ee.vld.128.ip q0, a9, 16
    ssai          20
    ee.vld.128.ip q1, a9, 16
    ee.vsr.32     q0, q0
    ee.vsr.32     q1, q1
    ssai          8
    ee.andq       q0, q0, q4
    ee.andq       q1, q1, q4
    ee.vmul.s16   q0, q0, q5
    ee.vmul.s16   q1, q1, q5
    ee.vld.128.ip q2, a4, 0
    ee.vunzip.16  q0, q1
    ee.vadds.s16  q0, q0, q2
    ee.vmin.s16   q0, q0, q6
    ee.vsubs.s16  q0, q0, q7
    ee.vmax.s16   q0, q0, q3
    ee.vst.128.ip q0, a4, 16
3:
    wsr.sar       a10
endkernel pip3d_bloom_nodes

kernel pip3d_bloom_white, FLASH
    rsr           a7, sar
    ssai          9
    ee.vldbc.16   q7, a6
    loopnez       a5, 1f
    ee.vld.128.ip q0, a2, 0
    ee.vld.128.ip q1, a3, 0
    ee.vld.128.ip q2, a4, 0
    ee.vadds.s16  q3, q0, q0
    ee.vadds.s16  q4, q2, q2
    ee.vmax.s16   q5, q3, q1
    ee.vmax.s16   q5, q5, q4
    ee.vmul.s16   q6, q5, q7
    ee.vsubs.s16  q3, q5, q3
    ee.vsubs.s16  q4, q5, q4
    ee.vmul.s16   q3, q3, q6
    ee.vmul.s16   q4, q4, q6
    ee.vsubs.s16  q5, q5, q1
    ee.vadds.s16  q6, q6, q6
    ee.vadds.s16  q0, q0, q3
    ee.vmul.s16   q5, q5, q6
    ee.vst.128.ip q0, a2, 16
    ee.vadds.s16  q2, q2, q4
    ee.vst.128.ip q2, a4, 16
    ee.vadds.s16  q1, q1, q5
    ee.vst.128.ip q1, a3, 16
1:
    wsr.sar       a7
endkernel pip3d_bloom_white

#endif
