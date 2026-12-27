#include "Rendering/Simd/Asm.h"

#if PIP3D_SIMD

kernel pip3d_glyph, FLASH
    loopnez       a4, .Lend
    l16ui         a8, a3, 0
    addi.n        a3, a3, 2
    srli          a10, a8, 8
    extui         a9, a8, 4, 4
    mull          a10, a10, a6
    extui         a8, a8, 0, 4
    addi          a11, a8, -15
    add.n         a10, a10, a9
    addx2         a10, a10, a2
    bnez          a11, .Lblend
    s16i          a7, a10, 0
    j             .Lnext
.Lblend:
    l16ui         a9, a10, 0
    slli          a8, a8, 4
    add.n         a8, a8, a5
    l32i.n        a11, a8, 0
    extui         a12, a9, 0, 5
    slli          a12, a12, 16
    srli          a13, a9, 11
    extui         a14, a9, 5, 6
    or            a12, a12, a13
    l32i.n        a9, a8, 4
    mull          a12, a12, a11
    mull          a14, a14, a11
    l32i.n        a11, a8, 8
    add.n         a12, a12, a9
    add.n         a14, a14, a11
    extui         a9, a12, 8, 5
    extui         a11, a14, 8, 6
    slli          a9, a9, 11
    slli          a11, a11, 5
    extui         a12, a12, 24, 5
    or            a9, a9, a11
    or            a9, a9, a12
    s16i          a9, a10, 0
.Lnext:
    nop.n
.Lend:
endkernel pip3d_glyph

#endif
