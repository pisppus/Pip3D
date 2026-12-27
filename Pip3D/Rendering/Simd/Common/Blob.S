#include "Rendering/Simd/Asm.h"

#if PIP3D_SIMD

    .section .rodata.pip3d_blob, "a", @progbits
    .align 16
pip3d_blob_vec:
    .short -4, -3, -2, -1, 0, 1, 2, 3
    .short 1, 1, 1, 1, 1, 1, 1, 1
    .short 256, 256, 256, 256, 256, 256, 256, 256
pip3d_blob_lanes:
    .short 0x001F, 0x003F, 0x7FFF, 0x0100
pip3d_blob_one:
    .short 1

kernel pip3d_blob_levels, FLASH
    movi          a7, pip3d_blob_vec
    movi          a8, 6
    ee.vld.128.ip q0, a7, 16
    ee.vld.128.ip q2, a7, 16
    ee.vld.128.ip q3, a7, 0
    ee.zero.q     q5
    loopnez       a3, 1f
    ee.ldqa.s16.128.ip a6, 0
    ee.vldbc.16.ip q4, a4, 2
    ee.vldbc.16.ip q6, a5, 2
    ee.vmulas.s16.qacc q4, q2
    ee.vmulas.s16.qacc q6, q0
    ee.srcmb.s16.qacc q7, a8, 0
    ee.vmax.s16   q7, q7, q5
    ee.vmin.s16   q7, q7, q3
    ee.vst.128.ip q7, a2, 16
1:
endkernel pip3d_blob_levels

kernel pip3d_blend_blob, FLASH, 32
    l32i          a8, a1, 32
    rsr           a10, sar
    movi          a9, pip3d_blob_lanes
    movi          a12, 8
    ee.vldbc.16.ip q1, a9, 2
    ee.vldbc.16.ip q2, a9, 2
    loopnez       a5, 1f
    ee.vld.128.ip q5, a3, 16
    ee.vld.128.ip q0, a4, 16
    ee.vldbc.16.ip q3, a9, 2
    ee.vldbc.16.ip q4, a6, 2
    ee.andq       q0, q0, q3
    ee.vldbc.16.ip q3, a9, 2
    addi          a9, a9, -4
    ee.vcmp.lt.s16 q0, q0, q4
    ee.andq       q5, q5, q0
    ee.vld.128.ip q0, a2, 0
    ee.vsubs.s16  q3, q3, q5
    ssai          5
    ee.ldqa.u16.128.ip a8, 0
    ee.andq       q6, q0, q1
    ee.vldbc.16.ip q4, a7, 2
    ee.vmulas.u16.qacc q6, q3
    ee.vmulas.u16.qacc q4, q5
    ee.vsr.32     q6, q0
    ee.srcmb.s16.qacc q7, a12, 0
    ee.andq       q6, q6, q2
    ee.vldbc.16.ip q4, a7, 2
    ee.ldqa.u16.128.ip a8, 0
    ee.vmulas.u16.qacc q6, q3
    ee.vmulas.u16.qacc q4, q5
    ee.vldbc.16.ip q4, a7, 2
    ee.srcmb.s16.qacc q6, a12, 0
    ee.vsl.32     q6, q6
    ee.orq        q7, q7, q6
    ssai          11
    ee.vsr.32     q6, q0
    ee.andq       q6, q6, q1
    ee.ldqa.u16.128.ip a8, 0
    ee.vmulas.u16.qacc q6, q3
    ee.vmulas.u16.qacc q4, q5
    addi          a7, a7, -6
    ee.srcmb.s16.qacc q6, a12, 0
    ee.vsl.32     q6, q6
    ee.orq        q7, q7, q6
    ee.vst.128.ip q7, a2, 16
1:
    wsr.sar       a10
endkernel pip3d_blend_blob

#endif
