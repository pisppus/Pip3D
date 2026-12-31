#pragma once

#define PIP3D_GL_DEPTH 64
#define PIP3D_GL_KS 80
#define PIP3D_GL_ONES 96
#define PIP3D_GL_LIMIT 112
#define PIP3D_GL_INDEX 128
#define PIP3D_GL_DITHER 208
#define PIP3D_GL_U 256
#define PIP3D_GL_V 258
#define PIP3D_GL_DU 260
#define PIP3D_GL_DV 262
#define PIP3D_GL_WEIGHT 264
#define PIP3D_GL_DW 266
#define PIP3D_GL_FB 268
#define PIP3D_GL_ZB 272
#define PIP3D_GL_TEX 276
#define PIP3D_GL_CURVE 280
#define PIP3D_GM_FB 0
#define PIP3D_GM_ZB 4
#define PIP3D_GM_PLAN 8
#define PIP3D_GM_RAMP 12

#ifndef __ASSEMBLER__

#include <cstddef>
#include <cstdint>

#include "Core/Config.hpp"
#include "Core/Platform.hpp"

namespace pip3D::Simd
{
    struct alignas(16) GlossJob
    {
        uint16_t bounds[2][2][8];
        uint16_t depth[8];
        int16_t ks[8];
        uint16_t ones[8];
        uint16_t limit[8];
        uint16_t index[5][8];
        uint16_t dither[8], redBlue[8], green[8];
        int16_t u, v, du, dv;
        uint16_t weight;
        int16_t dw;
        uint16_t *fb;
        const uint16_t *zb, *tex;
        int16_t ddu, ddv;
    };

    struct GlossMatte
    {
        uint16_t *fb;
        const uint16_t *zb;
        const GlossJob *plan;
        int16_t ramp[4][2];
    };

    static_assert(sizeof(void *) != 4 || offsetof(GlossMatte, ramp) == PIP3D_GM_RAMP);
    static_assert(sizeof(void *) != 4 || sizeof(GlossJob) == 288);

    static_assert(sizeof(void *) != 4 ||
                      (offsetof(GlossJob, depth) == PIP3D_GL_DEPTH && offsetof(GlossJob, ks) == PIP3D_GL_KS &&
                       offsetof(GlossJob, limit) == PIP3D_GL_LIMIT &&
                       offsetof(GlossJob, index) == PIP3D_GL_INDEX && offsetof(GlossJob, dither) == PIP3D_GL_DITHER &&
                       offsetof(GlossJob, ones) == PIP3D_GL_ONES && offsetof(GlossJob, u) == PIP3D_GL_U &&
                       offsetof(GlossJob, v) == PIP3D_GL_V && offsetof(GlossJob, du) == PIP3D_GL_DU && offsetof(GlossJob, dv) == PIP3D_GL_DV &&
                       offsetof(GlossJob, weight) == PIP3D_GL_WEIGHT && offsetof(GlossJob, dw) == PIP3D_GL_DW &&
                       offsetof(GlossJob, fb) == PIP3D_GL_FB && offsetof(GlossJob, zb) == PIP3D_GL_ZB && offsetof(GlossJob, tex) == PIP3D_GL_TEX &&
                       offsetof(GlossJob, ddu) == PIP3D_GL_CURVE),
                  "the kernel expects this layout of GlossJob");

#if PIP3D_SIMD
    extern "C" uint32_t pip3d_gloss_find(const GlossJob *job, const uint16_t *zb, uint32_t blocks);
    extern "C" int pip3d_gloss_roll(GlossJob *job, const uint16_t *zb, int code, int step, int shift);
    extern "C" void pip3d_gloss_block(const GlossJob *job, int groups);
    extern "C" void pip3d_gloss_matte(const GlossMatte *job, int groups);

    PIP3D_FORCE_INLINE uint32_t glossFind(const GlossJob &job, const uint16_t *zb, uint32_t blocks) noexcept { return pip3d_gloss_find(&job, zb, blocks); }
    PIP3D_FORCE_INLINE int glossRoll(GlossJob &job, const uint16_t *zb, int code, int step, int shift) noexcept { return pip3d_gloss_roll(&job, zb, code, step, shift); }
    PIP3D_FORCE_INLINE void glossBlock(const GlossJob &job, int groups = 2) noexcept { pip3d_gloss_block(&job, groups); }
    PIP3D_FORCE_INLINE void glossMatte(const GlossMatte &job, int groups) noexcept { pip3d_gloss_matte(&job, groups); }
#endif
}

#endif
