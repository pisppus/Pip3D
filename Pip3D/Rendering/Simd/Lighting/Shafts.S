#include "Rendering/Simd/Asm.h"
#include "Rendering/Simd/Lighting/Shafts.hpp"

#if PIP3D_SIMD

kernel pip3d_shaft_rows, IRAM, 48
    l32i          a9, a2, PIP3D_SR_ROWS
    beqz          a9, 9f
    rsr           a8, sar
    s32i          a9, a1, 20
    s32i          a2, a1, 0
    l32i          a9, a2, PIP3D_SR_DST
    s32i          a9, a1, 4
    l32i          a9, a2, PIP3D_SR_DEPTH
    s32i          a9, a1, 8
    l32i          a9, a2, PIP3D_SR_WEIGHTS
    s32i          a9, a1, 12
    l32i          a9, a2, PIP3D_SR_ROW
    s32i          a9, a1, 16
6:
    l32i          a10, a1, 0
    l32i          a15, a1, 12
    l32i          a3, a10, PIP3D_SR_TOP
    l32i          a4, a10, PIP3D_SR_BOTTOM
    l32i          a2, a10, PIP3D_SR_LINE
    l32i          a5, a10, PIP3D_SR_BLOCKS
    ee.vld.128.ip q6, a15, 16
    ee.vld.128.ip q7, a15, 0
    l32i          a9, a10, PIP3D_SR_WSTEP
    movi.n        a7, 8
    add.n         a15, a15, a9
    addi          a15, a15, -16
    s32i          a15, a1, 12
    slli          a11, a5, 1
    loopnez       a11, 7f
    ee.vld.128.ip q0, a3, 16
    ee.zero.qacc
    ee.vld.128.ip q1, a4, 16
    ee.vmulas.s16.qacc q0, q6
    ee.vmulas.s16.qacc q1, q7
    ee.srcmb.s16.qacc q2, a7, 0
    ee.vst.128.ip q2, a2, 16
7:
    l32i          a6, a10, PIP3D_SR_CONSTS
    l32i          a4, a10, PIP3D_SR_LINE
    l32i          a7, a10, PIP3D_SR_DITHER
    l32i          a9, a1, 16
    extui         a11, a9, 0, 2
    addi.n        a9, a9, 1
    s32i          a9, a1, 16
    addx8         a7, a11, a7
    addx8         a7, a11, a7
    movi          a9, PIP3D_SURFACE_WIDTH * 2
    l32i          a2, a1, 4
    l32i          a3, a1, 8
    add.n         a11, a2, a9
    add.n         a9, a3, a9
    s32i          a11, a1, 4
    s32i          a9, a1, 8
    addi          a10, a6, 16
    ee.vld.128.ip q7, a10, 0
    l32i          a9, a6, PIP3D_SHAFT_ZSHIFT
    l32i          a11, a6, PIP3D_SHAFT_LSHIFT
    movi.n        a12, 10
    movi.n        a13, 5
    movi.n        a14, 0
1:
    addi          a10, a6, 32
    ee.vld.128.ip q0, a3, 16
    ee.vld.128.ip q1, a10, 16
    ee.vld.128.ip q2, a10, 16
    ee.andq       q0, q0, q1
    ee.zero.q     q6
    ee.vld.128.ip q1, a10, 16
    ee.vsubs.s16  q2, q0, q2
    ee.vmax.s16   q2, q2, q6
    ee.vmin.s16   q2, q2, q1
    ee.vld.128.ip q1, a10, 16
    wsr.sar       a9
    ee.vmin.s16   q0, q0, q1
    ee.vld.128.ip q1, a10, 16
    ee.vld.128.ip q3, a10, 16
    ee.vmul.s16   q0, q0, q1
    ee.vmul.s16   q2, q2, q3
    ee.vldbc.16.ip q1, a4, 2
    ee.vadds.s16  q0, q0, q2
    ee.vldbc.16.ip q2, a4, 2
    l16ui         a15, a4, 20
    ssai          3
    ee.vmul.s16   q2, q2, q7
    ee.vldbc.16.ip q3, a4, 2
    ee.vadds.s16  q1, q1, q2
    ee.vldbc.16.ip q4, a4, 2
    ee.vmax.s16   q0, q0, q1
    ee.vmul.s16   q4, q4, q7
    bbci          a15, 0, 2f
    ee.vldbc.16.ip q1, a4, 2
    ee.vadds.s16  q3, q3, q4
    ee.vldbc.16.ip q2, a4, 2
    ee.vmul.s16   q2, q2, q7
    ee.vldbc.16.ip q4, a4, 2
    ee.vadds.s16  q1, q1, q2
    ee.vldbc.16.ip q2, a4, 2
    ee.vmax.s16   q0, q0, q1
    ee.vmul.s16   q2, q2, q7
    ee.vldbc.16.ip q1, a4, 2
    ee.vadds.s16  q4, q4, q2
    ee.vldbc.16.ip q2, a4, 2
    ee.vmin.s16   q3, q3, q4
    j             3f
2:
    ee.vadds.s16  q3, q3, q4
    addi          a4, a4, 8
    ee.vldbc.16.ip q1, a4, 2
    ee.vldbc.16.ip q2, a4, 2
3:
    ee.vsubs.s16  q0, q3, q0
    ee.vmul.s16   q2, q2, q7
    ee.vmax.s16   q0, q0, q6
    ee.vadds.s16  q1, q1, q2
    ee.vmax.s16   q1, q1, q6
    ee.zero.accx
    ee.vmulas.s16.accx q0, q0
    ee.zero.qacc
    rur.accx_0    a15
    beqz          a15, 8f
    l16ui         a15, a4, 4
    ee.vmulas.s16.qacc q0, q1
    ee.vld.128.ip q1, a10, 16
    ee.srcmb.s16.qacc q0, a11, 0
    ssai          12
    ee.vmin.s16   q0, q0, q1
    ee.vmul.s16   q1, q0, q0
    bbci          a15, 1, 4f
    ee.vldbc.16.ip q2, a4, 2
    ee.vsubs.s16  q0, q0, q1
    ee.vldbc.16.ip q3, a4, 2
    ssai          3
    ee.vmul.s16   q3, q3, q7
    addi          a4, a4, 8
    ssai          12
    ee.vadds.s16  q2, q2, q3
    ee.vsubs.s16  q3, q6, q2
    ee.vmax.s16   q2, q2, q3
    ee.vld.128.ip q3, a10, 16
    ee.vld.128.ip q1, a10, 16
    ee.vsubs.s16  q2, q3, q2
    ee.vmax.s16   q2, q2, q6
    ee.vmul.s16   q2, q2, q1
    ee.vld.128.ip q1, a10, 16
    ee.vld.128.ip q3, a10, 16
    ee.vmin.s16   q2, q2, q1
    ssai          8
    ee.vsubs.s16  q3, q3, q2
    ee.vmul.s16   q1, q2, q2
    ee.vsubs.s16  q3, q3, q2
    ee.vld.128.ip q4, a2, 0
    ee.vmul.s16   q1, q1, q3
    ee.vld.128.ip q2, a10, 16
    ee.vmul.s16   q0, q0, q1
    ee.vld.128.ip q1, a10, 16
    ee.vmin.s16   q0, q0, q2
    j             5f
4:
    addi          a10, a10, 64
    ee.vsubs.s16  q0, q0, q1
    ee.vld.128.ip q2, a10, 16
    addi          a4, a4, 12
    ee.vld.128.ip q4, a2, 0
    ee.vmin.s16   q0, q0, q2
    ee.vld.128.ip q1, a10, 16
5:
    ee.zero.accx
    ee.vmulas.s16.accx q0, q0
    rur.accx_0    a15
    beqz          a15, 10f

    ee.ldqa.u16.128.ip a7, 0
    ee.vmulas.u16.qacc q0, q1
    ee.vld.128.ip q2, a10, 16
    ee.srcmb.s16.qacc q1, a12, 0
    ee.andq       q3, q4, q2
    ee.vmin.s16   q1, q1, q2
    ssai          5
    ee.vmul.s16   q5, q1, q3
    ee.vsubs.s16  q1, q1, q5
    ee.vadds.s16  q3, q3, q1
    ee.vld.128.ip q1, a10, 16
    ee.vmin.s16   q3, q3, q2

    ee.ldqa.u16.128.ip a7, 0
    ee.vmulas.u16.qacc q0, q1
    ee.vld.128.ip q2, a10, 16
    ee.srcmb.s16.qacc q1, a13, 0
    ee.vmin.s16   q1, q1, q2
    ee.vld.128.ip q2, a10, 16
    ee.andq       q5, q4, q2
    ee.andq       q1, q1, q2
    ssai          11
    ee.vmul.s16   q6, q1, q5
    ee.andq       q6, q6, q2
    ee.vsubs.s16  q1, q1, q6
    ee.vadds.s16  q5, q5, q1
    ee.vld.128.ip q1, a10, 16
    ee.vmin.s16   q5, q5, q2
    ee.orq        q3, q3, q5

    ee.ldqa.u16.128.ip a7, 0
    ee.vmulas.u16.qacc q0, q1
    ee.vld.128.ip q2, a10, 16
    ee.srcmb.s16.qacc q1, a14, 0
    ssai          1
    ee.vsr.32     q5, q4
    ee.andq       q1, q1, q2
    ee.andq       q5, q5, q2
    ssai          15
    ee.vmul.s16   q6, q1, q5
    ee.andq       q6, q6, q2
    ee.vsubs.s16  q1, q1, q6
    ee.vadds.s16  q5, q5, q1
    ssai          1
    ee.andq       q5, q5, q2
    ee.vsl.32     q5, q5
    ee.orq        q3, q3, q5
    ee.vst.128.ip q3, a2, 0
    j             10f
8:
    addi          a4, a4, 12
10:
    addi          a2, a2, 16
    addi          a5, a5, -1
    bnez          a5, 1b
    l32i          a9, a1, 20
    addi.n        a9, a9, -1
    s32i          a9, a1, 20
    bnez          a9, 6b
    wsr.sar       a8
9:
endkernel pip3d_shaft_rows

#endif
