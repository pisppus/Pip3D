#pragma once

#include <cstdint>

#include "Core/Platform.hpp"

#if PIP3D_SIMD

extern "C"
{
    uint32_t pip3d_bloom_bright(const uint16_t *px, uint32_t blocks, uint32_t stride, const uint16_t *kv, uint32_t *out);
    void pip3d_bloom_lerp(int16_t *v, const int16_t *a, const int16_t *b, const int16_t *c, uint32_t vecs, uint32_t chan,
                          uint32_t vstep, const uint16_t *w);
    void pip3d_bloom_add(uint16_t *px, uint32_t blocks, const int16_t *vR, const int16_t *vG, const int16_t *vB,
                         const uint16_t *k, const uint16_t *dR, const uint16_t *dG, const uint16_t *dB);
    void pip3d_bloom_tri(uint32_t *dst, const uint32_t *a, const uint32_t *b, const uint32_t *c, uint32_t steps,
                         const uint32_t *k);
    void pip3d_bloom_zip(uint32_t *dst, const uint32_t *a, const uint32_t *b, uint32_t steps);
    void pip3d_bloom_span(const int16_t *r, const int16_t *g, const int16_t *b, uint32_t groups, uint8_t *flags);
    void pip3d_bloom_nodes(int16_t *dR, int16_t *dG, int16_t *dB, const uint32_t *src, uint32_t groups, const int16_t *p,
                           const uint16_t *m);
    void pip3d_bloom_white(int16_t *r, int16_t *g, int16_t *b, uint32_t groups, const int16_t *k);
}

namespace pip3D::Simd
{
    PIP3D_FORCE_INLINE uint32_t bloomBright(const uint16_t *__restrict__ px, uint32_t blocks, uint32_t stride,
                                            const uint16_t *__restrict__ kv, uint32_t *__restrict__ out) noexcept
    {
        return pip3d_bloom_bright(px, blocks, stride, kv, out);
    }

    PIP3D_FORCE_INLINE void bloomLerp(int16_t *__restrict__ v, const int16_t *__restrict__ a, const int16_t *__restrict__ b,
                                      const int16_t *__restrict__ c, uint32_t vecs, uint32_t chan, uint32_t vstep,
                                      const uint16_t *__restrict__ w) noexcept
    {
        pip3d_bloom_lerp(v, a, b, c, vecs, chan, vstep, w);
    }

    PIP3D_FORCE_INLINE void bloomAdd(uint16_t *__restrict__ px, uint32_t blocks, const int16_t *__restrict__ vR,
                                     const int16_t *__restrict__ vG, const int16_t *__restrict__ vB,
                                     const uint16_t *__restrict__ k, const uint16_t *__restrict__ dR,
                                     const uint16_t *__restrict__ dG, const uint16_t *__restrict__ dB) noexcept
    {
        pip3d_bloom_add(px, blocks, vR, vG, vB, k, dR, dG, dB);
    }

    PIP3D_FORCE_INLINE void bloomTri(uint32_t *dst, const uint32_t *a, const uint32_t *b, const uint32_t *c, uint32_t steps,
                                     const uint32_t *__restrict__ k) noexcept
    {
        pip3d_bloom_tri(dst, a, b, c, steps, k);
    }

    PIP3D_FORCE_INLINE void bloomZip(uint32_t *dst, const uint32_t *a, const uint32_t *b, uint32_t steps) noexcept
    {
        pip3d_bloom_zip(dst, a, b, steps);
    }

    PIP3D_FORCE_INLINE void bloomSpan(const int16_t *__restrict__ r, const int16_t *__restrict__ g,
                                      const int16_t *__restrict__ b, uint32_t groups, uint8_t *__restrict__ flags) noexcept
    {
        pip3d_bloom_span(r, g, b, groups, flags);
    }

    PIP3D_FORCE_INLINE void bloomNodes(int16_t *__restrict__ dR, int16_t *__restrict__ dG, int16_t *__restrict__ dB,
                                       const uint32_t *__restrict__ src, uint32_t groups, const int16_t *__restrict__ p,
                                       const uint16_t *__restrict__ m) noexcept
    {
        pip3d_bloom_nodes(dR, dG, dB, src, groups, p, m);
    }

    PIP3D_FORCE_INLINE void bloomWhite(int16_t *__restrict__ r, int16_t *__restrict__ g, int16_t *__restrict__ b,
                                       uint32_t groups, const int16_t *__restrict__ k) noexcept
    {
        pip3d_bloom_white(r, g, b, groups, k);
    }
}

#endif
