#include "Rendering/Simd/Asm.h"

#if PIP3D_SIMD

    .section .rodata.pip3d_sprite, "a", @progbits
    .align 2
pip3d_sprite_mask_lane:
    .short 0x7FFF
pip3d_sprite_blend_lanes:
    .short 0x7FFF, 256, 0x001F, 0x07E0, 0x7C00, 1024
pip3d_sprite_add_lanes:
    .short 0x7FFF, 0x001F, 0x07E0, 0x7C00, 1024

    .macro sprite_head lanes
    l32i          a8, a1, 64
    s16i          a7, a1, 0
    addi          a9, a1, 0
    movi          a11, \lanes
    movi          a12, 8
    rsr           a10, sar
    addi          a13, a1, 16
    addi          a14, a1, 32
    ee.vld.128.ip q5, a8, 0
    ee.vst.128.ip q5, a13, 0
    ssai          5
    ee.vsl.32     q5, q5
    ee.vst.128.ip q5, a14, 0
    ssai          1
    .endm

kernel pip3d_sprite_tint, IRAM, 32
    rsr           a6, sar
    movi          a9, 8
    loopnez       a3, 1f
    ee.vld.128.ip q0, a2, 0
    ee.vldbc.16.ip q1, a4, 2
    ee.vldbc.16.ip q3, a4, 2
    ee.ldqa.u16.128.ip a5, 0
    ee.andq       q2, q0, q1
    ee.vmulas.u16.qacc q2, q3
    ssai          5
    ee.vldbc.16.ip q1, a4, 2
    ee.srcmb.s16.qacc q7, a9, 0
    ee.vsr.32     q2, q0
    ee.vldbc.16.ip q3, a4, 2
    ee.andq       q2, q2, q1
    ee.ldqa.u16.128.ip a5, 0
    ee.vmulas.u16.qacc q2, q3
    ee.vldbc.16.ip q1, a4, 2
    ee.vldbc.16.ip q3, a4, 2
    ee.srcmb.s16.qacc q6, a9, 0
    ee.vsl.32     q6, q6
    ee.orq        q7, q7, q6
    ssai          11
    ee.vsr.32     q2, q0
    ee.andq       q2, q2, q1
    ee.ldqa.u16.128.ip a5, 0
    ee.vmulas.u16.qacc q2, q3
    addi          a4, a4, -12
    ee.srcmb.s16.qacc q6, a9, 0
    ee.vsl.32     q6, q6
    ee.orq        q7, q7, q6
    ee.vst.128.ip q7, a2, 16
1:
    wsr.sar       a6
endkernel pip3d_sprite_tint

kernel pip3d_sprite_key_mask, IRAM, 32
    s16i          a6, a1, 0
    addi          a7, a1, 0
    ee.vldbc.16   q7, a7
    loopnez       a5, 1f
    ee.vld.128.ip q0, a4, 16
    ee.vld.128.ip q1, a3, 16
    ee.vcmp.eq.s16 q2, q0, q7
    ee.notq       q2, q2
    ee.andq       q1, q1, q2
    ee.vst.128.ip q1, a2, 16
1:
endkernel pip3d_sprite_key_mask

kernel pip3d_sprite_store, IRAM
    movi          a7, pip3d_sprite_mask_lane
    ee.vldbc.16   q7, a7
    loopnez       a6, 1f
    ee.vld.128.ip q2, a3, 0
    ee.vld.128.ip q1, a5, 16
    ee.vld.128.ip q0, a4, 16
    ee.vld.128.ip q4, a2, 0
    ee.andq       q3, q2, q7
    ee.xorq       q5, q2, q1
    ee.vcmp.lt.s16 q3, q3, q1
    ee.xorq       q6, q4, q0
    ee.andq       q5, q5, q3
    ee.andq       q6, q6, q3
    ee.xorq       q2, q2, q5
    ee.xorq       q4, q4, q6
    ee.vst.128.ip q2, a3, 16
    ee.vst.128.ip q4, a2, 16
1:
endkernel pip3d_sprite_store

kernel pip3d_sprite_store_key, IRAM, 32
    movi          a8, pip3d_sprite_mask_lane
    s16i          a7, a1, 0
    addi          a9, a1, 0
    ee.vldbc.16   q7, a8
    ee.vldbc.16   q6, a9
    loopnez       a6, 1f
    ee.vld.128.ip q2, a3, 0
    ee.vld.128.ip q1, a5, 16
    ee.vld.128.ip q0, a4, 16
    ee.vld.128.ip q4, a2, 0
    ee.andq       q3, q2, q7
    ee.vcmp.eq.s16 q5, q0, q6
    ee.vcmp.lt.s16 q3, q3, q1
    ee.notq       q5, q5
    ee.andq       q3, q3, q5
    ee.xorq       q5, q4, q0
    ee.andq       q5, q5, q3
    ee.xorq       q4, q4, q5
    ee.vst.128.ip q4, a2, 16
    ee.xorq       q5, q2, q1
    ee.andq       q5, q5, q3
    ee.xorq       q2, q2, q5
    ee.vst.128.ip q2, a3, 16
1:
endkernel pip3d_sprite_store_key

kernel pip3d_sprite_alpha, IRAM, 64
    sprite_head   pip3d_sprite_blend_lanes
    loopnez       a6, 1f
    ee.vld.128.ip q0, a4, 16
    ee.vld.128.ip q4, a5, 16
    ee.vld.128.ip q5, a3, 16
    ee.vldbc.16.ip q6, a11, 2
    ee.vldbc.16   q2, a9
    ee.andq       q5, q5, q6
    ee.vcmp.lt.s16 q4, q5, q4
    ee.vldbc.16.ip q3, a11, 2
    ee.andq       q2, q2, q4
    ee.vld.128.ip q1, a2, 0
    ee.vsubs.s16  q3, q3, q2
    ee.vldbc.16.ip q4, a11, 2
    ee.andq       q5, q1, q4
    ee.andq       q6, q0, q4
    ee.ldqa.u16.128.ip a13, 0
    ee.vmulas.u16.qacc q5, q3
    ee.vmulas.u16.qacc q6, q2
    ee.vldbc.16.ip q4, a11, 2
    ee.srcmb.s16.qacc q7, a12, 0
    ee.andq       q5, q1, q4
    ee.andq       q6, q0, q4
    ee.ldqa.u16.128.ip a14, 0
    ee.vmulas.u16.qacc q5, q3
    ee.vmulas.u16.qacc q6, q2
    ee.vsr.32     q6, q0
    ee.srcmb.s16.qacc q5, a12, 0
    ee.andq       q5, q5, q4
    ee.orq        q7, q7, q5
    ee.vldbc.16.ip q4, a11, 2
    ee.vsr.32     q5, q1
    ee.andq       q6, q6, q4
    ee.andq       q5, q5, q4
    ee.zero.qacc
    ee.vmulas.u16.qacc q5, q3
    ee.vmulas.u16.qacc q6, q2
    ee.vld.128.ip q5, a8, 0
    ee.vldbc.16.ip q6, a11, 2
    ee.vmulas.u16.qacc q5, q6
    ee.srcmb.s16.qacc q6, a12, 0
    ee.andq       q6, q6, q4
    ee.vsl.32     q6, q6
    ee.orq        q7, q7, q6
    ee.vst.128.ip q7, a2, 16
    addi          a11, a11, -12
1:
    wsr.sar       a10
endkernel pip3d_sprite_alpha

kernel pip3d_sprite_add, IRAM, 64
    sprite_head   pip3d_sprite_add_lanes
    loopnez       a6, 1f
    ee.vld.128.ip q0, a4, 16
    ee.vld.128.ip q4, a5, 16
    ee.vld.128.ip q5, a3, 16
    ee.vldbc.16.ip q6, a11, 2
    ee.vldbc.16   q7, a9
    ee.andq       q5, q5, q6
    ee.vcmp.lt.s16 q4, q5, q4
    ee.vld.128.ip q1, a2, 0
    ee.andq       q0, q0, q4
    ee.vldbc.16.ip q4, a11, 2
    ee.andq       q6, q0, q4
    ee.ldqa.u16.128.ip a13, 0
    ee.vmulas.u16.qacc q6, q7
    ee.andq       q6, q1, q4
    ee.srcmb.s16.qacc q5, a12, 0
    ee.vadds.s16  q5, q5, q6
    ee.vmin.s16   q2, q5, q4
    ee.vldbc.16.ip q4, a11, 2
    ee.andq       q6, q0, q4
    ee.ldqa.u16.128.ip a14, 0
    ee.vmulas.u16.qacc q6, q7
    ee.andq       q6, q1, q4
    ee.srcmb.s16.qacc q5, a12, 0
    ee.andq       q5, q5, q4
    ee.vadds.s16  q5, q5, q6
    ee.vmin.s16   q5, q5, q4
    ee.orq        q2, q2, q5
    ee.vldbc.16.ip q4, a11, 2
    ee.vsr.32     q6, q0
    ee.andq       q6, q6, q4
    ee.zero.qacc
    ee.vmulas.u16.qacc q6, q7
    ee.vld.128.ip q5, a8, 0
    ee.vldbc.16.ip q6, a11, 2
    ee.vmulas.u16.qacc q5, q6
    ee.srcmb.s16.qacc q5, a12, 0
    ee.andq       q5, q5, q4
    ee.vsr.32     q6, q1
    ee.andq       q6, q6, q4
    ee.vadds.s16  q5, q5, q6
    ee.vmin.s16   q5, q5, q4
    ee.vsl.32     q5, q5
    ee.orq        q2, q2, q5
    ee.vst.128.ip q2, a2, 16
    addi          a11, a11, -10
1:
    wsr.sar       a10
endkernel pip3d_sprite_add

#endif
