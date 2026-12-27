#include "Rendering/Simd/Asm.h"

#if PIP3D_SIMD

kernel pip3d_shift_runs, FLASH, 32
    bcast16i      q4, 0xF800, 0, a12, a13
    bcast16i      q6, 0x07E0, 2, a12, a13
    bcast16i      q5, 0x001F, 4, a12, a13
2:
    l16ui         a6, a4, 0
    l16si         a7, a4, 2
    addi          a4, a4, 4
    sub           a8, a3, a7
    add           a10, a3, a7
    movi          a9, -16
    and           a11, a10, a9
    and           a9, a8, a9
    addi          a9, a9, 16
    addi          a11, a11, 16
    loopnez       a6, 1f
    ee.ld.128.usar.ip q0, a8, 16
    ee.vld.128.ip q1, a9, 16
    ee.vld.128.ip q7, a3, 16
    ee.src.q      q2, q0, q1
    ee.ld.128.usar.ip q0, a10, 16
    ee.vld.128.ip q1, a11, 16
    ee.andq       q2, q2, q4
    ee.src.q      q3, q0, q1
    ee.andq       q3, q3, q5
    ee.andq       q7, q7, q6
    ee.orq        q2, q2, q3
    ee.orq        q2, q2, q7
    ee.vst.128.ip q2, a2, 16
1:
    addi          a5, a5, -1
    bnez          a5, 2b
endkernel pip3d_shift_runs

kernel pip3d_vignette565, FLASH
    addi          a7, a6, 16
    rsr           a8, sar
    ssai          8
    ee.vld.128.ip q5, a5, 0
    loopnez       a3, 1f
    ee.vldbc.16.ip q6, a4, 2
    ee.zero.q     q1
    ee.vmul.s16   q4, q5, q6
    ee.vldbc.16.ip q7, a4, 2
    ee.vmul.s16   q4, q4, q4
    ee.vldbc.16.ip q6, a4, 2
    ee.vadds.s16  q4, q4, q7
    ee.vmax.s16   q4, q4, q1
    ee.vmul.s16   q4, q4, q4
    ee.vldbc.16.ip q7, a4, 2
    ee.vmul.s16   q4, q4, q6
    ee.vld.128.ip q0, a2, 0
    ee.vldbc.16.ip q6, a4, 2
    ee.vmin.s16   q4, q4, q7
    ee.vsr.32     q1, q0
    ee.vldbc.16.ip q7, a4, 2
    ee.andq       q1, q1, q6
    ee.vsubs.s16  q7, q7, q1
    ee.vmul.s16   q7, q7, q4
    ee.vld.128.ip q2, a6, 0
    ee.vadds.s16  q1, q1, q7
    ee.vadds.s16  q1, q1, q2
    ee.andq       q1, q1, q6
    ee.vldbc.16.ip q6, a4, 2
    ee.vsl.32     q3, q1
    ee.vldbc.16.ip q7, a4, 2
    ee.andq       q1, q0, q6
    ee.vsubs.s16  q7, q7, q1
    ee.vmul.s16   q7, q7, q4
    ee.vld.128.ip q2, a7, 0
    ee.vadds.s16  q1, q1, q7
    ee.vadds.s16  q1, q1, q2
    ee.andq       q1, q1, q6
    ee.vldbc.16.ip q6, a4, 2
    ee.orq        q3, q3, q1
    ee.vldbc.16.ip q2, a4, 2
    ee.andq       q1, q0, q6
    ee.vldbc.16.ip q7, a4, 2
    ee.vmul.s16   q1, q1, q2
    ee.vld.128.ip q2, a6, 0
    ee.vsubs.s16  q7, q7, q1
    ee.vmul.s16   q7, q7, q4
    ee.vldbc.16.ip q6, a4, 2
    ee.vadds.s16  q1, q1, q7
    ee.vadds.s16  q1, q1, q2
    ee.vldbc.16.ip q2, a4, 2
    ee.andq       q1, q1, q6
    ee.vmul.s16   q1, q1, q2
    ee.orq        q3, q3, q1
    ee.vst.128.ip q3, a2, 16
    ee.vldbc.16.ip q6, a4, 2
    ee.vadds.s16  q5, q5, q6
    addi          a4, a4, -28
1:
    wsr.sar       a8
endkernel pip3d_vignette565

kernel pip3d_grade565, FLASH
    l32i          a8, a1, 16
    l32i          a9, a1, 20
    l32i          a10, a1, 24
    l32i          a11, a1, 28
    rsr           a12, sar
    ssai          3
    ee.vldbc.16.ip q6, a4, 2
    ee.vldbc.16.ip q7, a4, 2
    loopnez       a3, 1f
    ee.vld.128.ip q0, a2, 0
    ee.vld.128.ip q3, a6, 16
    ee.vsr.32     q1, q0
    ee.vld.128.ip q5, a6, 16
    ee.andq       q1, q1, q3
    ee.vld.128.ip q3, a6, -32
    ee.zero.qacc
    ee.vsl.32     q2, q0
    ee.vmulas.s16.qacc.ldbc.incp q6, a4, q1, q6
    ee.andq       q0, q0, q3
    ee.andq       q2, q2, q5
    ee.vmulas.s16.qacc.ldbc.incp q7, a4, q0, q7
    ee.vld.128.ip q5, a11, 0
    ee.vmulas.s16.qacc.ldbc.incp q6, a4, q2, q6
    ee.vldbc.16.ip q3, a5, 2
    ee.vadds.s16  q5, q5, q7
    ee.vmulas.s16.qacc.ldbc.incp q7, a4, q3, q5
    ee.zero.q     q5
    ee.srcmb.s16.qacc q3, a8, 0
    ee.zero.qacc
    ee.vmax.s16.ld.incp q5, a7, q3, q3, q5
    ee.vmulas.s16.qacc.ldbc.incp q6, a4, q1, q6
    ee.vmin.s16.ld.incp q5, a7, q3, q3, q5
    ee.vmulas.s16.qacc.ldbc.incp q7, a4, q0, q7
    ee.vmul.s16   q4, q3, q5
    ee.vld.128.ip q5, a11, 0
    ee.vmulas.s16.qacc.ldbc.incp q6, a4, q2, q6
    ee.vldbc.16.ip q3, a5, 2
    ee.vadds.s16  q5, q5, q7
    ee.vmulas.s16.qacc.ldbc.incp q7, a4, q3, q5
    ee.zero.q     q5
    ee.srcmb.s16.qacc q3, a9, 0
    ee.zero.qacc
    ee.vmax.s16.ld.incp q5, a7, q3, q3, q5
    ee.vmulas.s16.qacc.ldbc.incp q6, a4, q1, q6
    ee.vmin.s16.ld.incp q5, a7, q3, q3, q5
    ee.vmulas.s16.qacc.ldbc.incp q7, a4, q0, q7
    ee.vmul.s16   q3, q3, q5
    ee.vld.128.ip q5, a11, 0
    ee.orq        q4, q4, q3
    ee.vmulas.s16.qacc.ldbc.incp q6, a4, q2, q6
    ee.vldbc.16.ip q3, a5, 2
    ee.vadds.s16  q5, q5, q7
    ee.vmulas.s16.qacc.ldbc.incp q7, a4, q3, q5
    ee.zero.q     q5
    ee.srcmb.s16.qacc q3, a10, 0
    addi          a4, a4, -24
    ee.vmax.s16.ld.incp q5, a7, q3, q3, q5
    addi          a5, a5, -6
    ee.vmin.s16.ld.incp q5, a7, q3, q3, q5
    ee.vmul.s16   q3, q3, q5
    addi          a7, a7, -96
    ee.orq        q4, q4, q3
    ee.vst.128.ip q4, a2, 16
1:
    wsr.sar       a12
endkernel pip3d_grade565

#endif
