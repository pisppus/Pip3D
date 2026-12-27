#pragma once

#include <cstdint>

#include "Core/Platform.hpp"

#if PIP3D_SIMD

extern "C"
{
    void pip3d_blob_levels(uint16_t *line, uint32_t blocks, const int16_t *ec, const int16_t *slope, const int16_t *tv);
    void pip3d_blend_blob(uint16_t *dst, const uint16_t *line, const uint16_t *depth, uint32_t blocks, const uint16_t *lim,
                          const uint16_t *col, const uint16_t *dv);
}

namespace pip3D::Simd
{
    PIP3D_FORCE_INLINE void blobLevels(uint16_t *__restrict__ line, uint32_t blocks, const int16_t *ec,
                                       const int16_t *slope, const int16_t *tv) noexcept
    {
        pip3d_blob_levels(line, blocks, ec, slope, tv);
    }

    PIP3D_FORCE_INLINE void blendBlob(uint16_t *__restrict__ dst, const uint16_t *__restrict__ line,
                                      const uint16_t *__restrict__ depth, uint32_t blocks,
                                      const uint16_t *lim, const uint16_t *col, const uint16_t *dv) noexcept
    {
        pip3d_blend_blob(dst, line, depth, blocks, lim, col, dv);
    }
}

#endif
