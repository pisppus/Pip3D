#include "Rendering/Simd/Asm.h"
#include "Rendering/Simd/Rasterizer/Texture.hpp"

#if PIP3D_SIMD

#ifndef PIP3D_TEX_CUT
#define PIP3D_TEX_CUT 0
#define PIP3D_TEX_KERNEL pip3d_tex_rows
#define PIP3D_TEX_SECTION IRAM_LIT
#endif

    .macro gather8 qa, qb, qi, base
    ee.ldxq.32    \qa, \qi, \base, 0, 0
    ee.ldxq.32    \qa, \qi, \base, 1, 1
    ee.ldxq.32    \qa, \qi, \base, 2, 2
    ee.ldxq.32    \qa, \qi, \base, 3, 3
    ee.ldxq.32    \qb, \qi, \base, 0, 4
    ee.ldxq.32    \qb, \qi, \base, 1, 5
    ee.ldxq.32    \qb, \qi, \base, 2, 6
    ee.ldxq.32    \qb, \qi, \base, 3, 7
    .endm

    .macro tex_advance_depth
    ee.vldbc.32.ip q7, a7, 4
    ee.vld.128.ip q1, a4, 0
    ee.vsr.32     q6, q4
    ee.vsr.32     q0, q5
    ee.vunzip.16  q6, q0
    ee.vld.128.ip q0, a6, 16
    ee.vadds.s32  q4, q4, q7
    ee.vadds.s32  q5, q5, q7
    .endm

    .macro tex_mask reg
    ee.vld.128.ip q7, \reg, 0
    ee.andq       q6, q6, q7
    .endm

#if PIP3D_TEX_CUT
    .macro tex_depth_test next
    ee.andq       q7, q1, q0
    ee.vcmp.gt.s16 q7, q6, q7
    addi          a12, a2, PIP3D_TJ_ZSPILL
    ee.vst.128.ip q6, a12, 0
    addi          a4, a4, 16
    ee.zero.accx
    ee.vmulas.s16.accx q7, q7
    ee.vst.128.ip q7, a9, 0
    rur.accx_0    a12
    beqz          a12, \next
    .endm

    .macro tex_cut
    addi          a12, a2, PIP3D_TJ_ZSPILL
    ee.vld.128.ip q6, a12, PIP3D_TJ_HOLE - PIP3D_TJ_ZSPILL
    ee.vld.128.ip q7, a12, 0
    ee.vcmp.eq.s16 q7, q0, q7
    ee.vld.128.ip q1, a9, 0
    ee.andq       q7, q7, q1
    ee.xorq       q7, q7, q1
    ee.vst.128.ip q7, a9, 0
    addi          a12, a4, -16
    ee.vld.128.ip q1, a12, 0
    ee.xorq       q6, q1, q6
    ee.andq       q6, q6, q7
    ee.xorq       q1, q1, q6
    ee.vst.128.ip q1, a12, 0
    .endm
#else
    .macro tex_depth_test next
    ee.andq       q7, q1, q0
    ee.vcmp.gt.s16 q7, q6, q7
    ee.xorq       q6, q1, q6
    ee.andq       q6, q6, q7
    ee.xorq       q1, q1, q6
    ee.vst.128.ip q1, a4, 16
    ee.zero.accx
    ee.vmulas.s16.accx q7, q7
    ee.vst.128.ip q7, a9, 0
    rur.accx_0    a12
    beqz          a12, \next
    .endm
#endif

    .macro tex_indices
    ee.vld.128.ip q1, a6, 16
    ee.vld.128.ip q7, a6, 16
    ee.vmul.u16   q6, q2, q1
    ee.vmul.u16   q0, q3, q7
    ee.vld.128.ip q1, a6, 16
    ee.vld.128.ip q7, a6, 16
    ee.andq       q6, q6, q1
    ee.andq       q0, q0, q7
    ee.vld.128.ip q7, a9, 0
    ee.orq        q6, q6, q0
    ee.andq       q6, q6, q7
    .endm

    .macro tex_gather
    gather8       q0, q1, q6, a10
    ee.vld.128.ip q6, a6, 16
    ee.vunzip.16  q0, q1
    ee.vld.128.ip q7, a6, 16
    ee.andq       q6, q6, q2
    ee.vmul.s16   q6, q6, q7
    ee.xorq       q1, q0, q1
    ee.andq       q1, q1, q6
    ee.xorq       q0, q0, q1
    .endm

    .macro tex_tint skip
    beqz          a11, \skip
    l32i          a12, a2, PIP3D_TJ_G
    l32i          a14, a2, PIP3D_TJ_LIT_P
    ee.vld.128.ip q1, a14, 16
    ee.andq       q6, q0, q1
    ee.vld.128.ip q7, a12, 16
    ee.vmul.u16   q6, q6, q7
    ee.vld.128.ip q1, a14, 16
    ee.vadds.s16  q6, q6, q1
    ee.vld.128.ip q1, a14, 16
    ee.andq       q6, q6, q1
    ee.vld.128.ip q1, a14, 16
    ee.vmul.u16   q6, q6, q1
    ee.vld.128.ip q1, a14, 16
    ee.andq       q7, q0, q1
    ee.vld.128.ip q1, a12, 16
    ee.vmul.u16   q7, q7, q1
    ee.vld.128.ip q1, a14, 16
    ee.vadds.s16  q7, q7, q1
    ee.vld.128.ip q1, a14, 16
    ee.andq       q7, q7, q1
    ee.orq        q6, q6, q7
    ee.vld.128.ip q1, a14, 16
    ee.andq       q7, q0, q1
    ee.vld.128.ip q1, a14, 16
    ee.vmul.u16   q7, q7, q1
    ee.vmul.u16   q7, q7, q1
    ee.vld.128.ip q1, a12, 16
    ssai          9
    ee.vmul.u16   q7, q7, q1
    ee.vld.128.ip q1, a14, 16
    ee.vadds.s16  q7, q7, q1
    ee.vld.128.ip q1, a14, 16
    ssai          14
    ee.vmul.u16   q7, q7, q1
    ee.orq        q0, q6, q7
\skip:
    .endm

    .macro tex_blend
    ee.vld.128.ip q1, a3, 0
    ee.vld.128.ip q7, a9, 0
    ee.xorq       q6, q1, q0
    ee.andq       q6, q6, q7
    ee.xorq       q1, q1, q6
    ee.vst.128.ip q1, a3, 0
    .endm

    .macro tex_light_step
    l32i          a12, a2, PIP3D_TJ_G
    addi          a11, a12, PIP3D_TL_DWG
    .rept 3
    ee.vld.128.ip q6, a12, 0
    ee.vldbc.16.ip q7, a11, 2
    ee.vadds.s16  q6, q6, q7
    ee.vst.128.ip q6, a12, 16
    .endr
    movi.n        a11, 2
    .endm

    .macro lm_ptr reg, off
    .if (\off) < 128
    addi          \reg, a12, \off
    .elseif (\off) < 384
    addmi         \reg, a12, 256
    addi          \reg, \reg, (\off) - 256
    .else
    addmi         \reg, a12, 512
    addi          \reg, \reg, (\off) - 512
    .endif
    .endm

    .macro lm_advance
    l32i          a12, a2, PIP3D_TJ_LM
    l32i          a13, a12, PIP3D_LM_GX
    l32i          a14, a12, PIP3D_LM_IDX
    addi          a13, a13, 8
    addi          a14, a14, 1
    s32i          a13, a12, PIP3D_LM_GX
    s32i          a14, a12, PIP3D_LM_IDX
    .endm

    .macro lm_channel ch, sar
    ssai          \sar
    lm_ptr        a14, (PIP3D_LM_CMASK+16*\ch)
    ee.vld.128.ip q6, a14, 0
    lm_ptr        a14, (PIP3D_LM_KMUL+16*\ch)
    ee.vld.128.ip q7, a14, 0
    lm_ptr        a14, PIP3D_LM_C
    ee.vld.128.ip q0, a14, 16
    ee.vld.128.ip q1, a14, 16
    ee.vld.128.ip q2, a14, 16
    ee.vld.128.ip q3, a14, 0
    ee.andq       q0, q0, q6
    ee.andq       q1, q1, q6
    ee.andq       q2, q2, q6
    ee.andq       q3, q3, q6
    ee.vmul.u16   q0, q0, q7
    ee.vmul.u16   q1, q1, q7
    ee.vmul.u16   q2, q2, q7
    ee.vmul.u16   q3, q3, q7
    ssai          4
    lm_ptr        a14, PIP3D_LM_FX
    ee.vld.128.ip q6, a14, 16
    ee.vsubs.s16  q1, q1, q0
    ee.vsubs.s16  q3, q3, q2
    ee.vmul.s16   q1, q1, q6
    ee.vmul.s16   q3, q3, q6
    ee.vld.128.ip q7, a14, 0
    ee.vadds.s16  q0, q0, q1
    ee.vadds.s16  q2, q2, q3
    ee.vsubs.s16  q2, q2, q0
    ee.vmul.s16   q2, q2, q7
    ee.vadds.s16  q0, q0, q2
    ee.vst.128.ip q0, a13, 16
    .endm

    .macro lm_row src, dst
    lm_ptr        a14, \src
    ee.vld.128.ip q3, a14, 0
    lm_ptr        a14, PIP3D_LM_ONES
    ee.vld.128.ip q6, a14, 0
    ee.andq       q7, q3, q6
    ee.vcmp.eq.s16 q7, q7, q6
    lm_ptr        a14, PIP3D_LM_ODD
    ee.vst.128.ip q7, a14, 0
    ssai          1
    ee.vmul.u16   q3, q3, q6
    ee.vadds.s16  q6, q3, q6
    gather8       q0, q1, q3, a13
    gather8       q2, q7, q6, a13
    ee.vunzip.16  q0, q1
    ee.vunzip.16  q2, q7
    ee.vld.128.ip q7, a14, 0
    ee.xorq       q6, q0, q1
    ee.andq       q6, q6, q7
    ee.xorq       q0, q0, q6
    ee.xorq       q6, q1, q2
    ee.andq       q6, q6, q7
    ee.xorq       q1, q1, q6
    lm_ptr        a14, \dst
    ee.vst.128.ip q0, a14, 16
    ee.vst.128.ip q1, a14, 0
    .endm

    .macro lm_sample
    lm_ptr        a14, PIP3D_LM_SAVE
    ee.vst.128.ip q2, a14, 16
    ee.vst.128.ip q3, a14, 0
    l32i          a13, a12, PIP3D_LM_IDX
    movi.n        a14, 7
    remu          a13, a13, a14
    s32i          a13, a12, PIP3D_LM_IDX
    slli          a13, a13, 3
    l32i          a14, a12, PIP3D_LM_GX
    sub           a13, a14, a13
    s32i          a13, a12, PIP3D_LM_BASE
    l32i          a14, a12, PIP3D_LM_DUX
    mull          a14, a14, a13
    l32i          a13, a12, PIP3D_LM_UROW
    add           a14, a14, a13
    srai          a14, a14, 12
    s16i          a14, a12, PIP3D_LM_TMP + 4
    l32i          a13, a12, PIP3D_LM_BASE
    l32i          a14, a12, PIP3D_LM_DVX
    mull          a14, a14, a13
    l32i          a13, a12, PIP3D_LM_VROW
    add           a14, a14, a13
    srai          a14, a14, 12
    s16i          a14, a12, PIP3D_LM_TMP + 6
    l32i          a13, a12, PIP3D_LM_BASE
    l32i          a14, a12, PIP3D_LM_XS
    sub           a14, a14, a13
    s16i          a14, a12, PIP3D_LM_TMP
    l32i          a14, a12, PIP3D_LM_XE
    sub           a14, a14, a13
    s16i          a14, a12, PIP3D_LM_TMP + 2
    lm_ptr        a14, PIP3D_LM_TMP
    ee.vldbc.16.ip q6, a14, 2
    ee.vldbc.16.ip q7, a14, 2
    ee.vld.128.ip q0, a12, 0
    ee.vmax.s16   q0, q0, q6
    ee.vmin.s16   q0, q0, q7
    ee.vldbc.16.ip q2, a14, 2
    ee.vldbc.16.ip q3, a14, 0
    lm_ptr        a13, PIP3D_LM_DUS
    ee.vldbc.16.ip q6, a13, 2
    ee.vldbc.16.ip q7, a13, 0
    ssai          6
    ee.vmul.s16   q6, q0, q6
    ee.vmul.s16   q7, q0, q7
    ee.vadds.s16  q2, q2, q6
    ee.vadds.s16  q3, q3, q7
    lm_ptr        a14, PIP3D_LM_UMAX
    ee.zero.q     q6
    ee.vmax.s16   q2, q2, q6
    ee.vmax.s16   q3, q3, q6
    ee.vld.128.ip q6, a14, 16
    ee.vmin.s16   q2, q2, q6
    ee.vld.128.ip q7, a14, 0
    ee.vmin.s16   q3, q3, q7
    lm_ptr        a14, PIP3D_LM_ONES
    ee.vld.128.ip q6, a14, 0
    ssai          7
    ee.vmul.u16   q0, q2, q6
    ee.vmul.u16   q1, q3, q6
    lm_ptr        a14, PIP3D_LM_TW
    ee.vld.128.ip q7, a14, 0
    ssai          0
    ee.vmul.u16   q1, q1, q7
    ee.vadds.s16  q0, q0, q1
    lm_ptr        a14, PIP3D_LM_ONES
    ee.vld.128.ip q1, a14, 0
    ee.andq       q7, q0, q1
    ee.vcmp.eq.s16 q7, q7, q1
    ssai          1
    ee.vmul.u16   q0, q0, q1
    lm_ptr        a14, PIP3D_LM_ODD
    ee.vst.128.ip q7, a14, 0
    l32i          a13, a12, PIP3D_LM_TILES
    gather8       q6, q7, q0, a13
    ee.vunzip.16  q6, q7
    ee.vld.128.ip q1, a14, 0
    ee.xorq       q7, q7, q6
    ee.andq       q7, q7, q1
    ee.xorq       q6, q6, q7
    lm_ptr        a14, PIP3D_LM_K3FFF
    ee.vld.128.ip q0, a14, 16
    ee.andq       q7, q6, q0
    ee.vld.128.ip q1, a14, 0
    lm_ptr        a14, PIP3D_LM_C
    ee.vst.128.ip q7, a14, 0
    lm_ptr        a14, PIP3D_LM_ONES
    ee.vld.128.ip q0, a14, 0
    ssai          14
    ee.vmul.u16   q6, q6, q0
    ee.vcmp.eq.s16 q1, q6, q1
    ssai          1
    ee.vmul.u16   q7, q6, q0
    ee.vadds.s16  q6, q6, q7
    ee.vadds.s16  q6, q6, q0
    lm_ptr        a14, (PIP3D_LM_C + 16)
    ee.vst.128.ip q6, a14, 0
    ssai          6
    ee.vmul.u16   q6, q2, q0
    ee.andq       q6, q6, q0
    ee.vmul.u16   q7, q3, q0
    ee.andq       q7, q7, q0
    ee.vadds.s16  q6, q6, q7
    ee.vadds.s16  q6, q6, q7
    lm_ptr        a14, PIP3D_LM_C
    ee.vld.128.ip q7, a14, 0
    ee.vadds.s16  q6, q6, q7
    ee.andq       q6, q6, q1
    l32i          a13, a12, PIP3D_LM_DESCS
    gather8       q0, q7, q6, a13
    ee.vunzip.16  q0, q7
    ee.vld.128.ip q6, a14, 16
    ee.vadds.s16  q6, q6, q6
    ee.xorq       q0, q0, q6
    ee.andq       q0, q0, q1
    ee.xorq       q6, q6, q0
    ee.vld.128.ip q0, a14, 0
    ee.xorq       q7, q7, q0
    ee.andq       q7, q7, q1
    ee.xorq       q7, q0, q7
    lm_ptr        a14, PIP3D_LM_FRAC
    ee.vld.128.ip q0, a14, 0
    ee.andq       q1, q7, q0
    lm_ptr        a14, PIP3D_LM_K16
    ee.vld.128.ip q0, a14, 0
    ee.andq       q0, q7, q0
    ee.vadds.s16  q0, q0, q0
    ee.vadds.s16  q0, q0, q0
    lm_ptr        a14, PIP3D_LM_K127
    ee.vld.128.ip q7, a14, 0
    ee.xorq       q7, q7, q0
    ee.andq       q2, q2, q7
    ee.andq       q3, q3, q7
    lm_ptr        a14, PIP3D_LM_ONES
    ee.vld.128.ip q0, a14, 0
    ee.vadds.s16  q7, q7, q0
    ssai          7
    ee.vmul.u16   q7, q7, q1
    ee.vadds.s16  q7, q7, q0
    ssai          3
    ee.vmul.u16   q2, q2, q1
    ee.vmul.u16   q3, q3, q1
    lm_ptr        a14, PIP3D_LM_FRAC
    ee.vld.128.ip q0, a14, 0
    ee.andq       q1, q2, q0
    ee.andq       q0, q3, q0
    lm_ptr        a14, PIP3D_LM_FX
    ee.vst.128.ip q1, a14, 16
    ee.vst.128.ip q0, a14, 0
    lm_ptr        a14, PIP3D_LM_ONES
    ee.vld.128.ip q0, a14, 0
    ssai          4
    ee.vmul.u16   q2, q2, q0
    ee.vmul.u16   q3, q3, q0
    ssai          0
    ee.vmul.u16   q3, q3, q7
    ee.vadds.s16  q2, q2, q3
    ee.vadds.s16  q2, q2, q6
    ee.vadds.s16  q3, q2, q7
    lm_ptr        a14, PIP3D_LM_N0
    ee.vst.128.ip q2, a14, 16
    ee.vst.128.ip q3, a14, 0
    l32i          a13, a12, PIP3D_LM_NODES
    lm_row        PIP3D_LM_N0, PIP3D_LM_C
    lm_row        PIP3D_LM_N1, (PIP3D_LM_C + 32)
    lm_ptr        a13, PIP3D_LM_PTS
    lm_channel    0, 15
    lm_channel    1, 12
    lm_channel    2, 5
    lm_ptr        a14, PIP3D_LM_SAVE
    ee.vld.128.ip q2, a14, 16
    ee.vld.128.ip q3, a14, 0
    l32i          a13, a12, PIP3D_LM_IDX
    .endm

    .macro lm_light id
    l32i          a12, a2, PIP3D_TJ_LM
    l32i          a13, a12, PIP3D_LM_IDX
    blti          a13, 7, .Llmr_\id
    lm_sample
.Llmr_\id:
    lm_ptr        a14, PIP3D_LM_PTS
    addx2         a14, a13, a14
    lm_ptr        a13, PIP3D_LM_KVEC
    ee.vld.128.ip q1, a13, 0
    ssai          3
    l32i          a13, a2, PIP3D_TJ_G
    .rept 3
    ee.vldbc.16.ip q6, a14, 2
    ee.vldbc.16.ip q7, a14, 14
    ee.vsubs.s16  q7, q7, q6
    ee.vmul.s16   q7, q7, q1
    ee.vadds.s16  q6, q6, q7
    ee.vst.128.ip q6, a13, 16
    .endr
    ssai          14
    .endm

    .macro tex_next id, kind
.Lnext_\id:
    ee.vldbc.16.ip q6, a7, 2
    ee.vldbc.16.ip q1, a7, 2
    addi          a3, a3, 16
    mov.n         a6, a8
    ee.vadds.s16  q2, q2, q6
    ee.vadds.s16  q3, q3, q1
    addi          a7, a7, -8
    .if \kind == 0
    bnei          a11, 2, .Lnolit_\id
    tex_light_step
    j             .Lstep_\id
.Lnolit_\id:
    bnei          a11, 3, .Lstep_\id
    lm_advance
.Lstep_\id:
    .elseif \kind == 1
    tex_light_step
    .elseif \kind == 3
    lm_advance
    .endif
    .endm

    .macro fog_channel sh, dst
    ssai          \sh
    ee.zero.qacc
    ee.vsr.32     q6, q0
    ee.vld.128.ip q7, a12, 16
    ee.andq       q6, q6, q7
    ee.vldbc.16.ip q7, a13, 2
    ee.vmulas.u16.qacc q6, q7
    ee.vldbc.16.ip q6, a13, 2
    ee.vld.128.ip q7, a12, 16
    ee.vadds.s16  q6, q6, q7
    ee.vld.128.ip q7, a12, 16
    ee.vmulas.u16.qacc q6, q7
    ee.srcmb.s16.qacc q6, a14, 0
    ee.vsl.32     q6, q6
    ee.orq        \dst, q1, q6
    .endm

    .macro tex_group id, kind, ma=, mb=
    tex_advance_depth
    .ifnb \ma
    tex_mask      \ma
    .endif
    .ifnb \mb
    tex_mask      \mb
    .endif
    tex_depth_test .Lnext_\id
    .if \kind == 3
    lm_light      \id
    l32i          a13, a12, PIP3D_LM_PLAIN
    bnez          a13, .Lplain_\id
    .elseif \kind == 0
    bnei          a11, 3, .Llm_\id
    lm_light      \id
    l32i          a13, a12, PIP3D_LM_PLAIN
    bnez          a13, .Lplain_\id
.Llm_\id:
    .endif
    tex_indices
    tex_gather
    .if \kind == 3 || \kind == 0
    j             .Ltexel_\id
.Lplain_\id:
    ee.vcmp.eq.s16 q0, q0, q0
.Ltexel_\id:
    .endif
#if PIP3D_TEX_CUT
    tex_cut
#endif
    l32i          a13, a2, PIP3D_TJ_FOG_ON
    tex_tint      .Lskip_\id
    beqz          a13, .Lfogoff_\id
    movi.n        a12, \id
    s32i          a12, a2, PIP3D_TJ_FOG_RET
    j             .Lfog
.Lfogret_\id:
.Lfogoff_\id:
    tex_blend
    tex_next      \id, \kind
    .endm

    .macro light_weight off, tmp, shift
    l32i          a8, a11, PIP3D_TL_LROW+\off
    l32i          a9, a11, PIP3D_TL_LX+\off
    mull          a9, a9, a3
    add           a8, a8, a9
    srai          a8, a8, \shift
    s16i          a8, a11, PIP3D_TL_TMPW+\tmp
    .endm

kernel PIP3D_TEX_KERNEL, PIP3D_TEX_SECTION, 32
    rsr           a15, sar
    s32i          a15, a1, 0
    j             .Lmain

.Lfog:
    ee.movi.32.a  q5, a12, 0
    l32i          a13, a2, PIP3D_TJ_DZ8
    sub           a12, a12, a13
    srai          a12, a12, 14
    movi.n        a13, 0
    max           a12, a12, a13
    movi.n        a13, 1
    slli          a13, a13, 15
    addi          a13, a13, -1
    min           a12, a12, a13
    l32i          a13, a2, PIP3D_TJ_FOG_KNEE_CODE
    blt           a13, a12, .Lfog_near
    l32i          a13, a2, PIP3D_TJ_FOG_FARQ16
    mull          a12, a12, a13
    movi.n        a13, 1
    slli          a13, a13, 15
    add           a12, a12, a13
    srli          a12, a12, 16
    j             .Lfog_units
.Lfog_near:
    sub           a12, a12, a13
    l32i          a13, a2, PIP3D_TJ_FOG_NEAR_MUL
    mull          a12, a12, a13
    l32i          a13, a2, PIP3D_TJ_FOG_KNEE_Z
    add           a12, a12, a13
.Lfog_units:
    movi.n        a13, 1
    moveqz        a12, a13, a12
    or            a13, a13, a12
    nsau          a13, a13
    movi.n        a14, 26
    sub           a13, a14, a13
    movi.n        a14, 0
    max           a13, a13, a14
    ssr           a13
    srl           a14, a12
    slli          a13, a13, 5
    add           a14, a14, a13
    l32i          a13, a2, PIP3D_TJ_FOG_LEVELS
    slli          a14, a14, 1
    add           a13, a13, a14
    l16ui         a13, a13, 0
    movi          a14, 256
    sub           a14, a14, a13
    addi          a12, a2, PIP3D_TJ_FOG_REC
    s16i          a14, a12, 0
    s16i          a14, a12, 4
    s16i          a14, a12, 8
    l32i          a14, a2, PIP3D_TJ_FOG_BLUE
    mull          a14, a14, a13
    s16i          a14, a12, 2
    l32i          a14, a2, PIP3D_TJ_FOG_GREEN
    mull          a14, a14, a13
    s16i          a14, a12, 6
    l32i          a14, a2, PIP3D_TJ_FOG_RED
    mull          a14, a14, a13
    s16i          a14, a12, 10
    mov.n         a13, a12
    addi          a12, a2, PIP3D_TJ_FOG_K
    movi.n        a14, 8
    ee.vld.128.ip q6, a12, 16
    ee.andq       q6, q0, q6
    ee.vldbc.16.ip q7, a13, 2
    ee.zero.qacc
    ee.vmulas.u16.qacc q6, q7
    ee.vldbc.16.ip q6, a13, 2
    ee.vld.128.ip q7, a12, 16
    ee.vadds.s16  q6, q6, q7
    ee.vld.128.ip q7, a12, 16
    ee.vmulas.u16.qacc q6, q7
    ee.srcmb.s16.qacc q1, a14, 0
    fog_channel   5, q1
    fog_channel   11, q0
    ssai          14
    l32i          a12, a2, PIP3D_TJ_FOG_RET
    beqi          a12, 1, .Lfogret_1
    beqi          a12, 2, .Lfogret_2
    beqi          a12, 3, .Lfogret_3
    beqi          a12, 4, .Lfogret_4
    j             .Lfogret_5

.Lcut:
    sub           a13, a5, a13
    l32i          a11, a2, PIP3D_TJ_CHUNK
    addi          a11, a11, -1
    and           a13, a13, a11
    s32i          a13, a2, PIP3D_TJ_SKEW
    j             .Lcut_done

.Lmain:
    ssai          14
    l32i          a13, a2, PIP3D_TJ_KS
    ee.vld.128.ip q7, a13, 0
    addi          a12, a2, PIP3D_TJ_MU
    ee.vldbc.16.ip q5, a12, 2
    ee.vldbc.16.ip q6, a12, 2
    ee.vmul.s16   q5, q5, q7
    ee.vmul.s16   q6, q6, q7
    addi          a12, a2, PIP3D_TJ_RU
    ee.vst.128.ip q5, a12, 16
    ee.vst.128.ip q6, a12, 16
    l32i          a10, a2, PIP3D_TJ_TEX
    l32i          a8, a2, PIP3D_TJ_KC
    addi          a7, a2, PIP3D_TJ_DZ8
    l32i          a12, a2, PIP3D_TJ_LIGHT
    beqz          a12, .Llight_done
    l32i          a13, a2, PIP3D_TJ_G
    bnei          a12, 2, .Llight_fixed
    addi          a12, a13, PIP3D_TL_LW4
    addi          a13, a13, PIP3D_TL_RL
    .rept 3
    ee.vldbc.16.ip q5, a12, 2
    ee.vmul.s16   q5, q5, q7
    ee.vst.128.ip q5, a13, 16
    .endr
    j             .Llight_done
.Llight_fixed:
    addi          a12, a2, PIP3D_TJ_WM
    .rept 3
    ee.vldbc.16.ip q5, a12, 2
    ee.vst.128.ip q5, a13, 16
    .endr
.Llight_done:

.Lrow:
    l32i          a3, a2, PIP3D_TJ_XL
    l32i          a4, a2, PIP3D_TJ_XR
    l32i          a5, a2, PIP3D_TJ_DXL
    l32i          a9, a2, PIP3D_TJ_DXR
    add           a11, a3, a5
    add           a12, a4, a9
    s32i          a11, a2, PIP3D_TJ_XL
    s32i          a12, a2, PIP3D_TJ_XR
    srai          a3, a3, 16
    srai          a4, a4, 16
    movi.n        a13, 0
    max           a13, a3, a13
    l32i          a11, a2, PIP3D_TJ_LIGHT
    bnei          a11, 3, .Lrow_xs
    l32i          a11, a2, PIP3D_TJ_LM
    s32i          a13, a11, PIP3D_LM_XS
    l32i          a5, a2, PIP3D_TJ_ROW_BYTES
    srai          a5, a5, 1
    addi          a5, a5, -1
    min           a5, a4, a5
    s32i          a5, a11, PIP3D_LM_XE
.Lrow_xs:
    l32i          a5, a2, PIP3D_TJ_MAX_X
    l32i          a9, a2, PIP3D_TJ_MIN_X
    max           a3, a3, a9
    min           a4, a4, a5
    sub           a9, a4, a3
    bltz          a9, .Lrow_end
    srai          a5, a3, 3
    srai          a9, a4, 3
    sub           a9, a9, a5
    addi          a9, a9, 1
    s32i          a9, a2, PIP3D_TJ_NG
    srai          a13, a13, 3
    bne           a13, a5, .Lcut
.Lcut_done:
    slli          a5, a5, 3
    s32i          a5, a2, PIP3D_TJ_XA
    extui         a9, a3, 0, 3
    slli          a9, a9, 4
    l32i          a11, a2, PIP3D_TJ_TAB_L
    add           a9, a9, a11
    s32i          a9, a2, PIP3D_TJ_ML
    extui         a9, a4, 0, 3
    slli          a9, a9, 4
    l32i          a11, a2, PIP3D_TJ_TAB_R
    add           a9, a9, a11
    s32i          a9, a2, PIP3D_TJ_MR

.Lspan:
    l32i          a9, a2, PIP3D_TJ_SKEW
    l32i          a12, a2, PIP3D_TJ_CHUNK
    l32i          a5, a2, PIP3D_TJ_NG
    sub           a12, a12, a9
    min           a11, a5, a12
    l32i          a13, a2, PIP3D_TJ_ML
    l32i          a14, a2, PIP3D_TJ_ONES
    mov.n         a15, a14
    bne           a5, a11, .Lchunk
    l32i          a12, a2, PIP3D_TJ_MR
    bnei          a11, 1, .Lmr
    mov.n         a14, a12
    j             .Lchunk
.Lmr:
    mov.n         a15, a12
.Lchunk:
    sub           a12, a5, a11
    s32i          a12, a2, PIP3D_TJ_NG
    l32i          a12, a2, PIP3D_TJ_XA
    slli          a9, a11, 3
    add           a9, a9, a12
    s32i          a9, a2, PIP3D_TJ_XA
    l32i          a9, a2, PIP3D_TJ_ONES
    s32i          a9, a2, PIP3D_TJ_ML
    mov.n         a5, a11
    l32i          a6, a2, PIP3D_TJ_SKEW
    l32i          a8, a2, PIP3D_TJ_UROW
    slli          a3, a6, 3
    sub           a3, a12, a3
    l32i          a9, a2, PIP3D_TJ_DUX
    mull          a9, a9, a3
    add           a8, a8, a9
    srai          a8, a8, 10
    l32i          a9, a2, PIP3D_TJ_UMASK
    and           a8, a8, a9
    l32i          a9, a2, PIP3D_TJ_VROW
    l32i          a11, a2, PIP3D_TJ_DVX
    mull          a11, a11, a3
    add           a9, a9, a11
    srai          a9, a9, 10
    l32i          a11, a2, PIP3D_TJ_VMASK
    and           a9, a9, a11
    beqz          a6, .Lskew_done
    l16si         a4, a2, PIP3D_TJ_DU8
    mull          a4, a4, a6
    add           a8, a8, a4
    extui         a8, a8, 0, 16
    l16si         a4, a2, PIP3D_TJ_DV8
    mull          a4, a4, a6
    add           a9, a9, a4
    movi.n        a4, 0
    s32i          a4, a2, PIP3D_TJ_SKEW
.Lskew_done:
    slli          a9, a9, 16
    or            a8, a8, a9
    s32i          a8, a2, PIP3D_TJ_UVB
    l32i          a8, a2, PIP3D_TJ_ZROW
    l32i          a9, a2, PIP3D_TJ_DZDX
    mull          a9, a9, a12
    add           a8, a8, a9
    s32i          a8, a2, PIP3D_TJ_ZBASE
    l32i          a9, a2, PIP3D_TJ_LIGHT
    bnei          a9, 2, .Llm_chunk
    l32i          a11, a2, PIP3D_TJ_G
    light_weight  0, 0, 11
    light_weight  4, 2, 10
    light_weight  8, 4, 12
    beqz          a6, .Lweights
    .irp          at, 0, 2, 4
    l16si         a8, a11, PIP3D_TL_DWG+\at
    l16si         a9, a11, PIP3D_TL_TMPW+\at
    mull          a8, a8, a6
    add           a8, a8, a9
    s16i          a8, a11, PIP3D_TL_TMPW+\at
    .endr
.Lweights:
    addi          a9, a11, PIP3D_TL_TMPW
    addi          a8, a11, PIP3D_TL_RL
    .rept 3
    ee.vldbc.16.ip q6, a9, 2
    ee.vld.128.ip q7, a8, 16
    ee.vadds.s16  q6, q6, q7
    ee.vst.128.ip q6, a11, 16
    .endr
    j             .Lnolight
.Llm_chunk:
    bnei          a9, 3, .Lnolight
    l32i          a11, a2, PIP3D_TJ_LM
    s32i          a12, a11, PIP3D_LM_GX
    addi          a8, a6, 7
    s32i          a8, a11, PIP3D_LM_IDX
.Lnolight:
    l32i          a4, a2, PIP3D_TJ_ZP
    slli          a9, a12, 1
    add           a4, a4, a9
    l32i          a3, a2, PIP3D_TJ_DELTA
    add           a3, a3, a4
    l32i          a11, a2, PIP3D_TJ_LIGHT
    l32i          a9, a2, PIP3D_TJ_SPILLP
    l32i          a8, a2, PIP3D_TJ_KC
    mov.n         a6, a8
    addi          a12, a2, PIP3D_TJ_UVB
    ee.vldbc.16.ip q2, a12, 2
    ee.vldbc.16.ip q3, a12, 2
    addi          a12, a2, PIP3D_TJ_RU
    ee.vld.128.ip q4, a12, 16
    ee.vld.128.ip q5, a12, 16
    ee.vadds.s16  q2, q2, q4
    ee.vadds.s16  q3, q3, q5
    addi          a12, a2, PIP3D_TJ_ZBASE
    ee.vldbc.32.ip q6, a12, 0
    mov.n         a12, a2
    ee.vld.128.ip q4, a12, 16
    ee.vld.128.ip q5, a12, 16
    ee.vadds.s32  q4, q4, q6
    ee.vadds.s32  q5, q5, q6

    tex_group     1, 0, a13, a14
    addi          a5, a5, -1
    beqz          a5, .Lspan_end
    addi          a5, a5, -1
    beqz          a5, .Llast
    beqi          a11, 3, .Llm_loop
    bnei          a11, 2, .Lfixed_loop
.Llit_loop:
    tex_group     2, 1
    addi          a5, a5, -1
    bnez          a5, .Llit_loop
    j             .Llast
.Llm_loop:
    tex_group     5, 3
    addi          a5, a5, -1
    bnez          a5, .Llm_loop
    j             .Llast
.Lfixed_loop:
    tex_group     3, 2
    addi          a5, a5, -1
    bnez          a5, .Lfixed_loop
.Llast:
    tex_group     4, 0, a15
.Lspan_end:
    l32i          a9, a2, PIP3D_TJ_NG
    bnez          a9, .Lspan

.Lrow_end:
    l32i          a3, a2, PIP3D_TJ_LIGHT
    bnei          a3, 2, .Lrow_lm
    l32i          a3, a2, PIP3D_TJ_G
    l32i          a4, a3, PIP3D_TL_LROW
    l32i          a5, a3, PIP3D_TL_LY
    add           a4, a4, a5
    s32i          a4, a3, PIP3D_TL_LROW
    l32i          a4, a3, PIP3D_TL_LROW+4
    l32i          a5, a3, PIP3D_TL_LY+4
    add           a4, a4, a5
    s32i          a4, a3, PIP3D_TL_LROW+4
    l32i          a4, a3, PIP3D_TL_LROW+8
    l32i          a5, a3, PIP3D_TL_LY+8
    add           a4, a4, a5
    s32i          a4, a3, PIP3D_TL_LROW+8
    j             .Lstep_done
.Lrow_lm:
    bnei          a3, 3, .Lstep_done
    l32i          a3, a2, PIP3D_TJ_LM
    l32i          a4, a3, PIP3D_LM_UROW
    l32i          a5, a3, PIP3D_LM_DUY
    add           a4, a4, a5
    s32i          a4, a3, PIP3D_LM_UROW
    l32i          a4, a3, PIP3D_LM_VROW
    l32i          a5, a3, PIP3D_LM_DVY
    add           a4, a4, a5
    s32i          a4, a3, PIP3D_LM_VROW
.Lstep_done:
    l32i          a3, a2, PIP3D_TJ_FOG_ROW
    addi          a3, a3, 1
    extui         a3, a3, 0, 2
    s32i          a3, a2, PIP3D_TJ_FOG_ROW
    slli          a3, a3, 4
    l32i          a4, a2, PIP3D_TJ_FOG_ON
    beqz          a4, .Lfog_row_done
    l32i          a4, a2, PIP3D_TJ_FOG_DITHER
    add           a4, a4, a3
    ee.vld.128.ip q6, a4, 0
    addi          a4, a2, PIP3D_TJ_FOG_K+16
    ee.vst.128.ip q6, a4, 48
    ee.vst.128.ip q6, a4, 48
    ee.vst.128.ip q6, a4, 0
.Lfog_row_done:
    l32i          a4, a2, PIP3D_TJ_LIGHT
    beqz          a4, .Llit_row_done
    l32i          a4, a2, PIP3D_TJ_LIT_TAB
    slli          a5, a3, 1
    add           a3, a3, a5
    add           a4, a4, a3
    ee.vld.128.ip q5, a4, 16
    ee.vld.128.ip q6, a4, 16
    ee.vld.128.ip q7, a4, 0
    l32i          a4, a2, PIP3D_TJ_LIT_P
    addi          a4, a4, 16
    ee.vst.128.ip q5, a4, 64
    ee.vst.128.ip q6, a4, 64
    ee.vst.128.ip q7, a4, 0
.Llit_row_done:
    l32i          a3, a2, PIP3D_TJ_ZROW
    l32i          a4, a2, PIP3D_TJ_DZDY
    add           a3, a3, a4
    s32i          a3, a2, PIP3D_TJ_ZROW
    l32i          a3, a2, PIP3D_TJ_UROW
    l32i          a4, a2, PIP3D_TJ_DUY
    add           a3, a3, a4
    s32i          a3, a2, PIP3D_TJ_UROW
    l32i          a3, a2, PIP3D_TJ_VROW
    l32i          a4, a2, PIP3D_TJ_DVY
    add           a3, a3, a4
    s32i          a3, a2, PIP3D_TJ_VROW
    l32i          a3, a2, PIP3D_TJ_ZP
    l32i          a4, a2, PIP3D_TJ_ROW_BYTES
    add           a3, a3, a4
    s32i          a3, a2, PIP3D_TJ_ZP
    l32i          a4, a2, PIP3D_TJ_ZEND
    sub           a4, a3, a4
    bnez          a4, .Lrow
    l32i          a4, a2, PIP3D_TJ_ZEND2
    beqz          a4, .Ldone
    s32i          a4, a2, PIP3D_TJ_ZEND
    movi.n        a5, 0
    s32i          a5, a2, PIP3D_TJ_ZEND2
    l32i          a5, a2, PIP3D_TJ_XL2
    s32i          a5, a2, PIP3D_TJ_XL
    l32i          a5, a2, PIP3D_TJ_XR2
    s32i          a5, a2, PIP3D_TJ_XR
    l32i          a5, a2, PIP3D_TJ_DXL2
    s32i          a5, a2, PIP3D_TJ_DXL
    l32i          a5, a2, PIP3D_TJ_DXR2
    s32i          a5, a2, PIP3D_TJ_DXR
    j             .Lrow
.Ldone:
    l32i          a15, a1, 0
    wsr.sar       a15
endkernel PIP3D_TEX_KERNEL

#endif
