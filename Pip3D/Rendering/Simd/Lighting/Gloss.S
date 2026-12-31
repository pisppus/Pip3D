#include "Rendering/Simd/Asm.h"
#include "Rendering/Simd/Lighting/Gloss.hpp"

#if PIP3D_SIMD

kernel pip3d_gloss_find, IRAM, 16
    ee.vld.128.ip q4, a2, 16
    ee.vld.128.ip q5, a2, 16
    addi          a2, a2, 32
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

kernel pip3d_gloss_roll, IRAM, 48
    mov.n         a13, a6
    rsr           a6, sar
    mov.n         a7, a2
    addi          a12, a2, PIP3D_GL_DEPTH
    ee.vld.128.ip q6, a12, 16
    ee.vld.128.ip q7, a12, 16
    ee.vld.128.ip q4, a12, 0
    bcast16       q5, a5, 2, a12
    ssai          17
    ee.vmul.s16   q5, q5, q7
    ee.vadds.s16  q7, q4, q4
    movi.n        a8, 2
    movi.n        a9, 0
    movi.n        a10, 0
.Lroll:
    srai          a12, a4, 5
    bcast16       q1, a12, 0, a12
    ee.vld.128.ip q0, a3, 16
    ee.vadds.s16  q1, q1, q5
    ee.andq       q0, q0, q6
    ee.vmax.s16   q2, q0, q1
    ee.vmin.s16   q3, q0, q1
    wsr.sar       a13
    ee.vmul.u16   q1, q1, q4
    ee.vsubs.s16  q2, q2, q3
    ee.vadds.s16  q1, q1, q4
    ee.vcmp.gt.s16 q0, q1, q2
    ee.vadds.s16  q1, q1, q7
    ee.vadds.s16  q1, q1, q7
    ee.vadds.s16  q1, q1, q7
    ee.vcmp.gt.s16 q1, q1, q2
    ee.xorq       q1, q1, q0
    ee.xorq       q3, q0, q6
    ee.andq       q3, q3, q6
    ee.vst.128.ip q3, a7, 32
    ee.zero.accx
    ee.vmulas.s16.accx q0, q0
    addx8         a4, a5, a4
    rur.accx_0    a12
    or            a9, a9, a12
    ee.zero.accx
    ee.vmulas.s16.accx q1, q1
    addi          a8, a8, -1
    rur.accx_0    a12
    or            a10, a10, a12
    bnez          a8, .Lroll
    wsr.sar       a6
    movi.n        a2, 0
    movi.n        a12, 1
    movnez        a2, a12, a9
    movi.n        a12, 2
    movnez        a2, a12, a10
endkernel pip3d_gloss_roll

kernel pip3d_gloss_block, IRAM, 48
    rsr           a15, sar
    s32i          a15, a1, 0
    mov.n         a6, a3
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
    l16ui         a13, a14, PIP3D_GL_WEIGHT - 256
    l16si         a12, a14, PIP3D_GL_DW - 256
    s16i          a12, a1, 26
.Lgloss:
    extui         a12, a6, 0, 1
    slli          a12, a12, 5
    add.n         a7, a2, a12
    ee.vld.128.ip q0, a4, 16
    ee.vld.128.ip q1, a7, 16
    ee.vld.128.ip q2, a7, 16
    addi          a7, a2, PIP3D_GL_DEPTH
    ee.vld.128.ip q3, a7, 16
    ee.andq       q0, q0, q3
    ee.vcmp.gt.s16 q1, q0, q1
    ee.vcmp.gt.s16 q2, q2, q0
    ee.andq       q7, q1, q2
    s16i          a8, a1, 16
    s16i          a9, a1, 18
    addi          a12, a1, 16
    ee.vldbc.16.ip q2, a12, 2
    ee.vldbc.16.ip q3, a12, 2
    ee.vldbc.16.ip q0, a12, 2
    ee.vldbc.16.ip q1, a12, 2
    ee.vld.128.ip q4, a7, 32
    ssai          14
    ee.vmul.s16.ld.incp q5, a7, q0, q0, q4
    ee.vmul.s16   q1, q1, q4
    ee.vadds.s16  q2, q2, q0
    ee.vadds.s16  q3, q3, q1
    ee.zero.q     q4
    ee.vmax.s16   q2, q2, q4
    ee.vmax.s16   q3, q3, q4
    ee.vmin.s16   q2, q2, q5
    ee.vmin.s16   q3, q3, q5
    ee.vld.128.ip q0, a7, 16
    ee.vld.128.ip q1, a7, 16
    ee.vmul.u16.ld.incp q5, a7, q6, q2, q0
    ee.vmul.u16   q3, q3, q1
    ee.andq       q3, q3, q5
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
    s16i          a13, a1, 24
    addi          a12, a1, 24
    ee.vldbc.16.ip q2, a12, 2
    ee.vldbc.16.ip q3, a12, 0
    addi          a15, a2, PIP3D_GL_KS
    ee.vld.128.ip q4, a15, 16
    ssai          12
    ee.vmul.s16   q3, q3, q4
    ee.vld.128.ip q5, a15, 0
    ee.vadds.s16  q2, q2, q3
    ssai          6
    ee.vmul.u16   q2, q2, q5
    ee.andq       q7, q7, q2

    mov.n         a12, a7
    addi          a7, a7, 16
    ee.vld.128.ip q5, a7, 16
    ee.vld.128.ip q6, a7, 0
    ee.vld.128.ip q1, a3, 0
    movi.n        a15, 8

    ssai          11
    ee.vsr.32     q2, q1
    ee.vsr.32     q3, q0
    ee.andq       q2, q2, q5
    ee.andq       q3, q3, q5
    ee.vsubs.s16  q3, q3, q2
    ee.ldqa.u16.128.ip a12, 0
    ee.vmulas.s16.qacc q3, q7
    ee.srcmb.s16.qacc q3, a15, 0
    ee.vadds.s16  q2, q2, q3
    ee.vsl.32     q4, q2

    ssai          5
    ee.vsr.32     q2, q1
    ee.vsr.32     q3, q0
    ee.andq       q2, q2, q6
    ee.andq       q3, q3, q6
    ee.vsubs.s16  q3, q3, q2
    ee.ldqa.u16.128.ip a12, 0
    ee.vmulas.s16.qacc q3, q7
    ee.srcmb.s16.qacc q3, a15, 0
    ee.vadds.s16  q2, q2, q3
    ee.vsl.32     q2, q2
    ee.orq        q4, q4, q2

    ee.andq       q2, q1, q5
    ee.andq       q3, q0, q5
    ee.vsubs.s16  q3, q3, q2
    ee.ldqa.u16.128.ip a12, 0
    ee.vmulas.s16.qacc q3, q7
    ee.srcmb.s16.qacc q3, a15, 0
    ee.vadds.s16  q2, q2, q3
    ee.orq        q4, q4, q2
    ee.vst.128.ip q4, a3, 16
    addi          a6, a6, -1
    beqz          a6, .Lgloss_done
    l16si         a12, a1, 26
    addx8         a13, a12, a13
    addx2         a8, a10, a8
    addx2         a9, a11, a9
    l32i          a12, a14, PIP3D_GL_CURVE - 256
    beqz          a12, .Lgloss
    sext          a15, a12, 15
    srai          a12, a12, 16
    add.n         a10, a10, a15
    add.n         a11, a11, a12
    s16i          a10, a1, 20
    s16i          a11, a1, 22
    j             .Lgloss
.Lgloss_done:
    l32i          a15, a1, 0
    wsr.sar       a15
endkernel pip3d_gloss_block

    .macro matte_ramp state, slot
    s32i          \state, a1, \slot
    addi          a12, a1, \slot
    ee.vldbc.16.ip q2, a12, 2
    ee.vldbc.16.ip q3, a12, 0
    ssai          14
    ee.vmul.s16   q3, q3, q1
    srai          a12, \state, 16
    ee.vadds.s16  q2, q2, q3
    addx2         \state, a12, \state
    .endm

    .macro matte_channel state, slot, shift, maskoff
    matte_ramp    \state, \slot
    addi          a12, a7, \maskoff
    ee.vld.128.ip q5, a12, 0
    .if \shift
    ssai          \shift
    ee.vsr.32     q3, q0
    ee.andq       q3, q3, q5
    .else
    ee.andq       q3, q0, q5
    .endif
    ee.ldqa.u16.128.ip a7, 0
    ee.vmulas.u16.qacc q2, q4
    ee.vmulas.u16.qacc q3, q7
    ee.srcmb.s16.qacc q2, a15, 0
    ee.vmin.s16   q2, q2, q5
    .if \shift
    ee.vsl.32     q2, q2
    ee.orq        q6, q6, q2
    .else
    ee.orq        q6, q2, q2
    .endif
    .endm

kernel pip3d_gloss_matte, IRAM, 64
    rsr           a15, sar
    s32i          a15, a1, 0
    mov.n         a6, a3
    l32i          a3, a2, PIP3D_GM_FB
    l32i          a4, a2, PIP3D_GM_ZB
    l32i          a5, a2, PIP3D_GM_PLAN
    l32i          a8, a2, PIP3D_GM_RAMP
    l32i          a9, a2, PIP3D_GM_RAMP + 4
    l32i          a10, a2, PIP3D_GM_RAMP + 8
    l32i          a11, a2, PIP3D_GM_RAMP + 12
    addi          a12, a5, PIP3D_GL_KS
    ee.vld.128.ip q1, a12, 16
    ee.vld.128.ip q4, a12, 0
    addi          a14, a1, 32
    addmi         a7, a5, 256
    addi          a7, a7, PIP3D_GL_DITHER - 256
    movi.n        a15, 8
.Lmatte:
    extui         a12, a6, 0, 1
    slli          a12, a12, 5
    add.n         a12, a5, a12
    ee.vld.128.ip q0, a4, 16
    ee.vld.128.ip q2, a12, 16
    ee.vld.128.ip q3, a12, 0
    addi          a12, a5, PIP3D_GL_DEPTH
    ee.vld.128.ip q5, a12, 0
    ee.andq       q0, q0, q5
    ee.vcmp.gt.s16 q2, q0, q2
    ee.vcmp.gt.s16 q3, q3, q0
    ee.andq       q3, q3, q2
    ee.vst.128.ip q3, a14, 0
    ee.vld.128.ip q0, a3, 0
    matte_ramp    a11, 16
    ssai          6
    ee.vmul.u16   q7, q2, q4
    matte_channel a8, 20, 0, 16
    matte_channel a9, 24, 5, 32
    matte_channel a10, 28, 11, 16
    ee.vld.128.ip q2, a14, 0
    ee.xorq       q6, q6, q0
    ee.andq       q6, q6, q2
    ee.xorq       q6, q6, q0
    addi          a6, a6, -1
    ee.vst.128.ip q6, a3, 16
    bnez          a6, .Lmatte
    l32i          a15, a1, 0
    wsr.sar       a15
endkernel pip3d_gloss_matte

#endif
