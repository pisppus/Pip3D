#include "Rendering/Simd/Asm.h"
#include "Rendering/Simd/Rasterizer/Phong.hpp"

#if PIP3D_SIMD

    .macro phong_gather idx, out
    l16ui         a10, a2, \idx + 0
    l16ui         a11, a2, \idx + 2
    l16ui         a12, a2, \idx + 4
    l16ui         a13, a2, \idx + 6
    addx2         a10, a10, a14
    addx2         a11, a11, a14
    addx2         a12, a12, a14
    addx2         a13, a13, a14
    l16ui         a10, a10, 0
    l16ui         a11, a11, 0
    l16ui         a12, a12, 0
    l16ui         a13, a13, 0
    s16i          a10, a2, \out + 0
    s16i          a11, a2, \out + 2
    s16i          a12, a2, \out + 4
    s16i          a13, a2, \out + 6
    l16ui         a10, a2, \idx + 8
    l16ui         a11, a2, \idx + 10
    l16ui         a12, a2, \idx + 12
    l16ui         a13, a2, \idx + 14
    addx2         a10, a10, a14
    addx2         a11, a11, a14
    addx2         a12, a12, a14
    addx2         a13, a13, a14
    l16ui         a10, a10, 0
    l16ui         a11, a11, 0
    l16ui         a12, a12, 0
    l16ui         a13, a13, 0
    s16i          a10, a2, \out + 8
    s16i          a11, a2, \out + 10
    s16i          a12, a2, \out + 12
    s16i          a13, a2, \out + 14
    .endm

    .macro phong_scatter zp, fp, dep, out, i
    l32i          a10, a2, \zp + 4 * \i
    l16ui         a12, a2, \dep + 2 * \i
    l32i          a11, a2, \fp + 4 * \i
    l16ui         a9, a10, 0
    l16ui         a13, a2, \out + 2 * \i
    extui         a9, a9, 0, 15
    bgeu          a9, a12, .Lsc\@
    s16i          a12, a10, 0
    s16i          a13, a11, 0
.Lsc\@:
    .endm

    .macro phong_scatter8 zp, fp, dep, out
    phong_scatter \zp, \fp, \dep, \out, 0
    phong_scatter \zp, \fp, \dep, \out, 1
    phong_scatter \zp, \fp, \dep, \out, 2
    phong_scatter \zp, \fp, \dep, \out, 3
    phong_scatter \zp, \fp, \dep, \out, 4
    phong_scatter \zp, \fp, \dep, \out, 5
    phong_scatter \zp, \fp, \dep, \out, 6
    phong_scatter \zp, \fp, \dep, \out, 7
    .endm

    .macro pf_lea reg, off
    .if \off < 128
    addi          \reg, a2, \off
    .else
    addmi         \reg, a2, ((\off + 128) / 256) * 256
    addi          \reg, \reg, \off - (((\off + 128) / 256) * 256)
    .endif
    .endm

    .macro phong_pack sat, dith, gk
    ssai          8
    addi          a6, a3, \sat
    ee.vldbc.16   q6, a6
    ee.vsubs.s16  q4, q0, q3
    ee.vmul.s16   q4, q4, q6
    ee.vadds.s16  q0, q0, q4
    ee.vsubs.s16  q4, q1, q3
    ee.vmul.s16   q4, q4, q6
    ee.vadds.s16  q1, q1, q4
    ee.vsubs.s16  q4, q2, q3
    ee.vmul.s16   q4, q4, q6
    ee.vadds.s16  q2, q2, q4
    ee.vmax.s16   q0, q0, q7
    ee.vmax.s16   q1, q1, q7
    ee.vmax.s16   q2, q2, q7
    addi          a6, a4, PIP3D_PV_16384
    ee.vld.128.ip q3, a6, 16
    ee.vmin.s16   q0, q0, q3
    ee.vmin.s16   q1, q1, q3
    ee.vmin.s16   q2, q2, q3
    ssai          14
    ee.vld.128.ip q4, a6, 16
    ee.vld.128.ip q5, a6, 0
    ee.vmul.s16   q0, q0, q4
    ee.vmul.s16   q1, q1, q5
    ee.vmul.s16   q2, q2, q4
    pf_lea        a5, \dith
    ee.vld.128.ip q3, a5, 0
    ee.vadds.s16  q0, q0, q3
    ee.vadds.s16  q1, q1, q3
    ee.vadds.s16  q2, q2, q3
    l32i          a6, a2, \gk
    addi          a6, a6, 16
    ssai          8
    ee.vld.128.ip q3, a6, 16
    ee.vmin.s16   q0, q0, q3
    ee.vld.128.ip q3, a6, 16
    ee.vmul.s16   q0, q0, q3
    ee.vld.128.ip q3, a6, 16
    ee.andq       q0, q0, q3
    ee.vld.128.ip q3, a6, 16
    ee.vmin.s16   q1, q1, q3
    ee.vld.128.ip q3, a6, 16
    ee.vmul.s16   q1, q1, q3
    ee.vld.128.ip q3, a6, 16
    ee.andq       q1, q1, q3
    ee.vld.128.ip q3, a6, 16
    ee.vmin.s16   q2, q2, q3
    ee.vld.128.ip q3, a6, 0
    ee.vmul.s16   q2, q2, q3
    ee.orq        q0, q0, q1
    ee.orq        q0, q0, q2
    .endm

    .macro phong_commit out, count, zp, fp, dep, all, end
    pf_lea        a5, \out
    ee.vst.128.ip q0, a5, 0
    l32i          a15, a2, \count
    beqi          a15, 8, \all
    pf_lea        a5, \zp
    pf_lea        a6, \fp
    pf_lea        a7, \dep
    pf_lea        a8, \out
3:
    l32i          a10, a5, 0
    l16ui         a12, a7, 0
    l16ui         a9, a10, 0
    extui         a9, a9, 0, 15
    bgeu          a9, a12, 4f
    l32i          a11, a6, 0
    l16ui         a13, a8, 0
    s16i          a12, a10, 0
    s16i          a13, a11, 0
4:
    addi          a5, a5, 4
    addi          a6, a6, 4
    addi          a7, a7, 2
    addi          a8, a8, 2
    addi          a15, a15, -1
    bnez          a15, 3b
    j             \end
\all:
    phong_scatter8 \zp, \fp, \dep, \out
\end:
    .endm

kernel pip3d_phong_batch, IRAM_LIT, 32
    rsr           a15, sar
    s32i          a15, a1, 0
    l32i          a3, a2, PIP3D_PB_KC
    l32i          a4, a2, PIP3D_PB_VK
    ee.zero.q     q7
    ssai          13
    addi          a5, a2, PIP3D_PB_NX
    ee.vld.128.ip q0, a5, 16
    ee.vld.128.ip q1, a5, 16
    ee.vld.128.ip q2, a5, 0
    ee.vmul.s16   q3, q0, q0
    ee.vmul.s16   q4, q1, q1
    ee.vmul.s16   q5, q2, q2
    ee.vadds.s16  q3, q3, q4
    ee.vadds.s16  q3, q3, q5
    ee.vld.128.ip q4, a4, 16
    ee.vmul.s16   q3, q3, q4
    ee.vld.128.ip q4, a4, 16
    ee.vsubs.s16  q3, q4, q3
    addi          a5, a2, PIP3D_PB_K
    ee.vst.128.ip q3, a5, 0
    ee.vmul.s16   q4, q1, q3
    ee.vld.128.ip q5, a4, 16
    ee.vmul.s16   q4, q4, q5
    ee.vadds.s16  q4, q4, q5
    ee.vmax.s16   q4, q4, q7
    ee.vld.128.ip q5, a4, -48
    ee.vmin.s16   q4, q4, q5
    addi          a5, a2, PIP3D_PB_IDX
    ee.vst.128.ip q4, a5, 0
    l32i          a14, a3, PIP3D_PC_AMB
    phong_gather  PIP3D_PB_IDX, PIP3D_PB_AMB
    addi          a5, a2, PIP3D_PB_AMB
    ee.vld.128.ip q0, a5, 0
    addi          a5, a2, PIP3D_PB_IR
    ee.vst.128.ip q0, a5, 16
    ee.vst.128.ip q0, a5, 16
    ee.vst.128.ip q0, a5, 0
    l32i          a8, a3, PIP3D_PC_COUNT
    addi          a9, a3, PIP3D_PC_LIGHT
    l32i          a14, a3, PIP3D_PC_DIFF
    beqz          a8, 2f
1:
    ssai          13
    addi          a5, a2, PIP3D_PB_NX
    ee.vld.128.ip q0, a5, 16
    ee.vld.128.ip q1, a5, 16
    ee.vld.128.ip q2, a5, 0
    ee.vldbc.16.ip q3, a9, 2
    ee.vldbc.16.ip q4, a9, 2
    ee.vldbc.16.ip q5, a9, 2
    ee.vmul.s16   q0, q0, q3
    ee.vmul.s16   q1, q1, q4
    ee.vmul.s16   q2, q2, q5
    ee.vadds.s16  q0, q0, q1
    ee.vadds.s16  q0, q0, q2
    addi          a5, a2, PIP3D_PB_K
    ee.vld.128.ip q1, a5, 0
    ee.vmul.s16   q0, q0, q1
    addi          a6, a4, PIP3D_PV_256
    ee.vld.128.ip q1, a6, 16
    ee.vmul.s16   q0, q0, q1
    ee.vadds.s16  q0, q0, q1
    ee.vmax.s16   q0, q0, q7
    ee.vld.128.ip q1, a6, 0
    ee.vmin.s16   q0, q0, q1
    addi          a5, a2, PIP3D_PB_IDX
    ee.vst.128.ip q0, a5, 0
    phong_gather  PIP3D_PB_IDX, PIP3D_PB_DF
    addi          a5, a2, PIP3D_PB_DF
    ee.vld.128.ip q0, a5, 0
    ssai          12
    ee.vldbc.16.ip q3, a9, 2
    ee.vldbc.16.ip q4, a9, 2
    ee.vldbc.16.ip q5, a9, 2
    ee.vmul.s16   q1, q0, q3
    ee.vmul.s16   q2, q0, q4
    ee.vmul.s16   q6, q0, q5
    addi          a5, a2, PIP3D_PB_IR
    ee.vld.128.ip q3, a5, 0
    ee.vadds.s16  q3, q3, q1
    ee.vst.128.ip q3, a5, 16
    ee.vld.128.ip q3, a5, 0
    ee.vadds.s16  q3, q3, q2
    ee.vst.128.ip q3, a5, 16
    ee.vld.128.ip q3, a5, 0
    ee.vadds.s16  q3, q3, q6
    ee.vst.128.ip q3, a5, 0
    addi          a9, a9, 4
    addi          a8, a8, -1
    bnez          a8, 1b
2:
    ssai          15
    addi          a5, a2, PIP3D_PB_IR
    ee.vld.128.ip q0, a5, 16
    ee.vld.128.ip q1, a5, 16
    ee.vld.128.ip q2, a5, 0
    addi          a6, a3, PIP3D_PC_BR
    ee.vldbc.16.ip q3, a6, 2
    ee.vldbc.16.ip q4, a6, 2
    ee.vldbc.16.ip q5, a6, 2
    ee.vmul.s16   q0, q0, q3
    ee.vmul.s16   q1, q1, q4
    ee.vmul.s16   q2, q2, q5
    ee.vmax.s16   q0, q0, q7
    ee.vmax.s16   q1, q1, q7
    ee.vmax.s16   q2, q2, q7
    addi          a6, a4, PIP3D_PV_1535
    ee.vld.128.ip q3, a6, 0
    ee.vmin.s16   q0, q0, q3
    ee.vmin.s16   q1, q1, q3
    ee.vmin.s16   q2, q2, q3
    addi          a5, a2, PIP3D_PB_IR
    ee.vst.128.ip q0, a5, 16
    ee.vst.128.ip q1, a5, 16
    ee.vst.128.ip q2, a5, 0
    l32i          a14, a3, PIP3D_PC_TONE
    phong_gather  PIP3D_PB_IR, PIP3D_PB_TR
    phong_gather  PIP3D_PB_IG, PIP3D_PB_TG
    phong_gather  PIP3D_PB_IB, PIP3D_PB_TB
    ssai          14
    addi          a5, a2, PIP3D_PB_TR
    ee.vld.128.ip q0, a5, 16
    ee.vld.128.ip q1, a5, 16
    ee.vld.128.ip q2, a5, 0
    addi          a6, a4, PIP3D_PV_4899
    ee.vld.128.ip q3, a6, 16
    ee.vld.128.ip q4, a6, 16
    ee.vld.128.ip q5, a6, 0
    ee.vmul.s16   q3, q0, q3
    ee.vmul.s16   q4, q1, q4
    ee.vmul.s16   q5, q2, q5
    ee.vadds.s16  q3, q3, q4
    ee.vadds.s16  q3, q3, q5
    phong_pack    PIP3D_PC_SAT, PIP3D_PB_DITH, PIP3D_PB_GK
    l32i          a5, a2, PIP3D_PB_FOG
    beqz          a5, .Lpb_nofog
    bcast16i      q6, 0x1F, 4, a6, a7
    bcast16i      q7, 0x3F, 6, a6, a7
    addi          a5, a2, PIP3D_PB_FKEEP
    ssai          11
    ee.vld.128.ip q4, a5, 16
    ee.vsr.32     q1, q0
    ee.vld.128.ip q5, a5, 16
    ee.andq       q1, q1, q6
    ssai          5
    ee.vsr.32     q2, q0
    ee.andq       q3, q0, q6
    ee.andq       q2, q2, q7
    ssai          0
    ee.vmul.s16   q1, q1, q4
    ee.vmul.s16   q2, q2, q4
    ee.vmul.s16   q3, q3, q4
    ee.vadds.s16  q1, q1, q5
    ee.vld.128.ip q5, a5, 16
    ee.vadds.s16  q2, q2, q5
    ee.vld.128.ip q5, a5, 0
    ee.vadds.s16  q3, q3, q5
    ssai          8
    ee.vsr.32     q1, q1
    ee.vsr.32     q2, q2
    ee.vsr.32     q3, q3
    ee.andq       q1, q1, q6
    ee.andq       q2, q2, q7
    ee.andq       q3, q3, q6
    ssai          11
    ee.vsl.32     q1, q1
    ssai          5
    ee.vsl.32     q2, q2
    ee.orq        q0, q1, q2
    ee.orq        q0, q0, q3
.Lpb_nofog:
    phong_commit  PIP3D_PB_OUT, PIP3D_PB_COUNT, PIP3D_PB_ZP, PIP3D_PB_FP, PIP3D_PB_DEPTH, .Lpb_all, .Lpb_end
    l32i          a15, a1, 0
    wsr.sar       a15
endkernel pip3d_phong_batch

    .macro pf_xload
    ee.vld.128.ip q0, a5, 48
    ee.vld.128.ip q1, a5, 48
    ee.vld.128.ip q2, a5, 48
    ee.vld.128.ip q3, a5, 48
    ee.vld.128.ip q4, a5, 48
    ee.vld.128.ip q5, a5, 48
    ee.vld.128.ip q6, a5, 48
    ee.vld.128.ip q7, a5, -320
    .endm

    .macro pf_xpose
    ee.vunzip.16  q0, q1
    ee.vunzip.16  q2, q3
    ee.vunzip.16  q4, q5
    ee.vunzip.16  q6, q7
    ee.vunzip.16  q0, q2
    ee.vunzip.16  q1, q3
    ee.vunzip.16  q4, q6
    ee.vunzip.16  q5, q7
    ee.vunzip.16  q0, q4
    ee.vunzip.16  q1, q5
    ee.vunzip.16  q2, q6
    ee.vunzip.16  q3, q7
    .endm

kernel pip3d_phong_full, IRAM_LIT, 32
    rsr           a15, sar
    s32i          a15, a1, 0
    pf_lea        a5, PIP3D_FB_REC
    pf_lea        a6, PIP3D_FB_NX
    pf_xload
    pf_xpose
    ee.vst.128.ip q0, a6, 16
    ee.vst.128.ip q1, a6, 16
    ee.vst.128.ip q2, a6, 16
    ee.vst.128.ip q3, a6, 16
    ee.vst.128.ip q4, a6, 16
    ee.vst.128.ip q5, a6, 16
    ee.vst.128.ip q6, a6, 16
    ee.vst.128.ip q7, a6, 16
    pf_xload
    pf_xpose
    ee.vst.128.ip q0, a6, 16
    ee.vst.128.ip q1, a6, 16
    ee.vst.128.ip q2, a6, 16
    ee.vst.128.ip q3, a6, 16
    ee.vst.128.ip q4, a6, 16
    ee.vst.128.ip q5, a6, 16
    ee.vst.128.ip q6, a6, 16
    ee.vst.128.ip q7, a6, 16
    pf_xload
    pf_xpose
    ee.vst.128.ip q0, a6, 16
    ee.vst.128.ip q1, a6, 16
    ee.vst.128.ip q2, a6, 16
    ee.vst.128.ip q3, a6, 0
    l32i          a3, a2, PIP3D_FB_KC
    l32i          a4, a2, PIP3D_FB_VK
    ee.zero.q     q7
    ssai          13
    pf_lea        a5, PIP3D_FB_NX
    ee.vld.128.ip q0, a5, 16
    ee.vld.128.ip q1, a5, 16
    ee.vld.128.ip q2, a5, 0
    ee.vmul.s16   q3, q0, q0
    ee.vmul.s16   q4, q1, q1
    ee.vmul.s16   q5, q2, q2
    ee.vadds.s16  q3, q3, q4
    ee.vadds.s16  q3, q3, q5
    ee.vld.128.ip q4, a4, 16
    ee.vmul.s16   q3, q3, q4
    ee.vld.128.ip q4, a4, 16
    ee.vsubs.s16  q3, q4, q3
    pf_lea        a5, PIP3D_FB_K
    ee.vst.128.ip q3, a5, 0
    ee.vmul.s16   q4, q1, q3
    ee.vld.128.ip q5, a4, 16
    ee.vmul.s16   q4, q4, q5
    ee.vadds.s16  q4, q4, q5
    ee.vmax.s16   q4, q4, q7
    ee.vld.128.ip q5, a4, -48
    ee.vmin.s16   q4, q4, q5
    pf_lea        a5, PIP3D_FB_IDX
    ee.vst.128.ip q4, a5, 0
    l32i          a14, a3, PIP3D_FC_AMB
    phong_gather  PIP3D_FB_IDX, PIP3D_FB_AMB
    pf_lea        a5, PIP3D_FB_NX
    ee.vld.128.ip q0, a5, 16
    ee.vld.128.ip q1, a5, 16
    ee.vld.128.ip q2, a5, 0
    pf_lea        a5, PIP3D_FB_VX
    ee.vld.128.ip q3, a5, 16
    ee.vld.128.ip q4, a5, 16
    ee.vld.128.ip q5, a5, 0
    ee.vmul.s16   q0, q0, q3
    ee.vmul.s16   q1, q1, q4
    ee.vmul.s16   q2, q2, q5
    ee.vadds.s16  q0, q0, q1
    ee.vadds.s16  q0, q0, q2
    pf_lea        a5, PIP3D_FB_K
    ee.vld.128.ip q1, a5, 0
    ee.vmul.s16   q0, q0, q1
    addi          a6, a4, PIP3D_PV_256
    ee.vld.128.ip q1, a6, 16
    ee.vmul.s16   q0, q0, q1
    ee.vadds.s16  q0, q0, q1
    ee.vmax.s16   q0, q0, q7
    ee.vld.128.ip q1, a6, 0
    ee.vmin.s16   q0, q0, q1
    pf_lea        a5, PIP3D_FB_IDX
    ee.vst.128.ip q0, a5, 0
    l32i          a14, a3, PIP3D_FC_RIM
    phong_gather  PIP3D_FB_IDX, PIP3D_FB_RIM
    l32i          a14, a3, PIP3D_FC_SNV
    phong_gather  PIP3D_FB_IDX, PIP3D_FB_SNV
    pf_lea        a5, PIP3D_FB_AMB
    ee.vld.128.ip q0, a5, 0
    pf_lea        a5, PIP3D_FB_RIM
    ee.vld.128.ip q1, a5, 0
    ee.vadds.s16  q0, q0, q1
    pf_lea        a5, PIP3D_FB_ACR
    ee.vst.128.ip q0, a5, 16
    ee.vst.128.ip q0, a5, 16
    ee.vst.128.ip q0, a5, 0
    pf_lea        a5, PIP3D_FB_SR
    ee.vst.128.ip q7, a5, 16
    ee.vst.128.ip q7, a5, 16
    ee.vst.128.ip q7, a5, 0
    l32i          a8, a3, PIP3D_FC_COUNT
    addi          a7, a3, PIP3D_FC_LIGHT
    pf_lea        a9, PIP3D_FB_LIGHT
    beqz          a8, 2f
1:
    mov.n         a15, a7
    ssai          13
    pf_lea        a5, PIP3D_FB_NX
    ee.vld.128.ip q0, a5, 16
    ee.vld.128.ip q1, a5, 16
    ee.vld.128.ip q2, a5, 0
    ee.vld.128.ip q3, a9, 16
    ee.vld.128.ip q4, a9, 16
    ee.vld.128.ip q5, a9, 16
    ee.vmul.s16   q0, q0, q3
    ee.vmul.s16   q1, q1, q4
    ee.vmul.s16   q2, q2, q5
    ee.vadds.s16  q0, q0, q1
    ee.vadds.s16  q0, q0, q2
    pf_lea        a5, PIP3D_FB_K
    ee.vld.128.ip q1, a5, 0
    ee.vmul.s16   q6, q0, q1
    addi          a6, a4, PIP3D_PV_256
    ee.vld.128.ip q1, a6, 16
    ee.vmul.s16   q0, q6, q1
    ee.vadds.s16  q0, q0, q1
    ee.vmax.s16   q0, q0, q7
    ee.vld.128.ip q1, a6, 0
    ee.vmin.s16   q0, q0, q1
    pf_lea        a5, PIP3D_FB_IDX
    ee.vst.128.ip q0, a5, 0
    l32i          a14, a3, PIP3D_FC_DIFF
    phong_gather  PIP3D_FB_IDX, PIP3D_FB_DF
    ee.vld.128.ip q1, a9, 16
    ssai          12
    ee.vldbc.16.ip q3, a7, 2
    ee.vldbc.16.ip q4, a7, 2
    ee.vldbc.16.ip q5, a7, 2
    ee.vmul.s16   q3, q1, q3
    ee.vmul.s16   q4, q1, q4
    ee.vmul.s16   q5, q1, q5
    pf_lea        a5, PIP3D_FB_DF
    ee.vld.128.ip q2, a5, 0
    ee.vmul.s16   q3, q2, q3
    ee.vmul.s16   q4, q2, q4
    ee.vmul.s16   q5, q2, q5
    pf_lea        a5, PIP3D_FB_ACR
    ee.vld.128.ip q0, a5, 0
    ee.vadds.s16  q0, q0, q3
    ee.vst.128.ip q0, a5, 16
    ee.vld.128.ip q0, a5, 0
    ee.vadds.s16  q0, q0, q4
    ee.vst.128.ip q0, a5, 16
    ee.vld.128.ip q0, a5, 0
    ee.vadds.s16  q0, q0, q5
    ee.vst.128.ip q0, a5, 0
    l32i          a6, a2, PIP3D_FB_SPEC
    beqz          a6, 8f
    pf_lea        a5, PIP3D_FB_TA
    ee.vst.128.ip q1, a5, 16
    ee.vst.128.ip q6, a5, 0
    ssai          13
    pf_lea        a5, PIP3D_FB_NX
    ee.vld.128.ip q0, a5, 16
    ee.vld.128.ip q1, a5, 16
    ee.vld.128.ip q5, a5, 0
    ee.vld.128.ip q2, a9, 16
    ee.vld.128.ip q3, a9, 16
    ee.vld.128.ip q4, a9, 16
    ee.vmul.s16   q0, q0, q2
    ee.vmul.s16   q1, q1, q3
    ee.vmul.s16   q5, q5, q4
    ee.vadds.s16  q0, q0, q1
    ee.vadds.s16  q0, q0, q5
    pf_lea        a5, PIP3D_FB_K
    ee.vld.128.ip q1, a5, 0
    ee.vmul.s16   q0, q0, q1
    ee.vmax.s16   q0, q0, q7
    addi          a6, a4, PIP3D_PV_8192
    ee.vld.128.ip q1, a6, 16
    ee.vmin.s16   q0, q0, q1
    ee.vld.128.ip q1, a6, 16
    ee.vmul.s16   q2, q0, q1
    pf_lea        a5, PIP3D_FB_IDX
    ee.vst.128.ip q2, a5, 0
    l32i          a14, a3, PIP3D_FC_SPEC
    phong_gather  PIP3D_FB_IDX, PIP3D_FB_S0
    ssai          0
    ee.vld.128.ip q1, a6, 16
    ee.vmul.s16   q3, q2, q1
    ee.vsubs.s16  q3, q0, q3
    ee.vld.128.ip q1, a6, 0
    ee.vadds.s16  q2, q2, q1
    pf_lea        a5, PIP3D_FB_IDX
    ee.vst.128.ip q2, a5, 0
    phong_gather  PIP3D_FB_IDX, PIP3D_FB_S1
    pf_lea        a5, PIP3D_FB_S0
    ee.vld.128.ip q0, a5, 16
    ee.vld.128.ip q1, a5, 0
    ee.vsubs.s16  q1, q1, q0
    ssai          3
    ee.vmul.s16   q1, q1, q3
    ee.vadds.s16  q0, q0, q1
    pf_lea        a5, PIP3D_FB_TD
    ee.vld.128.ip q1, a5, 0
    ee.vcmp.gt.s16 q2, q1, q7
    ee.andq       q0, q0, q2
    pf_lea        a5, PIP3D_FB_TA
    ee.vld.128.ip q1, a5, 0
    ssai          12
    ee.vmul.s16   q0, q0, q1
    pf_lea        a5, PIP3D_FB_SNV
    ee.vld.128.ip q1, a5, 0
    ee.vmul.s16   q0, q0, q1
    ssai          14
    ee.vldbc.16.ip q1, a15, 2
    ee.vldbc.16.ip q2, a15, 2
    ee.vldbc.16.ip q3, a15, 2
    ee.vmul.s16   q1, q0, q1
    ee.vmul.s16   q2, q0, q2
    ee.vmul.s16   q3, q0, q3
    pf_lea        a5, PIP3D_FB_SR
    ee.vld.128.ip q4, a5, 0
    ee.vadds.s16  q4, q4, q1
    ee.vst.128.ip q4, a5, 16
    ee.vld.128.ip q4, a5, 0
    ee.vadds.s16  q4, q4, q2
    ee.vst.128.ip q4, a5, 16
    ee.vld.128.ip q4, a5, 0
    ee.vadds.s16  q4, q4, q3
    ee.vst.128.ip q4, a5, 0
    j             9f
8:
    addi          a9, a9, 48
9:
    addi          a7, a7, 10
    addi          a8, a8, -1
    bnez          a8, 1b
2:
    ssai          15
    pf_lea        a5, PIP3D_FB_ACR
    ee.vld.128.ip q0, a5, 16
    ee.vld.128.ip q1, a5, 16
    ee.vld.128.ip q2, a5, 0
    addi          a6, a3, PIP3D_FC_BR
    ee.vldbc.16.ip q3, a6, 2
    ee.vldbc.16.ip q4, a6, 2
    ee.vldbc.16.ip q5, a6, 2
    ee.vmul.s16   q0, q0, q3
    ee.vmul.s16   q1, q1, q4
    ee.vmul.s16   q2, q2, q5
    pf_lea        a5, PIP3D_FB_SR
    ee.vld.128.ip q3, a5, 16
    ee.vld.128.ip q4, a5, 16
    ee.vld.128.ip q5, a5, 0
    ee.vadds.s16  q0, q0, q3
    ee.vadds.s16  q1, q1, q4
    ee.vadds.s16  q2, q2, q5
    ee.vmax.s16   q0, q0, q7
    ee.vmax.s16   q1, q1, q7
    ee.vmax.s16   q2, q2, q7
    addi          a6, a4, PIP3D_PV_1535
    ee.vld.128.ip q3, a6, 0
    ee.vmin.s16   q0, q0, q3
    ee.vmin.s16   q1, q1, q3
    ee.vmin.s16   q2, q2, q3
    pf_lea        a5, PIP3D_FB_IR
    ee.vst.128.ip q0, a5, 16
    ee.vst.128.ip q1, a5, 16
    ee.vst.128.ip q2, a5, 0
    l32i          a14, a3, PIP3D_FC_TONE
    phong_gather  PIP3D_FB_IR, PIP3D_FB_TR
    phong_gather  PIP3D_FB_IG, PIP3D_FB_TG
    phong_gather  PIP3D_FB_IB, PIP3D_FB_TB
    ssai          14
    pf_lea        a5, PIP3D_FB_TR
    ee.vld.128.ip q0, a5, 16
    ee.vld.128.ip q1, a5, 16
    ee.vld.128.ip q2, a5, 0
    addi          a6, a4, PIP3D_PV_4899
    ee.vld.128.ip q3, a6, 16
    ee.vld.128.ip q4, a6, 16
    ee.vld.128.ip q5, a6, 0
    ee.vmul.s16   q3, q0, q3
    ee.vmul.s16   q4, q1, q4
    ee.vmul.s16   q5, q2, q5
    ee.vadds.s16  q3, q3, q4
    ee.vadds.s16  q3, q3, q5
    phong_pack    PIP3D_FC_SAT, PIP3D_FB_DITH, PIP3D_FB_GK
    phong_commit  PIP3D_FB_OUT, PIP3D_FB_COUNT, PIP3D_FB_ZP, PIP3D_FB_FP, PIP3D_FB_DEPTH, .Lpf_all, .Lpf_end
    movi.n        a15, 0
    s32i          a15, a2, PIP3D_FB_SPEC
    l32i          a15, a1, 0
    wsr.sar       a15
endkernel pip3d_phong_full

kernel pip3d_phong_tri, IRAM_LIT, 32
    rsr           a15, sar
    s32i          a15, a1, 0
    ssai          3
    l32i          a3, a2, PIP3D_PT_BATCH
    l32i          a15, a2, PIP3D_PT_SPEC
    beqz          a15, .Lpt_s0
    s32i          a15, a3, PIP3D_FB_SPEC
.Lpt_s0:
    l32i          a15, a3, PIP3D_FB_COUNT
    movi.n        a12, 8
    sub           a12, a12, a15
    slli          a9, a15, 1
    add           a9, a9, a3
    slli          a10, a15, 2
    add           a10, a10, a3
    addx2         a11, a15, a15
    slli          a11, a11, 4
    add           a11, a11, a3
    addmi         a11, a11, 768
    addi          a11, a11, PIP3D_FB_REC - 768
    mov.n         a13, a2
    ee.vld.128.ip q0, a13, 16
    ee.vld.128.ip q1, a13, 16
    ee.vld.128.ip q2, a13, 16
    ee.vld.128.ip q3, a13, 16
    ee.vld.128.ip q4, a13, 0
.Lpt_row:
    l32i          a4, a2, PIP3D_PT_XL
    srai          a4, a4, 16
    l32i          a13, a2, PIP3D_PT_MINX
    max           a4, a4, a13
    l32i          a5, a2, PIP3D_PT_XR
    srai          a5, a5, 16
    l32i          a13, a2, PIP3D_PT_MAXX
    min           a5, a5, a13
    bge           a5, a4, .Lpt_span
    j             .Lpt_next
.Lpt_span:
    l32i          a15, a2, PIP3D_PT_XCUR
    sub           a13, a4, a15
    beqz          a13, .Lpt_shifted
    bltz          a13, .Lpt_left
    loopnez       a13, .Lpt_right_end
    addi          a15, a2, PIP3D_PT_GX
    ee.vld.128.ip q5, a15, 16
    ee.vadds.s32  q0, q0, q5
    ee.vld.128.ip q5, a15, 16
    ee.vadds.s32  q1, q1, q5
    ee.vld.128.ip q5, a15, 16
    ee.vadds.s32  q2, q2, q5
    ee.vld.128.ip q5, a15, 16
    ee.vadds.s32  q3, q3, q5
    ee.vld.128.ip q5, a15, 0
    ee.vadds.s32  q4, q4, q5
.Lpt_right_end:
    j             .Lpt_shifted
.Lpt_left:
    neg           a13, a13
    loopnez       a13, .Lpt_shifted
    addi          a15, a2, PIP3D_PT_GX
    ee.vld.128.ip q5, a15, 16
    ee.vsubs.s32  q0, q0, q5
    ee.vld.128.ip q5, a15, 16
    ee.vsubs.s32  q1, q1, q5
    ee.vld.128.ip q5, a15, 16
    ee.vsubs.s32  q2, q2, q5
    ee.vld.128.ip q5, a15, 16
    ee.vsubs.s32  q3, q3, q5
    ee.vld.128.ip q5, a15, 0
    ee.vsubs.s32  q4, q4, q5
.Lpt_shifted:
    sub           a8, a5, a4
    addi          a8, a8, 1
    addi          a15, a5, 1
    s32i          a15, a2, PIP3D_PT_XCUR
    l32i          a7, a2, PIP3D_PT_ZX
    mull          a6, a7, a4
    l32i          a15, a2, PIP3D_PT_ZROW
    add           a6, a6, a15
    mov.n         a14, a4
    l32i          a15, a2, PIP3D_PT_ZROWP
    addx2         a4, a4, a15
    l32i          a15, a2, PIP3D_PT_DELTA
    add           a5, a4, a15
.Lpt_pix:
    srai          a15, a6, 14
    extui         a15, a15, 0, 16
    l16ui         a13, a4, 0
    extui         a13, a13, 0, 15
    bge           a13, a15, .Lpt_step
    l32i          a13, a2, PIP3D_PT_BAYERP
    extui         a15, a14, 0, 2
    addx2         a13, a15, a13
    l16ui         a13, a13, 0
    srli          a13, a13, 2
    s16i          a13, a9, PIP3D_FB_DITH
    srai          a15, a6, 14
    s16i          a15, a9, PIP3D_FB_DEPTH
    s32i          a4, a10, PIP3D_FB_ZP
    s32i          a5, a10, PIP3D_FB_FP
    ee.vsr.32     q5, q0
    ee.vsr.32     q6, q1
    ee.vunzip.16  q5, q6
    ee.vst.128.ip q5, a11, 16
    ee.vsr.32     q5, q2
    ee.vsr.32     q6, q3
    ee.vunzip.16  q5, q6
    ee.vst.128.ip q5, a11, 16
    ee.vsr.32     q5, q4
    ee.vunzip.16  q5, q6
    ee.vst.128.ip q5, a11, 16
    addi          a9, a9, 2
    addi          a10, a10, 4
    addi          a12, a12, -1
    bnez          a12, .Lpt_step
    s32i          a8, a2, PIP3D_PT_COUNT
    s32i          a14, a2, PIP3D_PT_X
    mov.n         a15, a2
    ee.vst.128.ip q0, a15, 16
    ee.vst.128.ip q1, a15, 16
    ee.vst.128.ip q2, a15, 16
    ee.vst.128.ip q3, a15, 16
    ee.vst.128.ip q4, a15, 0
    movi.n        a15, 8
    s32i          a15, a3, PIP3D_FB_COUNT
    mov.n         a10, a3
    call8         pip3d_phong_full
    l32i          a15, a2, PIP3D_PT_SPEC
    s32i          a15, a3, PIP3D_FB_SPEC
    l32i          a8, a2, PIP3D_PT_COUNT
    l32i          a14, a2, PIP3D_PT_X
    mov.n         a15, a2
    ee.vld.128.ip q0, a15, 16
    ee.vld.128.ip q1, a15, 16
    ee.vld.128.ip q2, a15, 16
    ee.vld.128.ip q3, a15, 16
    ee.vld.128.ip q4, a15, 0
    movi.n        a12, 8
    mov.n         a9, a3
    mov.n         a10, a3
    addmi         a11, a3, 768
    addi          a11, a11, PIP3D_FB_REC - 768
.Lpt_step:
    addi          a13, a2, PIP3D_PT_GX
    ee.vld.128.ip q5, a13, 16
    ee.vadds.s32  q0, q0, q5
    ee.vld.128.ip q6, a13, 16
    ee.vadds.s32  q1, q1, q6
    ee.vld.128.ip q5, a13, 16
    ee.vadds.s32  q2, q2, q5
    ee.vld.128.ip q6, a13, 16
    ee.vadds.s32  q3, q3, q6
    ee.vld.128.ip q5, a13, 0
    ee.vadds.s32  q4, q4, q5
    add           a6, a6, a7
    addi          a4, a4, 2
    addi          a5, a5, 2
    addi          a14, a14, 1
    addi          a8, a8, -1
    bnez          a8, .Lpt_pix
.Lpt_next:
    addmi         a13, a2, 256
    addi          a13, a13, PIP3D_PT_GY - 256
    ee.vld.128.ip q5, a13, 16
    ee.vadds.s32  q0, q0, q5
    ee.vld.128.ip q6, a13, 16
    ee.vadds.s32  q1, q1, q6
    ee.vld.128.ip q5, a13, 16
    ee.vadds.s32  q2, q2, q5
    ee.vld.128.ip q6, a13, 16
    ee.vadds.s32  q3, q3, q6
    ee.vld.128.ip q5, a13, 0
    ee.vadds.s32  q4, q4, q5
    l32i          a4, a2, PIP3D_PT_XL
    l32i          a5, a2, PIP3D_PT_DXL
    add           a4, a4, a5
    s32i          a4, a2, PIP3D_PT_XL
    l32i          a4, a2, PIP3D_PT_XR
    l32i          a5, a2, PIP3D_PT_DXR
    add           a4, a4, a5
    s32i          a4, a2, PIP3D_PT_XR
    l32i          a4, a2, PIP3D_PT_ZROW
    l32i          a5, a2, PIP3D_PT_ZY
    add           a4, a4, a5
    s32i          a4, a2, PIP3D_PT_ZROW
    l32i          a4, a2, PIP3D_PT_ZROWP
    l32i          a5, a2, PIP3D_PT_ROWBYTES
    add           a4, a4, a5
    s32i          a4, a2, PIP3D_PT_ZROWP
    l32i          a4, a2, PIP3D_PT_BAYERP
    l32i          a5, a2, PIP3D_PT_BAYER
    sub           a4, a4, a5
    addi          a4, a4, 16
    extui         a4, a4, 0, 6
    add           a4, a4, a5
    s32i          a4, a2, PIP3D_PT_BAYERP
    l32i          a4, a2, PIP3D_PT_ROWS
    addi          a4, a4, -1
    s32i          a4, a2, PIP3D_PT_ROWS
    beqz          a4, .Lpt_part
    j             .Lpt_row
.Lpt_part:
    l32i          a4, a2, PIP3D_PT_ROWS2
    beqz          a4, .Lpt_done
    s32i          a4, a2, PIP3D_PT_ROWS
    movi.n        a5, 0
    s32i          a5, a2, PIP3D_PT_ROWS2
    l32i          a4, a2, PIP3D_PT_XL2
    s32i          a4, a2, PIP3D_PT_XL
    l32i          a4, a2, PIP3D_PT_XR2
    s32i          a4, a2, PIP3D_PT_XR
    l32i          a4, a2, PIP3D_PT_DXL2
    s32i          a4, a2, PIP3D_PT_DXL
    l32i          a4, a2, PIP3D_PT_DXR2
    s32i          a4, a2, PIP3D_PT_DXR
    j             .Lpt_row
.Lpt_done:
    movi.n        a15, 8
    sub           a15, a15, a12
    s32i          a15, a3, PIP3D_FB_COUNT
    l32i          a15, a1, 0
    wsr.sar       a15
endkernel pip3d_phong_tri

#endif
