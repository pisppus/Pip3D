#pragma once

#include "sdkconfig.h"

#ifndef PIP3D_SIMD
#ifdef CONFIG_PIP3D_SIMD
#define PIP3D_SIMD 1
#else
#define PIP3D_SIMD 0
#endif
#endif

#ifndef PIP3D_SCREEN_WIDTH
#ifdef CONFIG_PIP3D_SCREEN_WIDTH
#define PIP3D_SCREEN_WIDTH CONFIG_PIP3D_SCREEN_WIDTH
#else
#define PIP3D_SCREEN_WIDTH 480
#endif
#endif

#define PIP3D_SURFACE_WIDTH ((PIP3D_SCREEN_WIDTH + 31) & ~31)

#ifndef PIP3D_FAST_TEXTURES
#ifdef CONFIG_PIP3D_FAST_TEXTURES
#define PIP3D_FAST_TEXTURES 1
#else
#define PIP3D_FAST_TEXTURES 0
#endif
#endif

#define IRAM .iram1
#define FLASH .text
#if PIP3D_FAST_TEXTURES
#define IRAM_LIT FLASH
#define IRAM_TEX IRAM
#else
#define IRAM_LIT IRAM
#define IRAM_TEX FLASH
#endif

#if PIP3D_SIMD

    .macro kernel name, where, frame=16
    .section \where\().\name, "ax", @progbits
    .align 4
    .global \name
    .type \name, @function
\name:
    entry         a1, \frame
    .set .Lframe, \frame
    .endm

    .macro endkernel name
    retw
    .size \name, . - \name
    .endm

    .macro bcast16 q, val, off, tmp
    .if (\off) + 2 > .Lframe - 16
    .error "bcast16: the frame of this kernel has no room for the local, make it bigger"
    .endif
    s16i          \val, a1, \off
    addi          \tmp, a1, \off
    ee.vldbc.16   \q, \tmp
    .endm

    .macro bcast16i q, imm, off, tmp, tmp2
    movi          \tmp2, \imm
    bcast16       \q, \tmp2, \off, \tmp
    .endm

#endif
