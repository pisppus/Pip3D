#pragma once

#define PIP3D_DJ_Z 0
#define PIP3D_DJ_FB 4
#define PIP3D_DJ_TEX 8
#define PIP3D_DJ_GROUPS 12
#define PIP3D_DJ_X0 16
#define PIP3D_DJ_STRENGTH 20
#define PIP3D_DJ_KEY 24
#define PIP3D_DJ_N 28
#define PIP3D_DJ_SX 32
#define PIP3D_DJ_SAR 36
#define PIP3D_DJ_ACC 48
#define PIP3D_DJ_STEP 80
#define PIP3D_DJ_V 112
#define PIP3D_DC_ONE 13
#define PIP3D_DC_K256 14
#define PIP3D_DC_LO8 22
#define PIP3D_DC_BLK 23
#define PIP3D_DC_BLK_LEN 10
#define PIP3D_DJ_DITH (PIP3D_DJ_V + 16 * (PIP3D_DC_BLK + PIP3D_DC_BLK_LEN))

#define PIP3D_DB_FB 0
#define PIP3D_DB_A 4
#define PIP3D_DB_T 8
#define PIP3D_DB_GROUPS 12
#define PIP3D_DB_V 16

#ifndef __ASSEMBLER__

#include <cstddef>
#include <cstdint>

#include "Core/Platform.hpp"

#if PIP3D_SIMD
extern "C"
{
    void pip3d_decal_mono_paint(void *job);
    void pip3d_decal_mono_shade(void *job);
    void pip3d_decal_smooth_paint(void *job);
    void pip3d_decal_smooth_shade(void *job);
    void pip3d_decal_color_tint(void *job);
    void pip3d_decal_paint(void *blend);
    void pip3d_decal_shade(void *blend);
    void pip3d_decal_tint(void *blend);
}
#endif

namespace pip3D::Simd
{
    struct DecalHit
    {
        uint16_t x, texel, a, pad;
    };

    enum DecalConst
    {
        kDcMask,
        kDcLo,
        kDcSpan1,
        kDcCc,
        kDcKx,
        kDcLaneO0,
        kDcLaneB0,
        kDcLaneO1,
        kDcLaneB1,
        kDcLaneO2,
        kDcLaneB2,
        kDcN16,
        kDcK16384,
        kDcOne,
        kDcK256,
        kDcSide,
        kDcLaneX,
        kDcXMinM1,
        kDcXMaxP1,
        kDcK8,
        kDcK15,
        kDcK16,
        kDcLo8,
        kDcBlk,
        kDcCount = kDcBlk + PIP3D_DC_BLK_LEN
    };
    static_assert(kDcOne == PIP3D_DC_ONE && kDcK256 == PIP3D_DC_K256 && kDcLo8 == PIP3D_DC_LO8 && kDcBlk == PIP3D_DC_BLK,
                  "DecalConst indices are shared with Decal.S");

    struct alignas(16) DecalJob
    {
        const uint16_t *z;
        uint16_t *fb;
        const uint16_t *tex;
        uint32_t groups;
        int32_t x0;
        uint32_t strength;
        uint32_t key;
        uint32_t n;
        uint32_t sx;
        uint32_t sar[3];
        alignas(16) int32_t acc[8];
        alignas(16) int32_t step[8];
        alignas(16) int16_t v[kDcCount][8];
        const uint16_t *dith;
        int32_t color[3];
    };

    enum DecalBlendConst
    {
        kDbC0,
        kDbC1,
        kDbC2,
        kDbDither,
        kDbM31,
        kDbM63,
        kDbLo8,
        kDbK256,
        kDbCount
    };

    struct alignas(16) DecalBlend
    {
        uint16_t *fb;
        const uint16_t *a;
        const uint16_t *t;
        uint32_t groups;
        alignas(16) int16_t v[kDbCount][8];
    };

    static_assert(sizeof(void *) != 4 || (offsetof(DecalBlend, fb) == PIP3D_DB_FB && offsetof(DecalBlend, a) == PIP3D_DB_A &&
                                          offsetof(DecalBlend, t) == PIP3D_DB_T && offsetof(DecalBlend, groups) == PIP3D_DB_GROUPS &&
                                          offsetof(DecalBlend, v) == PIP3D_DB_V),
                  "DecalBlend layout is shared with Decal.S");

    enum DecalMix
    {
        kMixPaint,
        kMixShade,
        kMixTint
    };

    template <int K>
    PIP3D_FORCE_INLINE uint16_t decalMix(uint32_t bg, uint32_t texel, uint32_t a, uint32_t d8, int32_t c0, int32_t c1, int32_t c2) noexcept
    {
        uint32_t rr, gg, bb;
        if (K == kMixShade)
        {
            const int32_t g = static_cast<int32_t>(texel & 0xFF);
            const int32_t ai = static_cast<int32_t>(a);
            const int32_t mr = 256 + ((((g * c0) >> 7) - 256) * ai >> 8);
            const int32_t mg = 256 + ((((g * c1) >> 7) - 256) * ai >> 8);
            const int32_t mb = 256 + ((((g * c2) >> 7) - 256) * ai >> 8);
            rr = ((bg >> 11) * static_cast<uint32_t>(mr) + d8) >> 8;
            gg = (((bg >> 5) & 0x3F) * static_cast<uint32_t>(mg) + d8) >> 8;
            bb = ((bg & 0x1F) * static_cast<uint32_t>(mb) + d8) >> 8;
            rr = rr > 31u ? 31u : rr;
            gg = gg > 63u ? 63u : gg;
            bb = bb > 31u ? 31u : bb;
        }
        else
        {
            uint32_t cr, cg, cb;
            if (K == kMixPaint)
            {
                const uint32_t g = texel & 0xFF;
                cr = (g * static_cast<uint32_t>(c0)) >> 16;
                cg = (g * static_cast<uint32_t>(c1)) >> 16;
                cb = (g * static_cast<uint32_t>(c2)) >> 16;
            }
            else
            {
                cr = ((texel >> 11) * static_cast<uint32_t>(c0)) >> 8;
                cg = (((texel >> 5) & 0x3F) * static_cast<uint32_t>(c1)) >> 8;
                cb = ((texel & 0x1F) * static_cast<uint32_t>(c2)) >> 8;
            }
            const uint32_t ia = 256u - a;
            rr = ((bg >> 11) * ia + cr * a + d8) >> 8;
            gg = (((bg >> 5) & 0x3F) * ia + cg * a + d8) >> 8;
            bb = ((bg & 0x1F) * ia + cb * a + d8) >> 8;
        }
        return static_cast<uint16_t>((rr << 11) | (gg << 5) | bb);
    }

    template <int K>
    inline void decalBlendRef(const DecalBlend &b) noexcept
    {
        for (uint32_t i = 0; i < b.groups * 8u; ++i)
            b.fb[i] = decalMix<K>(b.fb[i], b.t[i], b.a[i], static_cast<uint16_t>(b.v[kDbDither][i & 7]), b.v[kDbC0][0],
                                  b.v[kDbC1][0], b.v[kDbC2][0]);
    }

    template <int K>
    PIP3D_FORCE_INLINE void decalBlend(DecalBlend &b) noexcept
    {
#if PIP3D_SIMD
        if (K == kMixPaint)
            pip3d_decal_paint(&b);
        else if (K == kMixShade)
            pip3d_decal_shade(&b);
        else
            pip3d_decal_tint(&b);
#else
        decalBlendRef<K>(b);
#endif
    }

    static_assert(sizeof(void *) != 4 || (offsetof(DecalJob, z) == PIP3D_DJ_Z && offsetof(DecalJob, fb) == PIP3D_DJ_FB &&
                                          offsetof(DecalJob, tex) == PIP3D_DJ_TEX && offsetof(DecalJob, groups) == PIP3D_DJ_GROUPS &&
                                          offsetof(DecalJob, x0) == PIP3D_DJ_X0 && offsetof(DecalJob, strength) == PIP3D_DJ_STRENGTH &&
                                          offsetof(DecalJob, key) == PIP3D_DJ_KEY && offsetof(DecalJob, n) == PIP3D_DJ_N &&
                                          offsetof(DecalJob, sx) == PIP3D_DJ_SX && offsetof(DecalJob, sar) == PIP3D_DJ_SAR &&
                                          offsetof(DecalJob, acc) == PIP3D_DJ_ACC && offsetof(DecalJob, step) == PIP3D_DJ_STEP &&
                                          offsetof(DecalJob, v) == PIP3D_DJ_V && offsetof(DecalJob, dith) == PIP3D_DJ_DITH),
                  "DecalJob layout is shared with Decal.S");

    namespace detail
    {
        PIP3D_FORCE_INLINE int32_t sat16(int32_t v) noexcept { return v < -32768 ? -32768 : (v > 32767 ? 32767 : v); }
        PIP3D_FORCE_INLINE int32_t sat32(int64_t v) noexcept { return v < INT32_MIN ? INT32_MIN : (v > INT32_MAX ? INT32_MAX : static_cast<int32_t>(v)); }
    }

    enum DecalKind
    {
        kDecalMono,
        kDecalColor,
        kDecalSmooth
    };

    inline uint32_t decalGatherRef(DecalJob &j, int mode, DecalHit *out) noexcept
    {
        const bool color = mode == kDecalColor;
        using detail::sat16;
        const int16_t *v = &j.v[0][0];
        const auto lane = [&](int c, int i) -> int32_t { return v[c * 8 + i]; };
        uint32_t hits = 0;
        int32_t *acc = j.acc;
        for (uint32_t g = 0; g < j.groups; ++g)
        {
            int32_t bb[3], oo[3];
            for (int k = 0; k < 3; ++k)
            {
                bb[k] = static_cast<int16_t>(acc[k] >> 12);
                oo[k] = static_cast<int16_t>(acc[3 + k] >> 12);
            }
            for (int i = 0; i < 8; ++i)
                acc[i] = detail::sat32(static_cast<int64_t>(acc[i]) + j.step[i]);
            const int32_t xg = static_cast<int16_t>(j.x0 + static_cast<int32_t>(g) * 8);
            for (int i = 0; i < 8; ++i)
            {
                const int32_t c = j.z[g * 8 + i] & 0x7FFF;
                const int32_t u2 = sat16(c - lane(kDcLo, i));
                bool ok = u2 < lane(kDcSpan1, i) && !(u2 < 0);
                const int32_t u = sat16(c - lane(kDcCc, i));
                const int32_t xq = static_cast<int16_t>((u * lane(kDcKx, i)) >> j.sx);
                const int32_t nx = sat16(0 - xq);
                int32_t d = nx;
                for (uint32_t it = 0; it < j.n; ++it)
                {
                    const int32_t t = static_cast<int16_t>((xq * d) >> 15);
                    d = sat16(nx - t);
                }
                int32_t L[3];
                for (int k = 0; k < 3; ++k)
                {
                    const int32_t offs = sat16(oo[k] + lane(kDcLaneO0 + 2 * k, i));
                    const int32_t ex = static_cast<int16_t>((offs * d) >> j.sar[k]);
                    const int32_t b = sat16(bb[k] + lane(kDcLaneB0 + 2 * k, i));
                    L[k] = sat16(b + ex);
                }
                const int32_t n16 = lane(kDcN16, i), lim = lane(kDcK16384, i);
                int32_t lx = L[0], ly = L[1];
                if (mode == kDecalSmooth)
                {
                    lx = sat16(lx - lane(kDcK8, i));
                    ly = sat16(ly - lane(kDcK8, i));
                }
                ok = ok && !(lx < 0) && lx < n16 && !(ly < 0) && ly < n16;
                const int32_t nz = sat16(0 - L[2]);
                const int32_t az = L[2] > nz ? L[2] : nz;
                ok = ok && az < lim;
                const int32_t f0 = static_cast<int16_t>(sat16(lim - az) >> 2);
                const int32_t f8 = f0 < lane(kDcK256, i) ? f0 : lane(kDcK256, i);
                const int32_t ty = static_cast<int16_t>(ly >> 4);
                const int32_t ty2 = static_cast<int16_t>(ty * lane(kDcSide, i));
                const int32_t tx = static_cast<int16_t>(lx >> 4);
                const int32_t xl = sat16(xg + lane(kDcLaneX, i));
                ok = ok && static_cast<int16_t>(j.step[6]) < xl && xl < static_cast<int16_t>(j.step[7]);
                const uint32_t idx = ok ? static_cast<uint16_t>(sat16(ty2 + tx)) : 0u;
                uint32_t texel = j.tex[idx];
                uint32_t a;
                if (mode == kDecalSmooth)
                {
                    const uint32_t side = static_cast<uint16_t>(lane(kDcSide, i));
                    const uint32_t t[4] = {texel, j.tex[idx + 1], j.tex[idx + side], j.tex[idx + side + 1]};
                    const uint32_t fx = static_cast<uint32_t>(lx) & 15u, fy = static_cast<uint32_t>(ly) & 15u;
                    uint32_t res[2];
                    for (int ch = 0; ch < 2; ++ch)
                    {
                        uint32_t x[4];
                        for (int q = 0; q < 4; ++q)
                            x[q] = ch == 0 ? (t[q] >> 8) : (t[q] & 0xFFu);
                        const uint32_t top = (x[0] * (16 - fx) + x[1] * fx) & 0xFFFFu, bot = (x[2] * (16 - fx) + x[3] * fx) & 0xFFFFu;
                        const uint32_t p0 = ((top * (16 - fy)) & 0xFFFFu) >> 4, p1 = ((bot * fy) & 0xFFFFu) >> 4;
                        res[ch] = (p0 + p1) >> 4;
                    }
                    uint32_t sa = ((res[0] * j.strength) & 0xFFFFu) >> 8;
                    sa = ((sa * static_cast<uint16_t>(f8)) & 0xFFFFu) >> 8;
                    if (!ok || !sa)
                        continue;
                    DecalHit &h = out[hits++];
                    h.x = static_cast<uint16_t>(j.x0 + static_cast<int32_t>(g) * 8 + i);
                    h.texel = static_cast<uint16_t>(res[1]);
                    h.a = static_cast<uint16_t>(sa);
                    continue;
                }
                if (color)
                {
                    if (texel == j.key)
                        continue;
                    a = j.strength;
                }
                else
                {
                    a = texel >> 8;
                    if (!a)
                        continue;
                    a = (a * j.strength) >> 8;
                }
                a = (a * static_cast<uint32_t>(f8)) >> 8;
                if (!a)
                    continue;
                DecalHit &h = out[hits++];
                h.x = static_cast<uint16_t>(j.x0 + static_cast<int32_t>(g) * 8 + i);
                h.texel = static_cast<uint16_t>(texel);
                h.a = static_cast<uint16_t>(a);
            }
        }
        return hits;
    }

    PIP3D_FORCE_INLINE uint32_t decalCover(uint32_t hit) noexcept { return hit >= 255u ? 256u : hit + (hit >> 7); }

    template <int K>
    inline void decalDrawRef(DecalJob &j, int mode) noexcept
    {
        DecalJob g = j;
        DecalHit hits[8];
        g.groups = 1;
        for (uint32_t k = 0; k < j.groups; ++k)
        {
            const uint32_t n = decalGatherRef(g, mode, hits);
            for (uint32_t i = 0; i < n; ++i)
            {
                const uint32_t lane = static_cast<uint32_t>(hits[i].x - g.x0);
                g.fb[lane] = decalMix<K>(g.fb[lane], hits[i].texel, decalCover(hits[i].a), g.dith[lane], g.color[0], g.color[1], g.color[2]);
            }
            g.z += 8;
            g.fb += 8;
            g.x0 += 8;
        }
        for (int i = 0; i < 8; ++i)
            j.acc[i] = g.acc[i];
    }

    inline void decalBlock(DecalJob &j, int mode, int K, int32_t c0, int32_t c1, int32_t c2) noexcept
    {
        j.color[0] = c0;
        j.color[1] = c1;
        j.color[2] = c2;
        int16_t seq[PIP3D_DC_BLK_LEN];
        int n = 0;
        seq[n++] = 1;
        if (mode == kDecalColor)
            seq[n++] = 256;
        static constexpr int16_t kPaint[] = {256, 255, -1, 31, -2, 63, -3, 31};
        static constexpr int16_t kShade[] = {255, 256, -1, 31, -2, 63, -3, 31};
        static constexpr int16_t kTint[] = {256, 31, -1, 63, -2, 31, -3};
        const int16_t *b = K == kMixPaint ? kPaint : (K == kMixShade ? kShade : kTint);
        const int len = K == kMixTint ? 7 : 8;
        for (int k = 0; k < len; ++k)
            seq[n++] = b[k] == -1 ? static_cast<int16_t>(c0) : (b[k] == -2 ? static_cast<int16_t>(c1) : (b[k] == -3 ? static_cast<int16_t>(c2) : b[k]));
        for (int k = 0; k < n; ++k)
            for (int i = 0; i < 8; ++i)
                j.v[kDcBlk + k][i] = seq[k];
    }

    template <int K>
    PIP3D_FORCE_INLINE void decalDraw(DecalJob &j, int mode) noexcept
    {
#if PIP3D_SIMD
        if (mode == kDecalColor)
            pip3d_decal_color_tint(&j);
        else if (mode == kDecalSmooth)
            K == kMixShade ? pip3d_decal_smooth_shade(&j) : pip3d_decal_smooth_paint(&j);
        else
            K == kMixShade ? pip3d_decal_mono_shade(&j) : pip3d_decal_mono_paint(&j);
#else
        decalDrawRef<K>(j, mode);
#endif
    }
}

#endif
