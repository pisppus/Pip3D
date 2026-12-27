#include "Rendering/Simd/Asm.h"
#include "Rendering/Simd/Lighting/Lamps.hpp"

#if PIP3D_SIMD

kernel pip3d_expand_cells, IRAM_LIT
    rsr           a9, sar
    addi          a7, a3, 2
    addi          a8, a4, 2
    ssai          2
    loopnez       a5, 1f
    ee.ld.128.usar.ip q0, a7, 16
    ee.vld.128.ip q6, a6, 16
    ee.vld.128.ip q1, a7, 0
    ee.vmul.s16   q2, q0, q6
    ee.src.q      q4, q0, q1
    ee.ld.128.usar.ip q0, a8, 16
    ee.vld.128.ip q7, a6, 16
    ee.vld.128.ip q1, a8, 0
    ee.vmul.s16   q4, q4, q6
    ee.src.q      q5, q0, q1
    ee.vmul.s16   q0, q0, q7
    ee.vmul.s16   q5, q5, q7
    ee.vadds.s16  q2, q2, q0
    ee.vadds.s16  q3, q4, q5
    ee.vld.128.ip q6, a6, 16
    ee.vsubs.s16  q4, q3, q2
    ee.vmul.s16   q5, q4, q6
    ee.vld.128.ip q6, a6, 16
    ee.vadds.s16  q5, q2, q5
    ee.vmul.s16   q0, q4, q6
    ee.vld.128.ip q6, a6, 16
    ee.vadds.s16  q0, q2, q0
    ee.vmul.s16   q1, q4, q6
    ee.vld.128.ip q6, a6, 16
    ee.vadds.s16  q1, q2, q1
    ee.vld.128.ip q7, a6, -96
    ee.vmax.s16   q2, q2, q6
    ee.vmax.s16   q5, q5, q6
    ee.vmax.s16   q0, q0, q6
    ee.vmax.s16   q1, q1, q6
    ee.vmin.s16   q2, q2, q7
    ee.vmin.s16   q5, q5, q7
    ee.vmin.s16   q0, q0, q7
    ee.vmin.s16   q1, q1, q7
    ee.vzip.16    q2, q5
    ee.vzip.16    q0, q1
    ee.vzip.32    q2, q0
    ee.vst.128.ip q2, a2, 16
    ee.vzip.32    q5, q1
    ee.vst.128.ip q0, a2, 16
    ee.vst.128.ip q5, a2, 16
    ee.vst.128.ip q1, a2, 16
1:
    wsr.sar       a9
endkernel pip3d_expand_cells

    .macro lampchan n
    ee.ldqa.u16.128.ip a5, 0
    ee.vmul.s16   q4, q1, q5
    ee.vld.128.ip q6, a6, 16
    ee.vmulas.u16.qacc q4, q6
.if \n >= 2
    ee.vmul.s16   q4, q2, q5
    ee.vld.128.ip q6, a6, 16
    ee.vmulas.u16.qacc q4, q6
.endif
.if \n >= 3
    ee.vmul.s16   q4, q3, q5
    ee.vld.128.ip q6, a6, 16
    ee.vmulas.u16.qacc q4, q6
.endif
    .endm

    .macro lampalbedo sar, last
    ee.vld.128.ip q4, a7, 16
    ee.vld.128.ip q5, a7, 16
    ee.andq       q4, q0, q4
    ssai          \sar
    ee.vmul.u16   q5, q4, q5
    ee.vld.128.ip q6, a7, 16
    ee.vadds.s16  q5, q5, q6
    ee.vld.128.ip q6, a7, \last
    ee.vmin.s16   q5, q5, q6
    ssai          11
    .endm

    .macro lampadd name, n
kernel \name, IRAM_LIT, 16
    rsr           a8, sar
    movi          a9, 5
    movi          a10, 10
    movi          a11, 0
    loopnez       a4, 1f
    ee.vld.128.ip q0, a2, 0
.if \n == 1
    ee.vld.128.ip q1, a3, 16
.elseif \n == 2
    ee.vld.128.ip q1, a3, PIP3D_LAMP_STRIDE
    ee.vld.128.ip q2, a3, 16 - PIP3D_LAMP_STRIDE
.else
    ee.vld.128.ip q1, a3, PIP3D_LAMP_STRIDE
    ee.vld.128.ip q2, a3, PIP3D_LAMP_STRIDE
    ee.vld.128.ip q3, a3, 16 - 2 * PIP3D_LAMP_STRIDE
.endif
    lampalbedo    4, 16
    lampchan      \n
    ee.vld.128.ip q6, a6, 16
    ee.srcmb.s16.qacc q4, a10, 0
    ee.vmin.s16   q4, q4, q6
    ee.andq       q7, q0, q6
    ssai          5
    ee.vmul.s16   q5, q4, q7
    ee.vsubs.s16  q4, q4, q5
    ee.vadds.s16  q7, q7, q4
    ee.vmin.s16   q7, q7, q6
    lampalbedo    11, 16
    lampchan      \n
    ee.srcmb.s16.qacc q4, a9, 0
    ee.vld.128.ip q5, a6, 16
    ee.vmin.s16   q4, q4, q5
    ee.vld.128.ip q5, a6, 16
    ee.andq       q4, q4, q5
    ee.andq       q6, q0, q5
    ee.vmul.s16   q6, q4, q6
    ee.andq       q6, q6, q5
    ee.vsubs.s16  q4, q4, q6
    ee.andq       q6, q0, q5
    ee.vadds.s16  q6, q6, q4
    ee.vmin.s16   q6, q6, q5
    ee.orq        q7, q7, q6
    lampalbedo    15, -11 * 16
    lampchan      \n
    ee.srcmb.s16.qacc q4, a11, 0
    ee.vld.128.ip q5, a6, -(3 * \n + 3) * 16
    ee.andq       q4, q4, q5
    ssai          1
    ee.vsr.32     q6, q0
    ee.andq       q6, q6, q5
    ssai          15
    ee.vmul.s16   q1, q4, q6
    ee.andq       q1, q1, q5
    ee.vsubs.s16  q4, q4, q1
    ee.vadds.s16  q6, q6, q4
    ee.andq       q6, q6, q5
    ssai          1
    ee.vsl.32     q6, q6
    ee.orq        q7, q7, q6
    ee.vst.128.ip q7, a2, 16
1:
    wsr.sar       a8
endkernel \name
    .endm

kernel pip3d_lamp_shape, IRAM_LIT, 16
    rsr           a6, sar
    ee.vld.128.ip q7, a4, 16
    ee.vld.128.ip q6, a4, 16
    ee.vld.128.ip q5, a4, 16
    ee.vld.128.ip q4, a4, 16
    ee.vld.128.ip q3, a4, -64
    loopnez       a3, 1f
    ee.vld.128.ip q0, a2, 0
    ssai          10
    ee.vmul.s16   q1, q0, q0
    ee.vadds.s16  q2, q0, q0
    ee.vsubs.s16  q2, q7, q2
    ee.vmul.s16   q1, q1, q2
    ee.vmul.s16   q1, q1, q3
    ee.vmax.s16   q2, q1, q6
    ee.vsubs.s16  q2, q2, q6
    ee.vmin.s16   q0, q2, q5
    ee.vsubs.s16  q2, q2, q0
    ssai          11
    ee.vmul.s16   q0, q0, q0
    ee.vadds.s16  q2, q2, q0
    ee.vsubs.s16  q1, q1, q2
    ee.vmin.s16   q1, q1, q4
    ee.vst.128.ip q1, a2, 16
1:
    wsr.sar       a6
endkernel pip3d_lamp_shape

    lampadd       pip3d_lamp_add1, 1
    lampadd       pip3d_lamp_add2, 2
    lampadd       pip3d_lamp_add3, 3

#endif
