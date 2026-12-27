#include "Rendering/Simd/Asm.h"

#if PIP3D_SIMD

    .section .rodata.pip3d_disc, "a", @progbits
    .align 16
pip3d_iota:
    .short 0, 1, 2, 3, 4, 5, 6, 7
pip3d_eight:
    .short 8, 8, 8, 8, 8, 8, 8, 8

    .macro disc_levels name, shape, dither
kernel \name, FLASH, 32
    rsr           a7, sar
    wsr.sar       a5
    movi          a8, pip3d_iota
    movi          a9, pip3d_eight
    movi          a10, 0
    movi          a11, 10
    movi          a12, 14
    ee.vldbc.16.ip q3, a4, 2
    ee.vldbc.16.ip q4, a4, 2
    ee.vldbc.16.ip q5, a4, 2
    ee.vldbc.16.ip q0, a4, 2
    ee.vld.128.ip q1, a8, 0
    ee.vld.128.ip q7, a9, 0
    ee.vadds.s16  q0, q0, q1
    .if \dither
    ee.vld.128.ip q6, a6, 0
    ee.zero.qacc
    ee.vmulas.u16.qacc q6, q7
    ee.srcmb.s16.qacc q6, a10, 0
    addi          a13, a1, 0
    ee.vst.128.ip q6, a13, 0
    .endif
    .if \shape == 2
    ee.vldbc.16   q6, a4
    loopnez       a3, 1f
    ee.zero.qacc
    ee.vmulas.s16.qacc q0, q0
    ee.vadds.s16  q0, q0, q7
    ee.srcmb.s16.qacc q1, a10, 0
    ee.xorq       q2, q2, q2
    ee.vsubs.s16  q1, q3, q1
    ee.vmax.s16   q1, q1, q2
    ee.vmul.u16   q1, q1, q4
    ee.zero.qacc
    ee.vmulas.u16.qacc q1, q7
    ee.srcmb.s16.qacc q1, a10, 0
    ee.vmin.s16   q1, q1, q6
    .if \dither
    ee.ldqa.u16.128.ip a13, 0
    .else
    ee.zero.qacc
    .endif
    ee.vmulas.u16.qacc q1, q5
    .if \dither
    ee.srcmb.s16.qacc q2, a12, 0
    .else
    ee.srcmb.s16.qacc q2, a11, 0
    .endif
    ee.vst.128.ip q2, a2, 16
    .else
    ee.xorq       q2, q2, q2
    ee.zero.qacc
    ee.vmulas.s16.qacc q0, q0
    ee.srcmb.s16.qacc q6, a10, 0
    ee.vsubs.s16  q6, q3, q6
    ee.vmax.s16   q6, q6, q2
    ee.vmul.u16   q1, q6, q4
    ee.vadds.s16  q0, q0, q7
    loopnez       a3, 1f
    ee.zero.qacc
    ee.vmulas.s16.qacc q0, q0
    ee.vadds.s16  q0, q0, q7
    ee.srcmb.s16.qacc q6, a10, 0
    .if \shape == 1
    ee.zero.qacc
    ee.vmulas.u16.qacc q1, q1
    ee.vsubs.s16  q6, q3, q6
    ee.srcmb.s16.qacc q1, a11, 0
    .else
    .if \dither
    ee.ldqa.u16.128.ip a13, 0
    .else
    ee.zero.qacc
    .endif
    ee.vmulas.u16.qacc q1, q5
    ee.vsubs.s16  q6, q3, q6
    .if \dither
    ee.srcmb.s16.qacc q1, a12, 0
    .else
    ee.srcmb.s16.qacc q1, a11, 0
    .endif
    ee.vmax.s16   q6, q6, q2
    ee.vst.128.ip q1, a2, 16
    ee.vmul.u16   q1, q6, q4
    .endif
    .if \shape == 1
    .if \dither
    ee.ldqa.u16.128.ip a13, 0
    .else
    ee.zero.qacc
    .endif
    ee.vmulas.u16.qacc q1, q5
    ee.vmax.s16   q6, q6, q2
    ee.vmul.u16   q1, q6, q4
    .if \dither
    ee.srcmb.s16.qacc q6, a12, 0
    .else
    ee.srcmb.s16.qacc q6, a11, 0
    .endif
    ee.vst.128.ip q6, a2, 16
    .endif
    .endif
1:
    wsr.sar       a7
endkernel \name
    .endm

    disc_levels   pip3d_disc_soft_plain, 0, 0
    disc_levels   pip3d_disc_glow_plain, 1, 0
    disc_levels   pip3d_disc_solid_plain, 2, 0

    .macro disc_noisy name, shape, dither
kernel \name, FLASH
    rsr           a7, sar
    movi          a11, 0
    wsr.sar       a11
    addi          a12, a4, 20
    addi          a13, a4, 22
    movi          a8, pip3d_iota
    movi          a9, pip3d_eight
    ee.vldbc.16   q0, a12
    ee.vld.128.ip q1, a8, 0
    ee.vadds.s16  q0, q0, q1
    .if \dither
    ee.vld.128.ip q6, a6, 0
    .endif
    ee.vld.128.ip q7, a9, 0
    movi          a8, 15
    movi          a9, 13
    movi          a6, 14
    movi          a10, 10
    beqz          a3, 1f
2:
    ee.zero.qacc
    ee.vmulas.s16.qacc q0, q0
    ee.srcmb.s16.qacc q1, a11, 0
    ee.vldbc.16.ip q2, a4, 2
    ee.vsubs.s16  q1, q2, q1
    ee.xorq       q2, q2, q2
    ee.vmax.s16   q1, q1, q2
    ee.vldbc.16.ip q2, a4, 2
    ee.zero.qacc
    ee.vmulas.u16.qacc q1, q2
    ee.srcmb.s16.qacc q1, a5, 0
    .if \shape == 1
    ee.zero.qacc
    ee.vmulas.u16.qacc q1, q1
    ee.srcmb.s16.qacc q1, a10, 0
    .endif
    .if \shape == 2
    ee.zero.qacc
    ee.vmulas.u16.qacc q1, q7
    ee.srcmb.s16.qacc q1, a11, 0
    ee.vldbc.16   q2, a13
    ee.vmin.s16   q1, q1, q2
    .endif
    ee.vldbc.16.ip q2, a4, 2
    ee.vadds.s16  q2, q0, q2
    ee.vldbc.16.ip q3, a4, 2
    ee.vmul.u16   q2, q2, q3
    ee.xorq       q3, q3, q3
    ee.vsubs.s16  q3, q3, q2
    ee.vmax.s16   q3, q2, q3
    ee.zero.qacc
    ee.vmulas.s16.qacc q2, q3
    ee.srcmb.s16.qacc q4, a8, 0
    ee.vsubs.s16  q2, q2, q4
    ee.vldbc.16.ip q3, a4, 2
    ee.zero.qacc
    ee.vmulas.s16.qacc q2, q3
    ee.srcmb.s16.qacc q3, a9, 0
    ee.vldbc.16.ip q4, a4, 2
    ee.vadds.s16  q4, q0, q4
    ee.vadds.s16  q4, q4, q3
    ee.vldbc.16.ip q5, a4, 2
    ee.vmul.u16   q4, q4, q5
    ee.xorq       q5, q5, q5
    ee.vsubs.s16  q5, q5, q4
    ee.vmax.s16   q5, q4, q5
    ee.zero.qacc
    ee.vmulas.s16.qacc q4, q5
    ee.srcmb.s16.qacc q3, a8, 0
    ee.vsubs.s16  q4, q4, q3
    ee.vldbc.16.ip q3, a4, 2
    ee.zero.qacc
    ee.vmulas.s16.qacc q4, q3
    ee.vmulas.s16.qacc q2, q3
    ee.srcmb.s16.qacc q4, a8, 0
    ee.vldbc.16.ip q3, a4, 2
    ee.vsubs.s16  q1, q1, q3
    ee.vadds.s16  q1, q1, q4
    ee.xorq       q2, q2, q2
    ee.vmax.s16   q1, q1, q2
    ee.vldbc.16.ip q2, a4, 2
    ee.zero.qacc
    ee.vmulas.u16.qacc q1, q2
    .if \dither
    ee.vmulas.u16.qacc q6, q7
    ee.srcmb.s16.qacc q2, a6, 0
    .else
    ee.srcmb.s16.qacc q2, a10, 0
    .endif
    ee.vst.128.ip q2, a2, 16
    ee.vadds.s16  q0, q0, q7
    addi          a4, a4, -20
    addi          a3, a3, -1
    bnez          a3, 2b
1:
    wsr.sar       a7
endkernel \name
    .endm

    disc_noisy    pip3d_disc_noisy_soft_plain, 0, 0
    disc_noisy    pip3d_disc_noisy_glow_plain, 1, 0
    disc_noisy    pip3d_disc_noisy_solid_plain, 2, 0

    .macro addend name, heat
kernel \name, FLASH, 32
    rsr           a7, sar
    movi          a8, pip3d_eight
    movi          a9, 0
    movi          a10, 10
    movi          a11, 14
    wsr.sar       a9
    ee.vld.128.ip q7, a8, 0
    ee.vld.128.ip q6, a5, 0
    ee.zero.qacc
    ee.vmulas.u16.qacc q6, q7
    ee.srcmb.s16.qacc q6, a9, 0
    addi          a13, a1, 0
    ee.vst.128.ip q6, a13, 0
    ee.vldbc.16.ip q5, a4, 2
    ee.vldbc.16.ip q6, a4, 2
    ee.vldbc.16.ip q7, a4, 2
    ee.vldbc.16.ip q1, a4, 2
    loopnez       a3, 1f
    ee.vld.128.ip q0, a2, 0
    .if \heat
    ee.zero.qacc
    ee.vmulas.u16.qacc q0, q0
    ee.srcmb.s16.qacc q4, a10, 0
    .endif
    ee.ldqa.u16.128.ip a13, 0
    ee.vmulas.u16.qacc q0, q5
    .if \heat
    ee.vldbc.16   q0, a4
    .else
    ee.vldbc.16   q4, a4
    .endif
    ee.srcmb.s16.qacc q2, a11, 0
    ee.ldqa.u16.128.ip a13, 0
    .if \heat
    ee.vmulas.u16.qacc q4, q7
    .else
    ee.vmulas.u16.qacc q0, q7
    .endif
    ee.vmul.u16   q2, q2, q6
    ee.srcmb.s16.qacc q3, a11, 0
    ee.ldqa.u16.128.ip a13, 0
    .if \heat
    ee.vmulas.u16.qacc q4, q0
    .else
    ee.vmulas.u16.qacc q0, q4
    .endif
    ee.vmul.u16   q3, q3, q1
    .if \heat
    ee.srcmb.s16.qacc q0, a11, 0
    .else
    ee.srcmb.s16.qacc q4, a11, 0
    .endif
    ee.orq        q2, q2, q3
    .if \heat
    ee.orq        q2, q2, q0
    .else
    ee.orq        q2, q2, q4
    .endif
    ee.vst.128.ip q2, a2, 16
1:
    wsr.sar       a7
endkernel \name
    .endm

    addend        pip3d_addend_plain, 0
    addend        pip3d_addend_heat, 1

#endif
