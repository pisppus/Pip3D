#pragma once

#include <cstdint>

#include "Core/Platform.hpp"

#if PIP3D_SIMD

extern "C"
{
    void pip3d_shift_runs(uint16_t *dst, const uint16_t *center, const uint16_t *runs, uint32_t count);
    void pip3d_vignette565(uint16_t *px, uint32_t blocks, const int16_t *k, const int16_t *d0, const uint16_t *dith);
    void pip3d_grade565(uint16_t *px, uint32_t blocks, const int16_t *k, const int16_t *u, const uint16_t *masks,
                        const uint16_t *stream, uint32_t shR, uint32_t shG, uint32_t shB, const uint16_t *dv);
}

namespace pip3D::Simd
{
    PIP3D_FORCE_INLINE void shiftRuns(uint16_t *__restrict__ dst, const uint16_t *__restrict__ center,
                                      const uint16_t *__restrict__ runs, uint32_t count) noexcept
    {
        pip3d_shift_runs(dst, center, runs, count);
    }

    PIP3D_FORCE_INLINE void vignette565(uint16_t *__restrict__ px, uint32_t blocks, const int16_t *__restrict__ k,
                                        const int16_t *__restrict__ d0, const uint16_t *__restrict__ dith) noexcept
    {
        pip3d_vignette565(px, blocks, k, d0, dith);
    }

    PIP3D_FORCE_INLINE void grade565(uint16_t *__restrict__ px, uint32_t blocks, const int16_t *__restrict__ k,
                                     const int16_t *__restrict__ u, const uint16_t *__restrict__ masks,
                                     const uint16_t *__restrict__ stream, uint32_t shR, uint32_t shG,
                                     uint32_t shB, const uint16_t *__restrict__ dv) noexcept
    {
        pip3d_grade565(px, blocks, k, u, masks, stream, shR, shG, shB, dv);
    }
}

#endif
