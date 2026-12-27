#include "Rendering/Simd/Asm.h"

#if PIP3D_SIMD

    .section .rodata.pip3d_pixels, "a", @progbits
    .align 4
pip3d_add_lanes:
    .short 0x7C00, 0x07E0, 0x001F, 0x7FFF

kernel pip3d_fill16, IRAM, 32
    bcast16       q0, a4, 0, a8
    loopnez       a3, 1f
    ee.vst.128.ip q0, a2, 16
1:
endkernel pip3d_fill16

kernel pip3d_copy32, IRAM
    loopnez       a4, 1f
    ee.vld.128.ip q0, a3, 16
    ee.vld.128.ip q1, a3, 16
    ee.vst.128.ip q0, a2, 16
    ee.vst.128.ip q1, a2, 16
1:
endkernel pip3d_copy32

kernel pip3d_fill_pairs, IRAM
    ee.movi.32.q  q0, a4, 0
    ee.movi.32.q  q0, a5, 1
    ee.movi.32.q  q0, a4, 2
    ee.movi.32.q  q0, a5, 3
    loopnez       a3, 1f
    ee.vst.128.ip q0, a2, 16
1:
endkernel pip3d_fill_pairs

    .macro add565_pixels
    ee.vsr.32     q2, q0
    ee.andq       q2, q2, q5
    ee.vsr.32     q3, q1
    ee.andq       q3, q3, q5
    ee.vadds.s16  q2, q2, q3
    ee.andq       q2, q2, q5
    ee.vsl.32     q2, q2
    ee.andq       q3, q0, q6
    ee.andq       q4, q1, q6
    ee.vadds.s16  q3, q3, q4
    ee.vmin.s16   q3, q3, q6
    ee.orq        q2, q2, q3
    ee.andq       q3, q0, q7
    ee.andq       q4, q1, q7
    ee.vadds.s16  q3, q3, q4
    ee.vmin.s16   q3, q3, q7
    ee.orq        q2, q2, q3
    .endm

    .macro add565_setup saved, t1, t2
    rsr           \saved, sar
    bcast16i      q5, 0x7C00, 0, \t1, \t2
    bcast16i      q6, 0x07E0, 2, \t1, \t2
    bcast16i      q7, 0x001F, 4, \t1, \t2
    movi          \t1, 1
    wsr.sar       \t1
    .endm

kernel pip3d_add565, FLASH, 32
    add565_setup  a8, a9, a10
    loopnez       a4, 1f
    ee.vld.128.ip q1, a3, 16
    ee.vld.128.ip q0, a2, 0
    add565_pixels
    ee.vst.128.ip q2, a2, 16
1:
    wsr.sar       a8
endkernel pip3d_add565

kernel pip3d_add565x2, FLASH, 32
    add565_setup  a8, a9, a10
    loopnez       a5, 1f
    ee.vld.128.ip q1, a4, 16
    ee.vld.128.ip q0, a2, 0
    add565_pixels
    ee.vst.128.ip q2, a2, 16
    ee.vld.128.ip q0, a3, 0
    add565_pixels
    ee.vst.128.ip q2, a3, 16
1:
    wsr.sar       a8
endkernel pip3d_add565x2

kernel pip3d_gain565, FLASH, 48
    rsr           a10, sar
    movi          a9, 8
    wsr.sar       a9
    bcast16       q7, a4, 0, a8
    bcast16i      q4, 0x001F, 2, a8, a11
    bcast16i      q5, 0x07E0, 4, a8, a11
    bcast16i      q6, 0x00F8, 6, a8, a11
    loopnez       a3, 1f
    ee.vld.128.ip q0, a2, 0
    ee.ldqa.s16.128.ip a5, 16
    ee.vsr.32     q1, q0
    ee.andq       q1, q1, q6
    ee.vmulas.s16.qacc q1, q7
    ee.andq       q2, q0, q5
    ee.srcmb.s16.qacc q1, a9, 0
    ee.ldqa.s16.128.ip a5, 16
    ee.vmin.s16   q1, q1, q6
    ee.vmulas.s16.qacc q2, q7
    ee.andq       q1, q1, q6
    ee.vsl.32     q3, q1
    ee.srcmb.s16.qacc q2, a9, 0
    ee.ldqa.s16.128.ip a5, -32
    ee.vmin.s16   q2, q2, q5
    ee.andq       q1, q0, q4
    ee.andq       q2, q2, q5
    ee.vmulas.s16.qacc q1, q7
    ee.orq        q3, q3, q2
    ee.srcmb.s16.qacc q1, a9, 0
    ee.vmin.s16   q1, q1, q4
    ee.orq        q3, q3, q1
    ee.vst.128.ip q3, a2, 16
1:
    wsr.sar       a10
endkernel pip3d_gain565

kernel pip3d_blend565, FLASH, 96
    rsr           a10, sar
    movi          a8, 0x1F
    s16i          a8, a1, 64
    movi          a9, 0x3F
    s16i          a9, a1, 66
    s16i          a4, a1, 68
    s16i          a7, a1, 70
    s16i          a6, a1, 72
    s16i          a5, a1, 74
    addi          a11, a1, 64
    mov           a12, a1
    ee.vldbc.16.ip q1, a11, 2
    ee.vldbc.16.ip q2, a11, 2
    ee.vldbc.16.ip q3, a11, 2
    ee.vldbc.16.ip q4, a11, 2
    ee.vst.128.ip q4, a12, 16
    ee.vldbc.16.ip q4, a11, 2
    ee.vst.128.ip q4, a12, 16
    ee.vldbc.16.ip q4, a11, 2
    ee.vst.128.ip q4, a12, 16
    movi          a8, 5
    movi          a9, 11
    movi          a13, 8
    mov           a11, a1
    loopnez       a3, 1f
    ee.vld.128.ip q0, a2, 0
    wsr.sar       a8
    ee.andq       q6, q0, q1
    ee.ldqa.u16.128.ip a11, 16
    ee.vmulas.u16.qacc q6, q3
    ee.vsr.32     q5, q0
    ee.srcmb.s16.qacc q7, a13, 0
    ee.andq       q5, q5, q2
    ee.ldqa.u16.128.ip a11, 16
    ee.vmulas.u16.qacc q5, q3
    ee.srcmb.s16.qacc q6, a13, 0
    ee.vsl.32     q6, q6
    ee.orq        q7, q7, q6
    wsr.sar       a9
    ee.vsr.32     q5, q0
    ee.andq       q5, q5, q1
    ee.ldqa.u16.128.ip a11, -32
    ee.vmulas.u16.qacc q5, q3
    ee.srcmb.s16.qacc q6, a13, 0
    ee.vsl.32     q6, q6
    ee.orq        q7, q7, q6
    ee.vst.128.ip q7, a2, 16
1:
    wsr.sar       a10
endkernel pip3d_blend565

    .macro depth_keep z, keep, above
    ee.vld.128.ip q2, \z, 16
    ee.vldbc.16.ip q3, \keep, 2
    ee.andq       q2, q2, q3
    ee.vldbc.16.ip q3, \above, 2
    ee.vcmp.lt.s16 q2, q2, q3
    ee.andq       q1, q1, q2
    .endm

kernel pip3d_add565z, FLASH, 48
    rsr           a8, sar
    movi          a7, pip3d_add_lanes
    ee.vldbc.16.ip q5, a7, 2
    ee.vldbc.16.ip q6, a7, 2
    ee.vldbc.16.ip q7, a7, 2
    ee.vldbc.16   q4, a7
    ee.vldbc.16   q3, a6
    mov           a10, a1
    ee.vst.128.ip q4, a10, 16
    ee.vst.128.ip q3, a10, -16
    addi          a11, a1, 16
    ssai          1
    loopnez       a5, 1f
    ee.vld.128.ip q1, a3, 16
    ee.vld.128.ip q2, a4, 16
    ee.vld.128.ip q4, a10, 0
    ee.vld.128.ip q3, a11, 0
    ee.andq       q2, q2, q4
    ee.vld.128.ip q0, a2, 0
    ee.vcmp.lt.s16 q2, q2, q3
    ee.andq       q1, q1, q2
    add565_pixels
    ee.vst.128.ip q2, a2, 16
1:
    wsr.sar       a8
endkernel pip3d_add565z

    .macro dark_fix p, t, u
    ee.andq       \t, \p, q6
    ee.vcmp.eq.s16 \u, \t, q5
    ee.vcmp.eq.s16 \t, \t, q7
    ee.andq       \t, \t, \p
    ee.xorq       \p, \p, \t
    ee.xorq       \t, \p, q4
    ee.andq       \t, \t, \u
    ee.xorq       \p, \p, \t
    .endm

    .macro dark_setup
    bcast16       q6, a4, 0, a8
    bcast16       q5, a5, 2, a8
    bcast16       q4, a6, 4, a8
    ee.zero.q     q7
    .endm

kernel pip3d_dark_swap, IRAM, 32
    dark_setup
    mov           a5, a2
    loopnez       a3, 1f
    ee.vld.128.ip q0, a5, 16
    ee.vld.128.ip q1, a5, 16
    dark_fix      q0, q2, q3
    dark_fix      q1, q2, q3
    ee.vunzip.8   q0, q1
    ee.vzip.8     q1, q0
    ee.vst.128.ip q1, a2, 16
    ee.vst.128.ip q0, a2, 16
1:
endkernel pip3d_dark_swap

#if defined(CONFIG_PIPCORE_DISPLAY_ST7789) || defined(CONFIG_PIPCORE_DISPLAY_ST7796)
kernel pip3d_dark_fix, FLASH, 32
#else
kernel pip3d_dark_fix, IRAM, 32
#endif
    dark_setup
    mov           a7, a2
    loopnez       a3, 1f
    ee.vld.128.ip q0, a7, 16
    ee.vld.128.ip q1, a7, 16
    dark_fix      q0, q2, q3
    dark_fix      q1, q2, q3
    ee.vst.128.ip q0, a2, 16
    ee.vst.128.ip q1, a2, 16
1:
endkernel pip3d_dark_fix

kernel pip3d_z_clear, IRAM, 16
    ee.zero.q     q0
    ee.zero.q     q1
    loopnez       a3, 1f
    ee.vld.128.ip q2, a2, 16
    ee.vcmp.eq.s16 q2, q2, q0
    ee.orq        q1, q1, q2
1:
    ee.zero.accx
    ee.vmulas.s8.accx q1, q1
    rur.accx_0    a2
endkernel pip3d_z_clear

kernel pip3d_z_min8, IRAM, 32
    rsr           a8, sar
    movi          a5, 0x7fff
    bcast16       q7, a5, 0, a6
    ee.orq        q0, q7, q7
    loopnez       a3, 1f
    ee.vld.128.xp q1, a2, a4
    ee.andq       q1, q1, q7
    ee.vmin.s16   q0, q0, q1
1:
    ssai          16
    ee.vsr.32     q1, q0
    ee.vmin.s16   q0, q0, q1
    ee.movi.32.a  q0, a2, 0
    ee.movi.32.a  q0, a3, 1
    minu          a2, a2, a3
    ee.movi.32.a  q0, a3, 2
    minu          a2, a2, a3
    ee.movi.32.a  q0, a3, 3
    minu          a2, a2, a3
    wsr.sar       a8
endkernel pip3d_z_min8

#endif
