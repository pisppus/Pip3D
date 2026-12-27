#include "Rendering/Simd/Asm.h"
#include "Rendering/Simd/Effects/MLAA.hpp"

#if PIP3D_SIMD

    .macro aa_mask base, flags
    ee.vld.128.ip q3, a11, 16
    ee.zero.accx
    ee.vmulas.s8.accx \flags, q3
    ee.vld.128.ip q4, a11, -16
    rur.accx_0    a15
    ee.zero.accx
    ee.vmulas.s8.accx \flags, q4
    s8i           a15, \base, 0
    rur.accx_0    a15
    s8i           a15, \base, 1
    .endm

kernel pip3d_aa_flags, IRAM, 96
    l32i          a3, a2, AAF_PX
    l32i          a4, a2, AAF_PL
    l32i          a8, a2, AAF_MASK
    l32i          a14, a2, AAF_CHUNKS
    l32i          a2, a2, AAF_PRM
    rsr           a12, sar
    s32i          a12, a1, 64
    ssai          8
    addi          a11, a2, AAP_WL
    addi          a12, a4, -1
    addmi         a13, a4, AAF_PLANE
    addi          a13, a13, -1
    addmi         a5, a4, AAF_PLANE * 2
    addi          a5, a5, -1
    movi          a9, AAM_WT
    add           a9, a8, a9
    movi          a10, AAM_SL
    add           a10, a8, a10
    movi          a6, AAM_WL
    add           a6, a8, a6
    loopnez       a14, 1f
    addi          a15, a2, AAP_K
    ee.vld.128.ip q0, a3, 16
    ee.vld.128.ip q1, a3, 16
    ee.vld.128.ip q3, a15, 16
    ee.vunzip.8   q0, q1
    ee.vmul.u8    q2, q1, q3
    ee.vld.128.ip q3, a15, 16
    ee.andq       q4, q0, q3
    ee.vld.128.ip q3, a15, 16
    ee.andq       q1, q1, q3
    ee.vld.128.ip q3, a15, 0
    ee.vadds.s8   q1, q1, q1
    ee.vmul.u8    q0, q0, q3
    ee.vadds.s8   q1, q1, q1
    ee.vadds.s8   q1, q1, q0
    ee.vadds.s8   q0, q2, q1
    ee.vadds.s8   q5, q1, q1
    ee.vadds.s8   q0, q0, q4
    ee.vadds.s8   q5, q5, q1
    ee.vsubs.s8   q2, q2, q4
    ee.vsubs.s8   q5, q5, q0
    addi          a15, a2, AAP_KQ
    ee.vld.128.ip q3, a15, 16
    ee.vmul.u8    q0, q0, q3
    ee.vld.128.ip q3, a15, 0
    ee.vmul.s8    q5, q5, q3
    ee.vld.128.ip q3, a4, 0
    ee.vsubs.s8   q7, q0, q3
    ee.vsubs.s8   q1, q3, q0
    addmi         a7, a4, AAF_PLANE
    ee.vmax.s8    q7, q7, q1
    ee.vld.128.ip q3, a7, 0
    ee.vsubs.s8   q6, q2, q3
    ee.vsubs.s8   q1, q3, q2
    ee.vmax.s8    q6, q6, q1
    addmi         a7, a4, AAF_PLANE * 2
    ee.vmax.s8    q7, q7, q6
    ee.vld.128.ip q3, a7, 0
    ee.vsubs.s8   q6, q5, q3
    ee.vsubs.s8   q1, q3, q5
    ee.vmax.s8    q6, q6, q1
    ee.vst.128.ip q5, a7, 0
    ee.vmax.s8    q7, q7, q6
    addmi         a7, a4, AAF_PLANE
    ee.vst.128.ip q2, a7, 0
    ee.vst.128.ip q0, a4, 16
    ee.vld.128.ip q4, a2, 16
    ee.vcmp.gt.s8 q6, q7, q4
    ee.vld.128.ip q4, a2, -16
    ee.vcmp.gt.s8 q7, q7, q4
    ee.zero.accx
    ee.vmulas.s8.accx q7, q7
    rur.accx_0    a15
    bnez          a15, 2f
    s16i          a15, a8, 0
    s16i          a15, a9, 0
    j             3f
2:
    aa_mask       a8, q6
    aa_mask       a9, q7
3:
    ee.ld.128.usar.ip q3, a12, 16
    ee.src.q      q3, q3, q0
    ee.vsubs.s8   q7, q0, q3
    ee.vsubs.s8   q1, q3, q0
    ee.ld.128.usar.ip q3, a13, 16
    ee.vmax.s8    q7, q7, q1
    ee.src.q      q3, q3, q2
    ee.vsubs.s8   q6, q2, q3
    ee.vsubs.s8   q1, q3, q2
    ee.vmax.s8    q6, q6, q1
    ee.ld.128.usar.ip q3, a5, 16
    ee.vmax.s8    q7, q7, q6
    ee.src.q      q3, q3, q5
    ee.vsubs.s8   q6, q5, q3
    ee.vsubs.s8   q1, q3, q5
    ee.vmax.s8    q6, q6, q1
    ee.vmax.s8    q7, q7, q6
    ee.vld.128.ip q4, a2, 16
    ee.vcmp.gt.s8 q6, q7, q4
    ee.vld.128.ip q4, a2, -16
    ee.vcmp.gt.s8 q7, q7, q4
    ee.zero.accx
    ee.vmulas.s8.accx q7, q7
    rur.accx_0    a15
    bnez          a15, 4f
    s16i          a15, a10, 0
    s16i          a15, a6, 0
    j             5f
4:
    aa_mask       a10, q6
    aa_mask       a6, q7
5:
    addi          a8, a8, 2
    addi          a9, a9, 2
    addi          a10, a10, 2
    addi          a6, a6, 2
1:
    l32i          a15, a1, 64
    wsr.sar       a15
endkernel pip3d_aa_flags

kernel pip3d_aa_zrow, IRAM, 128
    l32i          a3, a2, AAZ_DST
    l32i          a4, a2, AAZ_SRC
    l32i          a5, a2, AAZ_SV
    l32i          a6, a2, AAZ_W
    l32i          a7, a2, AAZ_D8
    l32i          a8, a2, AAZ_GROUPS
    l32i          a9, a2, AAZ_K
    rsr           a10, sar
    s32i          a10, a1, 100
    s32i          a7, a1, 96
    l32i          a7, a2, AAZ_STEP
    addi          a15, a1, 16
    ee.vld.128.ip q0, a6, 16
    ee.vld.128.ip q1, a6, 0
    ee.vst.128.ip q0, a15, 16
    ee.vst.128.ip q1, a15, 16
    addi          a10, a1, 96
    ee.vldbc.32   q2, a10
    ee.vst.128.ip q2, a15, -32
    movi          a10, 25
    movi          a11, 5
    movi          a12, 11
    addi          a6, a9, 16
    addi          a13, a9, 32
    addi          a14, a9, 48
    loopnez       a8, 1f
    ee.vld.128.ip q0, a15, 16
    ee.vld.128.ip q1, a15, 16
    ee.vld.128.ip q2, a15, -32
    wsr.sar       a10
    ee.vsr.32     q3, q0
    ee.vsr.32     q4, q1
    ee.vunzip.16  q3, q4
    ee.vadds.s32  q0, q0, q2
    ee.vadds.s32  q1, q1, q2
    ee.vst.128.ip q0, a15, 16
    ee.vst.128.ip q1, a15, -16
    ee.vld.128.ip q4, a14, 0
    ee.vsubs.s16  q4, q4, q3
    ee.vld.128.ip q5, a3, 0
    ee.vld.128.ip q6, a4, 16
    ee.vld.128.ip q0, a9, 0
    ee.andq       q1, q6, q0
    ee.andq       q0, q5, q0
    ee.ldqa.u16.128.ip a13, 0
    ee.vmulas.u16.qacc q1, q3
    ee.vmulas.u16.qacc q0, q4
    ee.srcmb.s16.qacc q7, a11, 0
    wsr.sar       a11
    ee.vsr.32     q0, q5
    ee.vsr.32     q1, q6
    ee.vld.128.ip q2, a6, 0
    ee.andq       q0, q0, q2
    ee.andq       q1, q1, q2
    ee.ldqa.u16.128.ip a13, 0
    ee.vmulas.u16.qacc q1, q3
    ee.vmulas.u16.qacc q0, q4
    ee.srcmb.s16.qacc q0, a11, 0
    ee.vsl.32     q0, q0
    ee.orq        q7, q7, q0
    wsr.sar       a12
    ee.vsr.32     q0, q5
    ee.vsr.32     q1, q6
    ee.vld.128.ip q2, a9, 0
    ee.andq       q0, q0, q2
    ee.andq       q1, q1, q2
    ee.ldqa.u16.128.ip a13, 0
    ee.vmulas.u16.qacc q1, q3
    ee.vmulas.u16.qacc q0, q4
    ee.srcmb.s16.qacc q0, a11, 0
    ee.vsl.32     q0, q0
    ee.orq        q7, q7, q0
    ee.vst.128.ip q7, a3, 16
    ee.vst.128.xp q5, a5, a7
1:
    l32i          a10, a1, 100
    wsr.sar       a10
endkernel pip3d_aa_zrow

kernel pip3d_aa_zany, IRAM, 16
    ee.zero.q     q0
    loopnez       a3, 1f
    ee.vld.128.ip q1, a2, 16
    ee.vld.128.ip q2, a2, 16
    ee.orq        q0, q0, q1
    ee.orq        q0, q0, q2
1:
    ee.zero.accx
    ee.vmulas.s8.accx q0, q0
    rur.accx_0    a2
endkernel pip3d_aa_zany

#endif
