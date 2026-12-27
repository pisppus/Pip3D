#include "Rendering/Simd/Asm.h"
#include "Rendering/Simd/Environment/Clouds.hpp"

#if PIP3D_SIMD

    .section .rodata.pip3d_clouds, "a", @progbits
    .align 16
pip3d_cloud_shade_k:
    .irp v, 256, 0xFF, 31, 1, 2048, 128, 0xFFF8, 16384
    .rept 8
    .short \v
    .endr
    .endr

    .macro cloud_swap
    ee.xorq       q4, q4, q5
    ee.xorq       q5, q4, q5
    ee.xorq       q4, q4, q5
    .endm

    .macro cr_texels vt
    addi          a11, a2, \vt
    ee.vld.128.ip q0, a11, 16
    ee.vld.128.ip q1, a11, 16
    ee.vld.128.ip q6, a11, 16
    ee.vld.128.ip q7, a11, 16
    ee.zero.qacc
    ee.vadds.s32  q2, q0, q6
    ee.vadds.s32  q3, q0, q7
    ee.vld.128.ip q6, a11, 16
    ee.vld.128.ip q7, a11, 16
    ee.vunzip.16  q2, q3
    ee.vadds.s32  q4, q1, q6
    ee.vadds.s32  q5, q1, q7
    ee.vld.128.ip q6, a11, 16
    ee.vld.128.ip q7, a11, 0
    ee.vunzip.16  q4, q5
    ee.vadds.s32  q0, q0, q6
    ee.vadds.s32  q1, q1, q7
    ee.vldbc.16.ip q6, a5, 2
    addi          a11, a2, \vt
    ee.vst.128.ip q0, a11, 16
    ee.vst.128.ip q1, a11, 0
    ee.andq       q3, q3, q6
    ee.andq       q5, q5, q6
    ee.vldbc.16.ip q6, a5, 2
    ee.vldbc.16.ip q7, a5, 2
    ee.andq       q4, q3, q6
    ee.vmul.u16   q3, q3, q7
    ee.vldbc.16.ip q6, a5, 2
    ee.vldbc.16.ip q7, a5, 2
    ee.vmulas.s16.qacc q5, q6
    ee.vldbc.16.xp q6, a5, a8
    ee.vmulas.s16.qacc q3, q7
    ee.vmulas.s16.qacc q6, q7
    ee.zero.q     q7
    ee.srcmb.s16.qacc q5, a9, 0
    ee.vcmp.gt.s16 q6, q4, q7
    ee.ldxq.32    q2, q5, a3, 0, 0
    ee.ldxq.32    q3, q5, a3, 0, 4
    ee.ldxq.32    q2, q5, a3, 1, 1
    ee.ldxq.32    q3, q5, a3, 1, 5
    ee.ldxq.32    q2, q5, a3, 2, 2
    ee.ldxq.32    q3, q5, a3, 2, 6
    ee.ldxq.32    q2, q5, a3, 3, 3
    ee.ldxq.32    q3, q5, a3, 3, 7
    ee.vunzip.16  q2, q3
    ee.xorq       q7, q2, q3
    ee.andq       q7, q7, q6
    ee.xorq       q2, q2, q7
    .endm

    .macro cr_shade at
    ee.zero.qacc
    ee.vld.128.ip q7, a12, 16
    ee.vld.128.ip q6, a12, 16
    ee.vmul.u16   q1, q2, q7
    ee.andq       q0, q2, q6
    addi          a11, a2, PIP3D_CR_OFF
    ee.vld.128.ip q3, a11, 0
    ee.vsubs.s16  q0, q0, q3
    ee.zero.q     q3
    ee.vmax.s16   q0, q0, q3
    addi          a11, a2, PIP3D_CR_MUL
    ee.vld.128.ip q7, a11, 0
    ee.vld.128.ip q3, a12, 16
    ee.vld.128.ip q6, a12, 16
    ee.vmulas.s16.qacc q0, q7
    ee.vmulas.s16.qacc q3, q6
    ee.vld.128.ip q7, a12, 16
    ee.srcmb.s16.qacc q0, a13, 0
    ee.vmin.s16   q0, q0, q7
    ee.vld.128.ip q7, a12, 16
    ee.zero.qacc
    ee.vmulas.s16.qacc q0, q1
    ee.vmulas.s16.qacc q7, q6
    ee.vld.128.ip q7, a12, 16
    ee.srcmb.s16.qacc q1, a14, 0
    ee.zero.qacc
    ee.vsubs.s16  q3, q0, q1
    ee.vmulas.s16.qacc q0, q7
    ee.vld.128.ip q7, a12, -112
    ee.vmulas.s16.qacc q7, q6
    addi          a11, a1, \at + 16
    ee.vst.128.ip q1, a11, 16
    ee.vst.128.ip q3, a11, 0
    ee.srcmb.s16.qacc q0, a9, 0
    addi          a11, a1, \at
    ee.vst.128.ip q0, a11, 0
    .endm

    .macro cr_ramp at
    addi          a11, a2, \at
    ee.vld.128.ip q3, a11, 16
    ee.vld.128.ip q6, a11, -16
    ee.vadds.s16  q3, q3, q6
    ee.vst.128.ip q3, a11, 0
    .endm

    .macro cr_channel first
    ee.zero.qacc
    ee.vldbc.16.ip q6, a6, 2
    .if \first
    ee.orq        q3, q4, q4
    .else
    ee.vsr.32     q3, q4
    .endif
    ee.vldbc.16.ip q7, a6, 2
    ee.andq       q3, q3, q6
    ee.vldbc.16.ip q6, a6, 2
    ee.vmulas.u16.qacc q3, q0
    ee.vld.128.ip q3, a11, 0
    ee.vmulas.u16.qacc q2, q7
    ee.vmulas.u16.qacc q3, q6
    ee.vld.128.ip q3, a7, 0
    ee.vldbc.16.ip q6, a6, 2
    ee.vmulas.u16.qacc q3, q6
    .if \first
    ee.srcmb.s16.qacc q1, a15, 0
    .else
    ee.srcmb.s16.qacc q3, a15, 0
    ee.vsl.32     q3, q3
    ee.orq        q1, q1, q3
    .endif
    .endm

    .macro cr_blend at, dith
    addi          a11, a1, \at
    ee.vld.128.ip q0, a11, 16
    ee.vld.128.ip q2, a11, 16
    l32i          a7, a2, \dith
    cr_channel    1
    ssai          5
    cr_channel    0
    ssai          11
    cr_channel    0
    addi          a6, a6, -24
    ee.orq        q4, q1, q1
    .endm

kernel pip3d_cloud_row, IRAM_LIT, 128
    rsr           a11, sar
    s32i          a11, a1, 96
    l32i          a3, a2, PIP3D_CR_TAB
    l32i          a4, a2, PIP3D_CR_DST
    l32i          a10, a2, PIP3D_CR_GROUPS
    addi          a5, a2, PIP3D_CR_KT
    l32i          a6, a2, PIP3D_CR_KB
    movi          a8, -10
    movi          a9, 0
    movi          a12, pip3d_cloud_shade_k
    movi          a13, 5
    movi          a14, 8
    movi          a15, 14
    beqz          a10, 9f
1:
    ssai          16
    cr_texels     PIP3D_CR_VT0
    cr_shade      0
    cr_ramp       PIP3D_CR_OFF
    cr_ramp       PIP3D_CR_MUL
    addi          a11, a1, 0
    ee.vld.128.ip q3, a11, 0
    addi          a11, a2, PIP3D_CR_K16384
    ee.vld.128.ip q6, a11, 0
    ee.xorq       q3, q3, q6
    ee.xorq       q0, q0, q6
    ee.orq        q3, q3, q0
    ee.movi.32.a  q3, a11, 0
    ee.movi.32.a  q3, a7, 1
    or            a11, a11, a7
    ee.movi.32.a  q3, a7, 2
    or            a11, a11, a7
    ee.movi.32.a  q3, a7, 3
    or            a11, a11, a7
    bnez          a11, 5f
    addi          a4, a4, 32
    j             6f
5:
    ee.vld.128.ip q4, a4, 16
    ee.vld.128.ip q5, a4, 16
    ee.vunzip.16  q4, q5
    cr_blend      0, PIP3D_CR_DITH0
    cloud_swap
    cr_blend      0, PIP3D_CR_DITH1
    cloud_swap
    ee.vzip.16    q4, q5
    addi          a11, a4, -32
    ee.vst.128.ip q4, a11, 16
    ee.vst.128.ip q5, a11, 0
6:
    addi          a10, a10, -1
    bnez          a10, 1b
9:
    l32i          a11, a1, 96
    wsr.sar       a11
endkernel pip3d_cloud_row

#endif
