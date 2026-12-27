#include "Rendering/Simd/Asm.h"
#include "Rendering/Simd/Rasterizer/Decal.hpp"

#if PIP3D_SIMD

    .macro dc_chans
    l32i          a8, a2, PIP3D_DJ_SAR
    l32i          a9, a2, PIP3D_DJ_SAR + 4
    l32i          a12, a2, PIP3D_DJ_SAR + 8
    addi          a10, a1, 124
    ee.vldbc.16   q0, a10
    ee.vld.128.ip q4, a11, 16
    addi          a10, a1, 112
    ee.vldbc.16   q5, a10
    ee.vld.128.ip q6, a11, 16
    ee.vadds.s16  q0, q0, q4
    addi          a10, a1, 128
    ee.vldbc.16   q1, a10
    wsr.sar       a8
    ee.vmul.s16   q0, q0, q3
    ee.vadds.s16  q5, q5, q6
    ee.vld.128.ip q4, a11, 16
    addi          a10, a1, 116
    ee.vldbc.16   q7, a10
    ee.vadds.s16  q0, q0, q5
    ee.vld.128.ip q6, a11, 16
    ee.vadds.s16  q1, q1, q4
    addi          a10, a1, 132
    ee.vldbc.16   q2, a10
    wsr.sar       a9
    ee.vmul.s16   q1, q1, q3
    ee.vadds.s16  q7, q7, q6
    ee.vld.128.ip q4, a11, 16
    addi          a10, a1, 120
    ee.vldbc.16   q5, a10
    ee.vadds.s16  q1, q1, q7
    ee.vld.128.ip q6, a11, 16
    ee.vadds.s16  q2, q2, q4
    wsr.sar       a12
    ee.vmul.s16   q2, q2, q3
    ee.vadds.s16  q5, q5, q6
    ee.zero.q     q7
    ee.vadds.s16  q2, q2, q5
    .endm

    .macro dc_sg i
    l16ui         a9, a1, 80 + 2 * \i
    addx2         a9, a9, a6
    l16ui         a10, a9, 0
    l16ui         a12, a9, 2
    add           a9, a9, a14
    l16ui         a15, a9, 0
    l16ui         a8, a9, 2
    s16i          a10, a1, 192 + 2 * \i
    s16i          a12, a1, 208 + 2 * \i
    s16i          a15, a1, 224 + 2 * \i
    s16i          a8, a1, 240 + 2 * \i
    .endm

    .macro dc_spass dst, alpha
    addmi         a9, a2, 256
    addi          a9, a9, 160
    .if \alpha
    addi          a10, a2, PIP3D_DJ_V + 13 * 16
    ee.vld.128.ip q7, a10, 0
    ssai          8
    .else
    addi          a10, a9, 48
    ee.vld.128.ip q7, a10, 0
    .endif
    addi          a10, a1, 192
    .irp r,0,1,2,3
    ee.vld.128.ip q\r, a10, 16
    .if \alpha
    ee.vmul.u16   q\r, q\r, q7
    .else
    ee.andq       q\r, q\r, q7
    .endif
    .endr
    addi          a10, a1, 160
    ee.vld.128.ip q4, a10, 0
    addi          a10, a9, 32
    ee.vld.128.ip q7, a10, 0
    ee.vsubs.s16  q5, q7, q4
    addi          a10, a1, 176
    ee.vld.128.ip q6, a10, 0
    ee.vsubs.s16  q7, q7, q6
    ssai          0
    ee.vmul.u16   q0, q0, q5
    ee.vmul.u16   q1, q1, q4
    ee.vadds.s16  q0, q0, q1
    ee.vmul.u16   q2, q2, q5
    ee.vmul.u16   q3, q3, q4
    ee.vadds.s16  q2, q2, q3
    ssai          4
    ee.vmul.u16   q0, q0, q7
    ee.vmul.u16   q2, q2, q6
    ee.vadds.s16  q0, q0, q2
    addi          a10, a2, PIP3D_DJ_V + 13 * 16
    ee.vld.128.ip q1, a10, 0
    ee.vmul.u16   q0, q0, q1
    addi          a10, a1, \dst
    ee.vst.128.ip q0, a10, 0
    .endm

    .macro dc_tex2 i
    l16ui         a9, a1, 80 + 2 * \i
    l16ui         a10, a1, 82 + 2 * \i
    addx2         a9, a9, a6
    addx2         a10, a10, a6
    l16ui         a9, a9, 0
    l16ui         a10, a10, 0
    s16i          a9, a1, 160 + 2 * \i
    s16i          a10, a1, 162 + 2 * \i
    .endm

    .macro dd_cover
    ssai          7
    ee.vmul.u16   q4, q1, q3
    ee.vadds.s16  q1, q1, q4
    .endm

    .macro dd_mix bgc, col
    ee.ldqa.u16.128.ip a12, 0
    ee.vmulas.u16.qacc \bgc, q6
    ee.vmulas.u16.qacc \col, q1
    ee.srcmb.s16.qacc \bgc, a15, 0
    .endm

    .macro dd_pchan sh
    ee.vld.128.ip q3, a13, 16
    ssai          16
    ee.vmul.u16   q3, q2, q3
    ee.vld.128.ip q5, a13, 16
    .if \sh
    ssai          \sh
    ee.vsr.32     q4, q0
    ee.andq       q4, q4, q5
    .else
    ee.andq       q4, q0, q5
    .endif
    dd_mix        q4, q3
    .endm

    .macro dd_schan sh
    ee.vld.128.ip q3, a13, 16
    ssai          7
    ee.vmul.u16   q3, q2, q3
    ee.vsubs.s16  q3, q3, q6
    ssai          8
    ee.vmul.s16   q3, q3, q1
    ee.vadds.s16  q3, q3, q6
    ee.vld.128.ip q5, a13, 16
    .if \sh
    ssai          \sh
    ee.vsr.32     q4, q0
    ee.andq       q4, q4, q5
    .else
    ee.andq       q4, q0, q5
    .endif
    ee.ldqa.u16.128.ip a12, 0
    ee.vmulas.u16.qacc q4, q3
    ee.srcmb.s16.qacc q4, a15, 0
    ee.vmin.s16   q4, q4, q5
    .endm

    .macro dd_tchan sh
    ee.vld.128.ip q5, a13, 16
    .if \sh
    ssai          \sh
    ee.vsr.32     q3, q2
    ee.andq       q3, q3, q5
    .else
    ee.andq       q3, q2, q5
    .endif
    ee.vld.128.ip q4, a13, 16
    ssai          8
    ee.vmul.u16   q3, q3, q4
    .if \sh
    ssai          \sh
    ee.vsr.32     q4, q0
    ee.andq       q4, q4, q5
    .else
    ee.andq       q4, q0, q5
    .endif
    dd_mix        q4, q3
    .endm

    .macro dd_blend kind
    ee.movi.32.a  q1, a8, 0
    ee.movi.32.a  q1, a9, 1
    ee.movi.32.a  q1, a10, 2
    ee.movi.32.a  q1, a12, 3
    or            a8, a8, a9
    or            a10, a10, a12
    or            a8, a8, a10
    bnez          a8, 7f
    addi          a5, a5, 16
    j             8f
7:
    l32i          a12, a2, PIP3D_DJ_DITH
    movi          a15, 8
    ee.vld.128.ip q0, a5, 0
    .if \kind == 1
    ee.vld.128.ip q3, a13, 16
    ee.andq       q2, q2, q3
    ee.vld.128.ip q6, a13, 16
    dd_schan      11
    ee.vsl.32     q7, q4
    dd_schan      5
    ee.vsl.32     q4, q4
    ee.orq        q7, q7, q4
    dd_schan      0
    .else
    ee.vld.128.ip q7, a13, 16
    ee.vsubs.s16  q6, q7, q1
    .if \kind == 0
    ee.vld.128.ip q3, a13, 16
    ee.andq       q2, q2, q3
    dd_pchan      11
    ee.vsl.32     q7, q4
    dd_pchan      5
    ee.vsl.32     q4, q4
    ee.orq        q7, q7, q4
    dd_pchan      0
    .else
    dd_tchan      11
    ee.vsl.32     q7, q4
    dd_tchan      5
    ee.vsl.32     q4, q4
    ee.orq        q7, q7, q4
    dd_tchan      0
    .endif
    .endif
    ee.orq        q7, q7, q4
    ee.vst.128.ip q7, a5, 16
8:
    .endm

    .macro dc_kernel name, mode, kind
kernel \name, FLASH, 320
    l32i          a3, a2, PIP3D_DJ_Z
    l32i          a4, a2, PIP3D_DJ_GROUPS
    l32i          a5, a2, PIP3D_DJ_FB
    l32i          a6, a2, PIP3D_DJ_TEX
    l32i          a7, a2, PIP3D_DJ_X0
    addi          a11, a2, PIP3D_DJ_V
    .if \mode == 2
    l16ui         a14, a2, PIP3D_DJ_V + 15 * 16
    slli          a14, a14, 1
    .else
    l32i          a14, a2, PIP3D_DJ_KEY
    .endif
    rsr           a8, sar
    s32i          a8, a1, 148
    addi          a9, a2, PIP3D_DJ_STEP + 24
    ee.vldbc.16   q0, a9
    addi          a10, a2, PIP3D_DJ_V + 17 * 16
    ee.vst.128.ip q0, a10, 16
    addi          a9, a2, PIP3D_DJ_STEP + 28
    ee.vldbc.16   q0, a9
    ee.vst.128.ip q0, a10, 0
    beqz          a4, 9f
1:
    addi          a10, a2, PIP3D_DJ_ACC
    ee.vld.128.ip q0, a10, 16
    ee.vld.128.ip q1, a10, 16
    ee.vld.128.ip q2, a10, 16
    ee.vld.128.ip q3, a10, 0
    ee.vadds.s32  q4, q0, q2
    ee.vadds.s32  q5, q1, q3
    addi          a10, a2, PIP3D_DJ_ACC
    ee.vst.128.ip q4, a10, 16
    ee.vst.128.ip q5, a10, 0
    ssai          12
    ee.vsr.32     q0, q0
    ee.vsr.32     q1, q1
    addi          a10, a1, 112
    ee.vst.128.ip q0, a10, 16
    ee.vst.128.ip q1, a10, 0
    s16i          a7, a1, 144
    ee.vld.128.ip q0, a3, 16
    ee.vld.128.ip q1, a11, 16
    ee.andq       q0, q0, q1
    ee.vld.128.ip q1, a11, 16
    ee.vsubs.s16  q2, q0, q1
    ee.vld.128.ip q1, a11, 16
    ee.vcmp.lt.s16 q3, q2, q1
    ee.zero.q     q1
    ee.vcmp.lt.s16 q4, q2, q1
    ee.notq       q4, q4
    ee.andq       q3, q3, q4
    ee.vst.128.ip q3, a1, 0
    ee.vld.128.ip q1, a11, 16
    ee.vsubs.s16  q1, q0, q1
    ee.vld.128.ip q2, a11, 16
    l32i          a8, a2, PIP3D_DJ_SX
    wsr.sar       a8
    ee.vmul.s16   q1, q1, q2
    ee.zero.q     q2
    ee.vsubs.s16  q2, q2, q1
    ee.orq        q3, q2, q2
    l32i          a8, a2, PIP3D_DJ_N
    ssai          15
    loopnez       a8, 3f
    ee.vmul.s16   q4, q1, q3
    ee.vsubs.s16  q3, q2, q4
3:
    dc_chans
    .if \mode == 2
    addmi         a9, a2, 256
    addi          a9, a9, 160
    ee.vld.128.ip q3, a9, 16
    ee.vsubs.s16  q0, q0, q3
    ee.vsubs.s16  q1, q1, q3
    .endif
    ee.vld.128.ip q3, a11, 16
    ee.vsubs.s16  q5, q7, q2
    ee.vcmp.lt.s16 q4, q0, q7
    ee.vld.128.ip q6, a11, 16
    ee.vmax.s16   q5, q2, q5
    ee.vcmp.lt.s16 q2, q0, q3
    ee.notq       q4, q4
    ee.andq       q4, q4, q2
    ee.vcmp.lt.s16 q2, q1, q7
    ee.notq       q2, q2
    ee.vcmp.lt.s16 q3, q1, q3
    ee.andq       q2, q2, q3
    ee.andq       q4, q4, q2
    ee.vcmp.lt.s16 q3, q5, q6
    ee.vsubs.s16  q5, q6, q5
    ee.vld.128.ip q6, a11, 16
    ee.andq       q4, q4, q3
    ee.vld.128.ip q7, a11, 16
    ssai          2
    ee.vmul.s16   q5, q5, q6
    ee.vld.128.ip q3, a11, 16
    ee.vmin.s16   q5, q5, q7
    addi          a10, a1, 96
    ee.vst.128.ip q5, a10, 0
    .if \mode == 2
    ee.vld.128.ip q5, a9, 0
    ee.andq       q7, q0, q5
    addi          a10, a1, 160
    ee.vst.128.ip q7, a10, 0
    ee.andq       q7, q1, q5
    addi          a10, a1, 176
    ee.vst.128.ip q7, a10, 0
    .endif
    ssai          4
    ee.vmul.s16   q1, q1, q6
    addi          a10, a1, 144
    ee.vldbc.16   q2, a10
    ee.vmul.s16   q0, q0, q6
    ee.vld.128.ip q5, a11, 16
    ssai          0
    ee.vmul.s16   q1, q1, q3
    ee.vadds.s16  q2, q2, q5
    ee.vld.128.ip q5, a11, 16
    ee.vld.128.ip q3, a11, 16
    ee.vadds.s16  q0, q0, q1
    ee.vcmp.lt.s16 q5, q5, q2
    ee.vcmp.lt.s16 q3, q2, q3
    ee.vld.128.ip q6, a1, 0
    ee.andq       q5, q5, q3
    ee.andq       q4, q4, q5
    ee.andq       q4, q4, q6
    ee.andq       q0, q0, q4
    addi          a10, a1, 80
    ee.vst.128.ip q0, a10, 0
    .if \mode == 2
    addi          a10, a1, 64
    ee.vst.128.ip q4, a10, 0
    dc_sg         0
    dc_sg         1
    dc_sg         2
    dc_sg         3
    dc_sg         4
    dc_sg         5
    dc_sg         6
    dc_sg         7
    dc_spass      256, 1
    dc_spass      272, 0
    addi          a10, a1, 256
    ee.vld.128.ip q0, a10, 0
    addi          a10, a2, PIP3D_DJ_STRENGTH
    ee.vldbc.16   q1, a10
    ssai          8
    ee.vmul.u16   q0, q0, q1
    addi          a10, a1, 96
    ee.vld.128.ip q1, a10, 0
    ee.vmul.u16   q0, q0, q1
    addi          a10, a1, 64
    ee.vld.128.ip q1, a10, 0
    ee.andq       q1, q0, q1
    addi          a10, a1, 272
    ee.vld.128.ip q2, a10, 0
    movi          a13, PIP3D_DJ_V + 16 * PIP3D_DC_BLK
    add           a13, a13, a2
    ee.vld.128.ip q3, a13, 16
    dd_cover
    .elseif \mode == 1
    dc_tex2       0
    dc_tex2       2
    dc_tex2       4
    dc_tex2       6
    addi          a10, a1, 160
    ee.vld.128.ip q2, a10, 0
    addi          a10, a2, PIP3D_DJ_KEY
    ee.vldbc.16   q3, a10
    ee.vcmp.eq.s16 q3, q2, q3
    ee.notq       q3, q3
    addi          a10, a2, PIP3D_DJ_STRENGTH
    ee.vldbc.16   q1, a10
    ee.andq       q1, q1, q3
    addi          a10, a1, 96
    ee.vld.128.ip q4, a10, 0
    ssai          8
    ee.vmul.u16   q1, q1, q4
    movi          a13, PIP3D_DJ_V + 16 * PIP3D_DC_BLK
    add           a13, a13, a2
    ee.vld.128.ip q3, a13, 16
    dd_cover
    ee.vld.128.ip q3, a13, 16
    ee.vmin.s16   q1, q1, q3
    .else
    dc_tex2       0
    dc_tex2       2
    dc_tex2       4
    dc_tex2       6
    addi          a10, a1, 160
    ee.vld.128.ip q2, a10, 0
    movi          a13, PIP3D_DJ_V + 16 * PIP3D_DC_BLK
    add           a13, a13, a2
    ee.vld.128.ip q3, a13, 16
    ssai          8
    ee.vmul.u16   q1, q2, q3
    addi          a10, a2, PIP3D_DJ_STRENGTH
    ee.vldbc.16   q4, a10
    ee.vmul.u16   q1, q1, q4
    addi          a10, a1, 96
    ee.vld.128.ip q4, a10, 0
    ee.vmul.u16   q1, q1, q4
    dd_cover
    .endif
    dd_blend      \kind
    addi          a7, a7, 8
    addi          a11, a2, PIP3D_DJ_V
    addi          a4, a4, -1
    bnez          a4, 1b
9:
    l32i          a8, a1, 148
    wsr.sar       a8
endkernel \name
    .endm

    dc_kernel     pip3d_decal_mono_paint, 0, 0
    dc_kernel     pip3d_decal_mono_shade, 0, 1
    dc_kernel     pip3d_decal_smooth_paint, 2, 0
    dc_kernel     pip3d_decal_smooth_shade, 2, 1
    dc_kernel     pip3d_decal_color_tint, 1, 2

    .macro db_setup
    l32i          a3, a2, PIP3D_DB_FB
    l32i          a4, a2, PIP3D_DB_A
    l32i          a5, a2, PIP3D_DB_T
    l32i          a6, a2, PIP3D_DB_GROUPS
    addi          a8, a2, PIP3D_DB_V
    addi          a9, a2, PIP3D_DB_V + 16
    addi          a10, a2, PIP3D_DB_V + 32
    addi          a7, a2, PIP3D_DB_V + 48
    addi          a11, a2, PIP3D_DB_V + 64
    addi          a12, a2, PIP3D_DB_V + 80
    addi          a13, a2, PIP3D_DB_V + 96
    addi          a14, a2, PIP3D_DB_V + 112
    movi          a15, 8
    rsr           a2, sar
    .endm

    .macro db_mix bgc, col
    ee.ldqa.u16.128.ip a7, 0
    ee.vmulas.u16.qacc \bgc, q6
    ee.vmulas.u16.qacc \col, q1
    ee.srcmb.s16.qacc \bgc, a15, 0
    .endm

kernel pip3d_decal_paint, FLASH, 16
    db_setup
    loopnez       a6, 1f
    ee.vld.128.ip q0, a3, 0
    ee.vld.128.ip q1, a4, 16
    ee.vld.128.ip q2, a5, 16
    ee.vld.128.ip q7, a14, 0
    ee.vld.128.ip q3, a13, 0
    ee.vsubs.s16  q6, q7, q1
    ee.andq       q2, q2, q3
    ee.vld.128.ip q3, a8, 0
    ssai          16
    ee.vmul.u16   q3, q2, q3
    ssai          11
    ee.vsr.32     q4, q0
    ee.vld.128.ip q5, a11, 0
    ee.andq       q4, q4, q5
    db_mix        q4, q3
    ee.vsl.32     q7, q4
    ee.vld.128.ip q3, a9, 0
    ssai          16
    ee.vmul.u16   q3, q2, q3
    ssai          5
    ee.vsr.32     q4, q0
    ee.vld.128.ip q5, a12, 0
    ee.andq       q4, q4, q5
    db_mix        q4, q3
    ee.vsl.32     q4, q4
    ee.orq        q7, q7, q4
    ee.vld.128.ip q3, a10, 0
    ssai          16
    ee.vmul.u16   q3, q2, q3
    ee.vld.128.ip q5, a11, 0
    ee.andq       q4, q0, q5
    db_mix        q4, q3
    ee.orq        q7, q7, q4
    ee.vst.128.ip q7, a3, 16
1:
    wsr.sar       a2
endkernel pip3d_decal_paint

    .macro ds_chan c, mask, sh
    ee.vld.128.ip q3, \c, 0
    ssai          7
    ee.vmul.u16   q3, q2, q3
    ee.vsubs.s16  q3, q3, q6
    ssai          8
    ee.vmul.s16   q3, q3, q1
    ee.vadds.s16  q3, q3, q6
    .if \sh
    ssai          \sh
    ee.vsr.32     q4, q0
    ee.vld.128.ip q5, \mask, 0
    ee.andq       q4, q4, q5
    .else
    ee.vld.128.ip q5, \mask, 0
    ee.andq       q4, q0, q5
    .endif
    ee.ldqa.u16.128.ip a7, 0
    ee.vmulas.u16.qacc q4, q3
    ee.srcmb.s16.qacc q4, a15, 0
    ee.vmin.s16   q4, q4, q5
    .endm

kernel pip3d_decal_shade, FLASH, 16
    db_setup
    loopnez       a6, 1f
    ee.vld.128.ip q0, a3, 0
    ee.vld.128.ip q1, a4, 16
    ee.vld.128.ip q2, a5, 16
    ee.vld.128.ip q3, a13, 0
    ee.vld.128.ip q6, a14, 0
    ee.andq       q2, q2, q3
    ds_chan       a8, a11, 11
    ee.vsl.32     q7, q4
    ds_chan       a9, a12, 5
    ee.vsl.32     q4, q4
    ee.orq        q7, q7, q4
    ds_chan       a10, a11, 0
    ee.orq        q7, q7, q4
    ee.vst.128.ip q7, a3, 16
1:
    wsr.sar       a2
endkernel pip3d_decal_shade

    .macro dt_chan c, mask, sh
    .if \sh
    ssai          \sh
    ee.vsr.32     q3, q2
    ee.vld.128.ip q5, \mask, 0
    ee.andq       q3, q3, q5
    .else
    ee.vld.128.ip q5, \mask, 0
    ee.andq       q3, q2, q5
    .endif
    ee.vld.128.ip q4, \c, 0
    ssai          8
    ee.vmul.u16   q3, q3, q4
    .if \sh
    ssai          \sh
    ee.vsr.32     q4, q0
    ee.andq       q4, q4, q5
    .else
    ee.andq       q4, q0, q5
    .endif
    db_mix        q4, q3
    .endm

kernel pip3d_decal_tint, FLASH, 16
    db_setup
    loopnez       a6, 1f
    ee.vld.128.ip q0, a3, 0
    ee.vld.128.ip q1, a4, 16
    ee.vld.128.ip q2, a5, 16
    ee.vld.128.ip q7, a14, 0
    ee.vsubs.s16  q6, q7, q1
    dt_chan       a8, a11, 11
    ee.vsl.32     q7, q4
    dt_chan       a9, a12, 5
    ee.vsl.32     q4, q4
    ee.orq        q7, q7, q4
    dt_chan       a10, a11, 0
    ee.orq        q7, q7, q4
    ee.vst.128.ip q7, a3, 16
1:
    wsr.sar       a2
endkernel pip3d_decal_tint

#endif
