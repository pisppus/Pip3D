#pragma once

#define PIP3D_LAMP_RUN 128
#define PIP3D_LAMP_STRIDE (PIP3D_LAMP_RUN * 2)

#ifndef __ASSEMBLER__

#include <cstdint>

#include "Core/Platform.hpp"

#if PIP3D_SIMD

extern "C"
{
    void pip3d_lamp_add1(uint16_t *dst, const uint16_t *level, uint32_t blocks, const uint16_t *dither, const uint16_t *k,
                         const uint16_t *albedo);
    void pip3d_lamp_add2(uint16_t *dst, const uint16_t *level, uint32_t blocks, const uint16_t *dither, const uint16_t *k,
                         const uint16_t *albedo);
    void pip3d_lamp_add3(uint16_t *dst, const uint16_t *level, uint32_t blocks, const uint16_t *dither, const uint16_t *k,
                         const uint16_t *albedo);
    void pip3d_lamp_shape(int16_t *level, uint32_t blocks, const int16_t *k);
    void pip3d_expand_cells(int16_t *out, const int16_t *top, const int16_t *bot, uint32_t groups, const uint16_t *k);
}

namespace pip3D::Simd
{
    PIP3D_FORCE_INLINE void lampAdd(int lamps, uint16_t *__restrict__ dst, const uint16_t *__restrict__ level,
                                    uint32_t blocks, const uint16_t *__restrict__ dither,
                                    const uint16_t *__restrict__ k, const uint16_t *__restrict__ albedo) noexcept
    {
        if (lamps == 1)
            pip3d_lamp_add1(dst, level, blocks, dither, k, albedo);
        else if (lamps == 2)
            pip3d_lamp_add2(dst, level, blocks, dither, k, albedo);
        else
            pip3d_lamp_add3(dst, level, blocks, dither, k, albedo);
    }

    PIP3D_FORCE_INLINE void lampShape(int16_t *__restrict__ level, uint32_t blocks, const int16_t *__restrict__ k) noexcept
    {
        pip3d_lamp_shape(level, blocks, k);
    }

    PIP3D_FORCE_INLINE void expandCells(int16_t *__restrict__ out, const int16_t *__restrict__ top,
                                        const int16_t *__restrict__ bot, uint32_t groups,
                                        const uint16_t *__restrict__ k) noexcept
    {
        pip3d_expand_cells(out, top, bot, groups, k);
    }
}

#endif

#endif
