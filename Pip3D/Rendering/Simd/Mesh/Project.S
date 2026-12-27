#include "Rendering/Simd/Asm.h"
#include "Rendering/Simd/Mesh/Project.hpp"

#if PIP3D_SIMD

    .macro project_setup
    lsi           f0, a2, PIP3D_PK_KX0
    lsi           f1, a2, PIP3D_PK_KY0
    lsi           f2, a2, PIP3D_PK_KW0
    lsi           f3, a2, PIP3D_PK_KX1
    lsi           f4, a2, PIP3D_PK_KY1
    lsi           f5, a2, PIP3D_PK_KW1
    lsi           f6, a2, PIP3D_PK_KX2
    lsi           f7, a2, PIP3D_PK_KY2
    lsi           f8, a2, PIP3D_PK_KW2
    l32i          a7, a2, PIP3D_PK_NEARM1
    l32i          a8, a2, PIP3D_PK_LEFT
    l32i          a9, a2, PIP3D_PK_RIGHTM1
    l32i          a10, a2, PIP3D_PK_HEIGHTM1
    .endm

    .macro project_first load, step
    \load         a15, a3, 0
    lsi           f9, a2, PIP3D_PK_KXT
    lsi           f10, a2, PIP3D_PK_KYT
    ufloat.s      f12, a15, 0
    \load         a15, a3, \step
    lsi           f11, a2, PIP3D_PK_KWT
    ufloat.s      f13, a15, 0
    \load         a15, a3, 2*\step
    addi          a3, a3, 3*\step
    ufloat.s      f14, a15, 0
    madd.s        f9, f0, f12
    madd.s        f10, f1, f12
    madd.s        f11, f2, f12
    madd.s        f9, f3, f13
    madd.s        f10, f4, f13
    madd.s        f11, f5, f13
    madd.s        f9, f6, f14
    madd.s        f10, f7, f14
    madd.s        f11, f8, f14
    recip0.s      f12, f11
    const.s       f13, 1
    msub.s        f13, f11, f12
    madd.s        f12, f12, f13
    mul.s         f9, f9, f12
    mul.s         f10, f10, f12
    rfr           a11, f12
    ssi           f12, a5, 8
    ssi           f9, a5, 0
    ssi           f10, a5, 4
    addi          a11, a11, -1
    trunc.s       a12, f9, 0
    trunc.s       a13, f10, 0
    addi          a5, a5, 12
    .endm

    .macro project_code
    saltu         a11, a7, a11
    salt          a14, a12, a8
    addx2         a11, a14, a11
    salt          a14, a9, a12
    addx4         a11, a14, a11
    extui         a14, a13, 31, 1
    addx8         a11, a14, a11
    salt          a14, a10, a13
    slli          a14, a14, 4
    or            a11, a11, a14
    abs           a14, a12
    abs           a15, a13
    or            a14, a14, a15
    extui         a14, a14, 30, 2
    addi          a14, a14, 3
    srli          a14, a14, 2
    slli          a14, a14, 5
    or            a11, a11, a14
    movi.n        a14, 0
    max           a14, a13, a14
    min           a14, a14, a10
    l32i          a15, a2, PIP3D_PK_BANDMUL
    mull          a14, a14, a15
    extui         a14, a14, 20, 12
    slli          a14, a14, 8
    or            a11, a11, a14
    s16i          a11, a6, 0
    .endm

    .macro project_body load, step
    project_setup
    beqz          a4, 9f
    project_first \load, \step
    addi          a4, a4, -1
    loopnez       a4, 8f
    \load         a15, a3, 0
    saltu         a11, a7, a11
    lsi           f9, a2, PIP3D_PK_KXT
    ufloat.s      f12, a15, 0
    \load         a15, a3, \step
    salt          a14, a12, a8
    lsi           f10, a2, PIP3D_PK_KYT
    ufloat.s      f13, a15, 0
    \load         a15, a3, 2*\step
    addx2         a11, a14, a11
    lsi           f11, a2, PIP3D_PK_KWT
    ufloat.s      f14, a15, 0
    addi          a3, a3, 3*\step
    salt          a14, a9, a12
    madd.s        f9, f0, f12
    madd.s        f10, f1, f12
    madd.s        f11, f2, f12
    addx4         a11, a14, a11
    extui         a14, a13, 31, 1
    madd.s        f9, f3, f13
    madd.s        f10, f4, f13
    madd.s        f11, f5, f13
    addx8         a11, a14, a11
    salt          a14, a10, a13
    madd.s        f9, f6, f14
    madd.s        f10, f7, f14
    madd.s        f11, f8, f14
    slli          a14, a14, 4
    or            a11, a11, a14
    abs           a14, a12
    abs           a15, a13
    recip0.s      f12, f11
    or            a14, a14, a15
    const.s       f13, 1
    extui         a14, a14, 30, 2
    msub.s        f13, f11, f12
    addi          a14, a14, 3
    srli          a14, a14, 2
    slli          a14, a14, 5
    or            a11, a11, a14
    madd.s        f12, f12, f13
    movi.n        a14, 0
    max           a14, a13, a14
    min           a14, a14, a10
    l32i          a15, a2, PIP3D_PK_BANDMUL
    mul.s         f9, f9, f12
    mul.s         f10, f10, f12
    mull          a14, a14, a15
    rfr           a15, f12
    ssi           f12, a5, 8
    extui         a14, a14, 20, 12
    ssi           f9, a5, 0
    slli          a14, a14, 8
    ssi           f10, a5, 4
    or            a11, a11, a14
    trunc.s       a12, f9, 0
    s16i          a11, a6, 0
    trunc.s       a13, f10, 0
    addi          a6, a6, 2
    addi          a11, a15, -1
    addi          a5, a5, 12
8:
    project_code
9:
    .endm

kernel pip3d_project_u8, IRAM_TEX
    project_body  l8ui, 1
endkernel pip3d_project_u8

kernel pip3d_project_u16, IRAM_TEX
    project_body  l16ui, 2
endkernel pip3d_project_u16

    .macro classify_face cull, sfx
    l8ui          a2, a3, 0
    l8ui          a14, a3, 1
    l8ui          a15, a3, 2
    add           a3, a3, a4
    addx2         a5, a2, a6
    addx2         a12, a14, a6
    addx2         a13, a15, a6
    l16ui         a5, a5, 0
    l16ui         a12, a12, 0
    l16ui         a13, a13, 0
    .if \cull
    addx2         a2, a2, a2
    addx2         a14, a14, a14
    addx2         a15, a15, a15
    addx4         a2, a2, a7
    addx4         a14, a14, a7
    addx4         a15, a15, a7
    .endif
    or            a11, a5, a12
    or            a11, a11, a13
    bbsi          a11, 0, .Lcl_rare_\sfx
    bbsi          a11, 5, .Lcl_rare_\sfx
    .if \cull
    lsi           f0, a2, 0
    lsi           f1, a2, 4
    lsi           f2, a14, 0
    lsi           f3, a14, 4
    lsi           f4, a15, 0
    lsi           f5, a15, 4
    sub.s         f2, f2, f0
    sub.s         f5, f5, f1
    sub.s         f3, f3, f1
    sub.s         f4, f4, f0
    mul.s         f6, f2, f5
    .endif
    and           a11, a5, a12
    and           a11, a11, a13
    extui         a11, a11, 1, 4
    srli          a5, a5, 8
    srli          a12, a12, 8
    srli          a13, a13, 8
    .if \cull
    msub.s        f6, f3, f4
    .endif
    bnez          a11, .Lcl_zero_\sfx
    minu          a11, a5, a12
    maxu          a5, a5, a12
    minu          a11, a11, a13
    maxu          a5, a5, a13
    movi.n        a12, 2
    ssl           a5
    sll           a12, a12
    movi.n        a13, -1
    ssl           a11
    sll           a13, a13
    addi          a12, a12, -1
    and           a12, a12, a13
    .if \cull
    ole.s         b0, f7, f6
    bt            b0, .Lcl_back_\sfx
    .endif
    or            a9, a9, a12
.Lcl_store_\sfx:
    s16i          a12, a8, 0
    addi          a8, a8, 2
    .endm

    .macro classify_loop cull, sfx
    loopnez       a5, .Lcl_end_\sfx
    classify_face \cull, \sfx
.Lcl_end_\sfx:
    j             .Lcl_done
.Lcl_zero_\sfx:
    movi.n        a12, 0
    j             .Lcl_store_\sfx
    .if \cull
.Lcl_back_\sfx:
    movi.n        a12, 0
    addi          a10, a10, 1
    j             .Lcl_store_\sfx
    .endif
.Lcl_rare_\sfx:
    and           a11, a5, a12
    and           a11, a11, a13
    bbsi          a11, 0, .Lcl_behind_\sfx
    or            a11, a5, a12
    or            a11, a11, a13
    movi.n        a12, 0
    bbci          a11, 0, .Lcl_store_\sfx
    l32i          a13, a1, 4
    movi          a12, -1
    addi          a13, a13, 1
    s32i          a13, a1, 4
    j             .Lcl_store_\sfx
.Lcl_behind_\sfx:
    movi.n        a12, 0
    addi          a10, a10, 1
    j             .Lcl_store_\sfx
    .endm

kernel pip3d_classify, IRAM, 32
    s32i          a2, a1, 0
    movi.n        a5, 0
    s32i          a5, a1, 4
    rsr           a5, sar
    s32i          a5, a1, 8
    l32i          a3, a2, PIP3D_CJ_FACES
    l32i          a4, a2, PIP3D_CJ_STRIDE
    l32i          a6, a2, PIP3D_CJ_CODE
    l32i          a7, a2, PIP3D_CJ_SCR
    l32i          a8, a2, PIP3D_CJ_MASK
    l32i          a15, a2, PIP3D_CJ_CULL
    l32i          a5, a2, PIP3D_CJ_COUNT
    movi.n        a9, 0
    movi.n        a10, 0
    wfr           f7, a9
    beqz          a15, .Lcl_nocull
    classify_loop 1, c
.Lcl_nocull:
    classify_loop 0, n
.Lcl_done:
    l32i          a2, a1, 0
    l32i          a11, a1, 4
    s32i          a10, a2, PIP3D_CJ_CULLED
    s32i          a9, a2, PIP3D_CJ_REACH
    s32i          a11, a2, PIP3D_CJ_CLIP
    l32i          a11, a1, 8
    wsr.sar       a11
endkernel pip3d_classify

#endif
