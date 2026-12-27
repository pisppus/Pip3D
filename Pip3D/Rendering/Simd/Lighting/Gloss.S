#include "Rendering/Simd/Asm.h"
#include "Rendering/Simd/Lighting/Gloss.hpp"

#if PIP3D_SIMD

kernel pip3d_gloss_find, IRAM_TEX, 16
    ee.vld.128.ip q4, a2, 16
    ee.vld.128.ip q5, a2, 16
    ee.vld.128.ip q6, a2, 0
    movi.n        a5, 1
    movi.n        a6, 0
    loopnez       a4, .Lfind_end
    ee.vld.128.ip q0, a3, 16
    ee.vld.128.ip q1, a3, 16
    ee.andq       q0, q0, q6
    ee.andq       q1, q1, q6
    ee.vcmp.gt.s16 q2, q0, q4
    ee.vcmp.gt.s16 q3, q1, q4
    ee.vcmp.gt.s16 q0, q5, q0
    ee.vcmp.gt.s16 q1, q5, q1
    ee.andq       q0, q0, q2
    ee.andq       q1, q1, q3
    ee.zero.accx
    ee.orq        q0, q0, q1
    ee.vmulas.s16.accx q0, q0
    rur.accx_0    a7
    or            a8, a6, a5
    movnez        a6, a8, a7
    slli          a5, a5, 1
.Lfind_end:
    mov.n         a2, a6
endkernel pip3d_gloss_find

kernel pip3d_gloss_block, IRAM_TEX, 48
    rsr           a15, sar
    s32i          a15, a1, 0
    addmi         a14, a2, 256
    l32i          a3, a14, PIP3D_GL_FB - 256
    l32i          a4, a14, PIP3D_GL_ZB - 256
    l32i          a5, a14, PIP3D_GL_TEX - 256
    l16si         a8, a14, PIP3D_GL_U - 256
    l16si         a9, a14, PIP3D_GL_V - 256
    l16si         a10, a14, PIP3D_GL_DU - 256
    l16si         a11, a14, PIP3D_GL_DV - 256
    s16i          a10, a1, 20
    s16i          a11, a1, 22
    movi.n        a6, 2
.Lgloss:
    mov.n         a7, a2
    ee.vld.128.ip q0, a4, 16
    ee.vld.128.ip q1, a7, 16
    ee.vld.128.ip q2, a7, 16
    ee.vld.128.ip q3, a7, 16
    ee.andq       q0, q0, q3
    ee.vcmp.gt.s16 q1, q0, q1
    ee.vcmp.gt.s16 q2, q2, q0
    ee.zero.accx
    ee.andq       q7, q1, q2
    ee.vmulas.s16.accx q7, q7
    rur.accx_0    a12
    beqz          a12, .Lgloss_next
    s16i          a8, a1, 16
    s16i          a9, a1, 18
    addi          a12, a1, 16
    ee.vldbc.16.ip q2, a12, 2
    ee.vldbc.16.ip q3, a12, 2
    ee.vldbc.16.ip q0, a12, 2
    ee.vldbc.16.ip q1, a12, 2
    ee.vld.128.ip q4, a7, 16
    ssai          14
    ee.vmul.s16   q0, q0, q4
    ee.vmul.s16   q1, q1, q4
    ee.vld.128.ip q4, a7, 16
    ee.vld.128.ip q5, a7, 16
    ee.vadds.s16  q2, q2, q0
    ee.vadds.s16  q3, q3, q1
    ee.vadds.s16  q2, q2, q4
    ee.vadds.s16  q3, q3, q5
    ee.zero.q     q4
    ee.vld.128.ip q5, a7, 16
    ee.vmax.s16   q2, q2, q4
    ee.vmax.s16   q3, q3, q4
    ee.vmin.s16   q2, q2, q5
    ee.vmin.s16   q3, q3, q5
    ee.vld.128.ip q0, a7, 16
    ee.vld.128.ip q1, a7, 16
    ee.vmul.u16   q6, q2, q0
    ee.vmul.u16   q3, q3, q1
    ee.vld.128.ip q0, a7, 16
    ee.vld.128.ip q1, a7, 16
    ee.andq       q6, q6, q0
    ee.andq       q3, q3, q1
    ee.orq        q6, q6, q3
    ee.andq       q6, q6, q7
    ee.ldxq.32    q0, q6, a5, 0, 0
    ee.ldxq.32    q0, q6, a5, 1, 1
    ee.ldxq.32    q0, q6, a5, 2, 2
    ee.ldxq.32    q0, q6, a5, 3, 3
    ee.ldxq.32    q1, q6, a5, 0, 4
    ee.ldxq.32    q1, q6, a5, 1, 5
    ee.ldxq.32    q1, q6, a5, 2, 6
    ee.ldxq.32    q1, q6, a5, 3, 7
    ee.vld.128.ip q3, a7, 16
    ee.vld.128.ip q4, a7, 16
    ee.vunzip.16  q0, q1
    ee.andq       q2, q2, q3
    ee.vmul.s16   q2, q2, q4
    ee.xorq       q1, q0, q1
    ee.andq       q1, q1, q2
    ee.xorq       q0, q0, q1
    ee.andq       q0, q0, q7
    ee.vld.128.ip q1, a3, 0

    ee.vld.128.ip q5, a7, 16
    ee.vld.128.ip q7, a7, 16
    ssai          11
    ee.vmul.u16   q2, q0, q5
    ee.vld.128.ip q6, a7, 16
    ee.vmul.u16   q3, q1, q5
    ee.vsubs.s16  q6, q6, q3
    ssai          0
    ee.vmul.u16   q2, q2, q6
    ee.vld.128.ip q6, a7, 16
    ssai          6
    ee.vmul.u16   q2, q2, q6
    ee.vld.128.ip q6, a7, 16
    ssai          0
    ee.vmul.u16   q3, q3, q6
    ee.vadds.s16  q2, q2, q7
    ee.vld.128.ip q6, a7, 16
    ee.vadds.s16  q2, q2, q3
    ee.vld.128.ip q3, a7, 16
    ee.andq       q2, q2, q6
    ee.vmul.u16   q4, q2, q3

    ssai          5
    ee.vmul.u16   q2, q0, q5
    ee.vld.128.ip q6, a7, 16
    ee.vmul.u16   q3, q1, q5
    ee.andq       q2, q2, q6
    ee.andq       q3, q3, q6
    ee.vsubs.s16  q6, q6, q3
    ssai          0
    ee.vmul.u16   q2, q2, q6
    ee.vld.128.ip q6, a7, 16
    ssai          7
    ee.vmul.u16   q2, q2, q6
    ee.vld.128.ip q6, a7, 16
    ssai          0
    ee.vmul.u16   q3, q3, q6
    ee.vadds.s16  q2, q2, q7
    ee.vld.128.ip q6, a7, 16
    ee.vadds.s16  q2, q2, q3
    ssai          3
    ee.andq       q2, q2, q6
    ee.vld.128.ip q6, a7, 16
    ee.vmul.u16   q2, q2, q5
    ee.andq       q0, q0, q6
    ee.andq       q1, q1, q6
    ee.orq        q4, q4, q2

    ee.vsubs.s16  q6, q6, q1
    ssai          0
    ee.vmul.u16   q0, q0, q6
    ee.vld.128.ip q6, a7, 16
    ssai          6
    ee.vmul.u16   q0, q0, q6
    ee.vld.128.ip q6, a7, 16
    ssai          0
    ee.vmul.u16   q1, q1, q6
    ee.vadds.s16  q0, q0, q7
    ee.vadds.s16  q0, q0, q1
    ssai          8
    ee.vmul.u16   q0, q0, q5
    ee.orq        q4, q4, q0
    ee.vst.128.ip q4, a3, 16
    j             .Lgloss_step
.Lgloss_next:
    addi          a3, a3, 16
.Lgloss_step:
    addx2         a8, a10, a8
    addx2         a9, a11, a9
    addi          a6, a6, -1
    bnez          a6, .Lgloss
    l32i          a15, a1, 0
    wsr.sar       a15
endkernel pip3d_gloss_block

#endif
