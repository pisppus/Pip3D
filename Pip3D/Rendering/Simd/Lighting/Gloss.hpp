#pragma once

#define PIP3D_GL_LOW 0
#define PIP3D_GL_HIGH 16
#define PIP3D_GL_DEPTH 32
#define PIP3D_GL_KS 48
#define PIP3D_GL_SOFT_U 64
#define PIP3D_GL_SOFT_V 80
#define PIP3D_GL_LIMIT 96
#define PIP3D_GL_INDEX 112
#define PIP3D_GL_BLEND 208
#define PIP3D_GL_U 432
#define PIP3D_GL_V 434
#define PIP3D_GL_DU 436
#define PIP3D_GL_DV 438
#define PIP3D_GL_FB 440
#define PIP3D_GL_ZB 444
#define PIP3D_GL_TEX 448

#ifndef __ASSEMBLER__

#include <cstddef>
#include <cstdint>

#include "Core/Config.hpp"
#include "Core/Platform.hpp"

namespace pip3D::Simd
{
    struct alignas(16) GlossJob
    {
        uint16_t low[8], high[8];
        uint16_t depth[8];
        int16_t ks[8];
        int16_t softU[8], softV[8];
        int16_t limit[8];
        uint16_t index[6][8];
        uint16_t blend[14][8];
        int16_t u, v, du, dv;
        uint16_t *fb;
        const uint16_t *zb, *tex;
    };

    static_assert(sizeof(void *) != 4 ||
                      (offsetof(GlossJob, high) == PIP3D_GL_HIGH && offsetof(GlossJob, depth) == PIP3D_GL_DEPTH && offsetof(GlossJob, ks) == PIP3D_GL_KS &&
                       offsetof(GlossJob, softU) == PIP3D_GL_SOFT_U && offsetof(GlossJob, softV) == PIP3D_GL_SOFT_V && offsetof(GlossJob, limit) == PIP3D_GL_LIMIT &&
                       offsetof(GlossJob, index) == PIP3D_GL_INDEX && offsetof(GlossJob, blend) == PIP3D_GL_BLEND && offsetof(GlossJob, u) == PIP3D_GL_U &&
                       offsetof(GlossJob, v) == PIP3D_GL_V && offsetof(GlossJob, du) == PIP3D_GL_DU && offsetof(GlossJob, dv) == PIP3D_GL_DV &&
                       offsetof(GlossJob, fb) == PIP3D_GL_FB && offsetof(GlossJob, zb) == PIP3D_GL_ZB && offsetof(GlossJob, tex) == PIP3D_GL_TEX),
                  "the kernel expects this layout of GlossJob");

#if PIP3D_SIMD
    extern "C" uint32_t pip3d_gloss_find(const GlossJob *job, const uint16_t *zb, uint32_t blocks);
    extern "C" void pip3d_gloss_block(const GlossJob *job);

    PIP3D_FORCE_INLINE uint32_t glossFind(const GlossJob &job, const uint16_t *zb, uint32_t blocks) noexcept { return pip3d_gloss_find(&job, zb, blocks); }
    PIP3D_FORCE_INLINE void glossBlock(const GlossJob &job) noexcept { pip3d_gloss_block(&job); }
#endif
}

#endif
