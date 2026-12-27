#pragma once

#include <cstdint>

#include "Core/Platform.hpp"

#if PIP3D_SIMD

extern "C"
{
    void pip3d_fill16(uint16_t *dst, uint32_t blocks, uint32_t value);
    void pip3d_copy32(uint16_t *dst, const uint16_t *src, uint32_t pairs);
    void pip3d_fill_pairs(uint16_t *dst, uint32_t blocks, uint32_t a, uint32_t b);
    void pip3d_add565(uint16_t *dst, const uint16_t *src, uint32_t blocks);
    void pip3d_add565x2(uint16_t *dstA, uint16_t *dstB, const uint16_t *src, uint32_t blocks);
    void pip3d_gain565(uint16_t *px, uint32_t blocks, uint32_t gain, const uint16_t *dv);
    void pip3d_blend565(uint16_t *dst, uint32_t blocks, uint32_t ia, uint32_t rC, uint32_t gC, uint32_t bC);
    void pip3d_add565z(uint16_t *dst, const uint16_t *line, const uint16_t *depth, uint32_t blocks, const uint16_t *above);
    void pip3d_dark_swap(uint16_t *px, uint32_t groups, uint32_t mask, uint32_t key, uint32_t target);
    void pip3d_dark_fix(uint16_t *px, uint32_t groups, uint32_t mask, uint32_t key, uint32_t target);
    uint32_t pip3d_z_clear(const uint16_t *z, uint32_t groups);
    uint32_t pip3d_z_min8(const uint16_t *z, uint32_t rows, uint32_t strideBytes);
}

namespace pip3D::Simd
{
    PIP3D_FORCE_INLINE void fill16(uint16_t *__restrict__ dst, uint32_t blocks, uint16_t value) noexcept
    {
        pip3d_fill16(dst, blocks, value);
    }

    PIP3D_FORCE_INLINE void copy32(uint16_t *__restrict__ dst, const uint16_t *__restrict__ src,
                                   uint32_t pairs) noexcept
    {
        pip3d_copy32(dst, src, pairs);
    }

    PIP3D_FORCE_INLINE void fillPairs(uint16_t *__restrict__ dst, uint32_t blocks, uint32_t a,
                                      uint32_t b) noexcept
    {
        pip3d_fill_pairs(dst, blocks, a, b);
    }

    PIP3D_FORCE_INLINE void add565(uint16_t *__restrict__ dst, const uint16_t *__restrict__ src,
                                   uint32_t blocks) noexcept
    {
        pip3d_add565(dst, src, blocks);
    }

    PIP3D_FORCE_INLINE void add565x2(uint16_t *__restrict__ dstA, uint16_t *__restrict__ dstB,
                                     const uint16_t *__restrict__ src, uint32_t blocks) noexcept
    {
        pip3d_add565x2(dstA, dstB, src, blocks);
    }

    PIP3D_FORCE_INLINE void gain565(uint16_t *__restrict__ px, uint32_t blocks, uint32_t gain,
                                    const uint16_t *__restrict__ dv) noexcept
    {
        pip3d_gain565(px, blocks, gain, dv);
    }

    PIP3D_FORCE_INLINE void blend565(uint16_t *__restrict__ dst, uint32_t blocks, uint16_t ia, uint16_t rC,
                                     uint16_t gC, uint16_t bC) noexcept
    {
        pip3d_blend565(dst, blocks, ia, rC, gC, bC);
    }

    PIP3D_FORCE_INLINE void add565z(uint16_t *__restrict__ dst, const uint16_t *__restrict__ line,
                                    const uint16_t *__restrict__ depth, uint32_t blocks,
                                    const uint16_t *above) noexcept
    {
        pip3d_add565z(dst, line, depth, blocks, above);
    }

    PIP3D_FORCE_INLINE void darkSwap(uint16_t *__restrict__ px, uint32_t groups, uint32_t mask, uint32_t key, uint32_t target) noexcept
    {
        pip3d_dark_swap(px, groups, mask, key, target);
    }

    PIP3D_FORCE_INLINE void darkFix(uint16_t *__restrict__ px, uint32_t groups, uint32_t mask, uint32_t key, uint32_t target) noexcept
    {
        pip3d_dark_fix(px, groups, mask, key, target);
    }

    PIP3D_FORCE_INLINE uint32_t zClear(const uint16_t *z, uint32_t groups) noexcept
    {
        return pip3d_z_clear(z, groups);
    }

    PIP3D_FORCE_INLINE uint32_t zMin8(const uint16_t *z, uint32_t rows, uint32_t strideBytes) noexcept
    {
        return pip3d_z_min8(z, rows, strideBytes);
    }
}

#endif
