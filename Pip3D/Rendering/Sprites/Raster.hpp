#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <type_traits>

#include "Core/Platform.hpp"
#include "Math/Dither.hpp"
#include "Core/Display.hpp"
#include "Math/FastMath.hpp"
#include "Math/Color.hpp"
#include "Rendering/Simd/Rasterizer/Sprite.hpp"
#include "Rendering/Buffers/ZBuffer.hpp"
#include "Rendering/Lighting/Fog.hpp"
#include "Resources/Texture.hpp"

namespace pip3D
{
    enum Blend : uint8_t
    {
        Opaque,
        Cutout,
        Alpha,
        Additive,
    };

    namespace Rasterizer
    {
        struct SpriteVertex
        {
            float x, y, z;
            float w;
            float u, v;
        };

        struct SpritePaint
        {
            Blend blend = Blend::Opaque;
            uint8_t alpha = 255;
            uint16_t key = 0;
            uint16_t r = 256, g = 256, b = 256;
        };

        namespace detail::sprite
        {
            struct Pen
            {
                Blend blend;
                const uint16_t *tex;
                uint32_t maskU, maskV;
                uint32_t shiftU;
                uint32_t key;
                uint32_t a8;
                uint32_t tr, tg, tb;
                int32_t stride;
                int32_t bandTop;
                bool tinted;
                FogMix fog;
                uint16_t tintLanes[6];
            };

            struct RectJob
            {
                int32_t x0, x1, y0, y1;
                uint32_t d;
                int32_t u0, du, v0, dv;
            };

            struct TriJob;
            using SpanFn = void (*)(const Pen &, const TriJob &, uint16_t *, uint16_t *, int, int, int, int, int);

            struct TriJob
            {
                SpanFn scalar;
                int32_t minX, width, height;
                float x2, y2;
                float z2, dzDx, dzDy;
                float zGain, zBias;
                float q2, dqDx, dqDy;
                float uoz2, duozDx, duozDy;
                float voz2, dvozDx, dvozDy;
                int32_t zStep;
                float invQ;
            };

            inline constexpr int kShortSpan = 32;
            inline constexpr int kTinySpan = 8;

            inline constexpr float kInvN[9] = {0.0f, 1.0f, 0.5f, 1.0f / 3, 0.25f, 0.2f, 1.0f / 6, 1.0f / 7, 0.125f};

            PIP3D_FORCE_INLINE uint32_t tintTexel(const Pen &p, uint32_t c, uint32_t d8) noexcept
            {
                const uint32_t r = (((c >> 11) * p.tr + d8) >> 8) << 11;
                const uint32_t g = ((((c >> 5) & 0x3F) * p.tg + d8) >> 8) << 5;
                const uint32_t b = ((c & 0x1F) * p.tb + d8) >> 8;
                return r | g | b;
            }

            template <Blend B, bool PLAIN>
            PIP3D_FORCE_INLINE void put(const Pen &p, uint32_t texel, uint32_t d,
                                        uint16_t *zb, uint16_t *fb, const uint16_t *dr, int x) noexcept
            {
                if (B == Blend::Cutout && texel == p.key)
                    return;
                if (B == Blend::Additive && texel == 0)
                    return;
                if (d <= static_cast<uint32_t>(*zb & kZDepthMask))
                    return;

                uint32_t c = texel;
                const uint32_t d8 = dr[x & 3];
                if (!PLAIN)
                {
                    if (p.tinted)
                        c = tintTexel(p, c, d8);
                    if (p.fog.on)
                    {
                        const uint32_t f8 = p.fog.level8(fogDepthOfCode(d));
                        c = (B == Blend::Additive) ? p.fog.fade8(c, f8, d8) : p.fog.blend8(c, f8, d8);
                    }
                }

                if (B == Blend::Alpha)
                {
                    const uint32_t bg = *fb, ia = 256u - p.a8;
                    const uint32_t r = (((bg >> 11) * ia + (c >> 11) * p.a8 + d8) >> 8) << 11;
                    const uint32_t g = (((((bg >> 5) & 0x3F) * ia + ((c >> 5) & 0x3F) * p.a8 + d8) >> 8)) << 5;
                    const uint32_t b = ((bg & 0x1F) * ia + (c & 0x1F) * p.a8 + d8) >> 8;
                    *fb = static_cast<uint16_t>(r | g | b);
                }
                else if (B == Blend::Additive)
                {
                    const uint32_t bg = *fb;
                    const uint32_t r = std::min<uint32_t>((bg >> 11) + (((c >> 11) * p.a8 + d8) >> 8), 31u);
                    const uint32_t g = std::min<uint32_t>(((bg >> 5) & 0x3F) + ((((c >> 5) & 0x3F) * p.a8 + d8) >> 8), 63u);
                    const uint32_t b = std::min<uint32_t>((bg & 0x1F) + (((c & 0x1F) * p.a8 + d8) >> 8), 31u);
                    *fb = static_cast<uint16_t>((r << 11) | (g << 5) | b);
                }
                else
                {
                    *fb = static_cast<uint16_t>(c);
                    *zb = static_cast<uint16_t>(d);
                }
            }

            PIP3D_FORCE_INLINE void putRt(const Pen &p, uint32_t texel, uint32_t d,
                                          uint16_t *zb, uint16_t *fb, const uint16_t *dr, int x) noexcept
            {
                switch (p.blend)
                {
                case Blend::Cutout:
                    put<Blend::Cutout, false>(p, texel, d, zb, fb, dr, x);
                    break;
                case Blend::Alpha:
                    put<Blend::Alpha, false>(p, texel, d, zb, fb, dr, x);
                    break;
                case Blend::Additive:
                    put<Blend::Additive, false>(p, texel, d, zb, fb, dr, x);
                    break;
                default:
                    put<Blend::Opaque, false>(p, texel, d, zb, fb, dr, x);
                    break;
                }
            }

            inline PIP3D_NOINLINE void rectRows(const Pen &penIn, const RectJob &j,
                                                uint16_t *__restrict__ fbBase, uint16_t *__restrict__ zbBase) noexcept
            {
                const Pen p = penIn;
                const uint16_t *__restrict__ tex = p.tex;
                const uint32_t maskU = p.maskU, maskV = p.maskV, shiftU = p.shiftU;
                const int count = j.x1 - j.x0 + 1;
                const uint32_t d = j.d;
                int32_t v = j.v0;
                for (int y = j.y0; y <= j.y1; ++y, v += j.dv)
                {
                    const uint16_t *__restrict__ row = tex + ((static_cast<uint32_t>(v >> 16) & maskV) << shiftU);
                    const size_t at = static_cast<size_t>(y) * p.stride + j.x0;
                    uint16_t *__restrict__ fb = fbBase + at;
                    uint16_t *__restrict__ zb = zbBase + at;
                    const uint16_t *dr = ditherRow8(p.bandTop + y);
                    int32_t u = j.u0;
                    for (int i = 0; i < count; ++i, u += j.du)
                        putRt(p, row[static_cast<uint32_t>(u >> 16) & maskU], d, zb + i, fb + i, dr, j.x0 + i);
                }
            }

            struct PerspRow
            {
                float q, uoz, voz;
            };

            PIP3D_FORCE_INLINE PerspRow perspRow(const TriJob &t, float dyF) noexcept
            {
                const float px = 0.5f - t.x2;
                return {t.q2 + dyF * t.dqDy + px * t.dqDx, t.uoz2 + dyF * t.duozDy + px * t.duozDx,
                        t.voz2 + dyF * t.dvozDy + px * t.dvozDx};
            }

            PIP3D_FORCE_INLINE void perspAt(const PerspRow &r, const TriJob &t, int x, float &u, float &v) noexcept
            {
                const float fx = static_cast<float>(x);
                float q = r.q + t.dqDx * fx;
                if (q < 1e-6f)
                    q = 1e-6f;
                const float inv = fastReciprocal(q);
                u = (r.uoz + t.duozDx * fx) * inv;
                v = (r.voz + t.dvozDx * fx) * inv;
            }

            template <Blend B, bool PLAIN, bool PERSP>
            PIP3D_NOINLINE void triSpan(const Pen &p, const TriJob &t,
                                        uint16_t *__restrict__ fbBase, uint16_t *__restrict__ zbBase,
                                        int y, int xs, int xe, int from, int to) noexcept
            {
                const float dyF = (static_cast<float>(y) + 0.5f) - t.y2;
                const float px0 = (static_cast<float>(from) + 0.5f) - t.x2;
                const size_t at = static_cast<size_t>(y) * p.stride + xs;
                uint16_t *__restrict__ fb = fbBase + at;
                uint16_t *__restrict__ zb = zbBase + at;
                const uint16_t *__restrict__ tex = p.tex;
                const uint32_t maskU = p.maskU, maskV = p.maskV, shiftU = p.shiftU;
                const uint16_t *dr = ditherRow8(p.bandTop + y);
                int32_t zv = static_cast<int32_t>((t.z2 + dyF * t.dzDy + px0 * t.dzDx) * t.zGain + t.zBias) +
                             t.zStep * (xs - from);
                int x = xs;

                if constexpr (!PERSP)
                {
                    const float s = 65536.0f * t.invQ;
                    const int32_t du = static_cast<int32_t>(t.duozDx * s);
                    const int32_t dv = static_cast<int32_t>(t.dvozDx * s);
                    int32_t u = static_cast<int32_t>((t.uoz2 + dyF * t.duozDy + px0 * t.duozDx) * s) + du * (xs - from);
                    int32_t v = static_cast<int32_t>((t.voz2 + dyF * t.dvozDy + px0 * t.dvozDx) * s) + dv * (xs - from);
                    for (; x <= xe; ++x, ++fb, ++zb, u += du, v += dv, zv += t.zStep)
                    {
                        const uint32_t texel = tex[((static_cast<uint32_t>(v >> 16) & maskV) << shiftU) |
                                                   (static_cast<uint32_t>(u >> 16) & maskU)];
                        put<B, PLAIN>(p, texel, (static_cast<uint32_t>(zv >> kZDepthShift) & kZDepthMask), zb, fb, dr, x);
                    }
                }
                else
                {
                    const PerspRow r = perspRow(t, dyF);
                    int a = std::max(xs & ~7, from);
                    float ua, va;
                    perspAt(r, t, a, ua, va);
                    while (x <= xe)
                    {
                        const int b = std::min((a & ~7) + 8, to + 1);
                        float ub, vb;
                        perspAt(r, t, b, ub, vb);
                        const float k = 65536.0f * kInvN[b - a];
                        const int32_t du = static_cast<int32_t>((ub - ua) * k);
                        const int32_t dv = static_cast<int32_t>((vb - va) * k);
                        int32_t u = static_cast<int32_t>(ua * 65536.0f) + du * (x - a);
                        int32_t v = static_cast<int32_t>(va * 65536.0f) + dv * (x - a);
                        ua = ub;
                        va = vb;
                        a = b;
                        for (const int end = std::min(b - 1, xe); x <= end; ++x, ++fb, ++zb, u += du, v += dv, zv += t.zStep)
                        {
                            const uint32_t texel = tex[((static_cast<uint32_t>(v >> 16) & maskV) << shiftU) |
                                                       (static_cast<uint32_t>(u >> 16) & maskU)];
                            put<B, PLAIN>(p, texel, (static_cast<uint32_t>(zv >> kZDepthShift) & kZDepthMask), zb, fb, dr, x);
                        }
                    }
                }
            }

            PIP3D_FORCE_INLINE int spanLimit(const Pen &p) noexcept
            {
                return p.tinted || p.fog.on || p.blend == Blend::Alpha || p.blend == Blend::Additive ? kTinySpan : kShortSpan;
            }

            template <bool PERSP>
            inline SpanFn scalarSpan(const Pen &p) noexcept
            {
                const bool plain = !p.tinted && !p.fog.on;
                switch (p.blend)
                {
                case Blend::Cutout:
                    return plain ? &triSpan<Blend::Cutout, true, PERSP> : &triSpan<Blend::Cutout, false, PERSP>;
                case Blend::Alpha:
                    return plain ? &triSpan<Blend::Alpha, true, PERSP> : &triSpan<Blend::Alpha, false, PERSP>;
                case Blend::Additive:
                    return plain ? &triSpan<Blend::Additive, true, PERSP> : &triSpan<Blend::Additive, false, PERSP>;
                default:
                    return plain ? &triSpan<Blend::Opaque, true, PERSP> : &triSpan<Blend::Opaque, false, PERSP>;
                }
            }

#if PIP3D_SIMD
            inline constexpr int kChunk = 128;
            inline constexpr int kLine = kChunk + 8;

            template <uint16_t Value>
            struct alignas(16) FlatLine
            {
                uint16_t v[kLine];
                constexpr FlatLine() : v()
                {
                    for (int i = 0; i < kLine; ++i)
                        v[i] = Value;
                }
            };
            inline constexpr FlatLine<0> kNoDepth{};
            inline constexpr FlatLine<0x7FFF> kInFront{};

            inline PIP3D_NOINLINE void shade(const Pen &p, uint16_t *line, const uint16_t *zl, int first, int last,
                                             const uint16_t *dr, int bx0) noexcept
            {
                const Blend B = p.blend;
                for (int i = first; i <= last; ++i)
                {
                    uint32_t c = line[i];
                    if (B == Blend::Cutout && c == p.key)
                        continue;
                    if (B == Blend::Additive && c == 0)
                        continue;
                    const uint32_t d8 = dr[(bx0 + i) & 3];
                    if (p.tinted)
                        c = tintTexel(p, c, d8);
                    if (p.fog.on)
                    {
                        const uint32_t f8 = p.fog.level8(fogDepthOfCode(zl[i]));
                        c = (B == Blend::Additive) ? p.fog.fade8(c, f8, d8) : p.fog.blend8(c, f8, d8);
                    }
                    if (B == Blend::Cutout && c == p.key)
                        c ^= 1u;
                    line[i] = static_cast<uint16_t>(c);
                }
            }

            PIP3D_FORCE_INLINE void compose(const Pen &p, Blend blend, uint16_t *fb, uint16_t *zb, const uint16_t *line,
                                            const uint16_t *zl, uint32_t blocks, int screenRow) noexcept
            {
                switch (blend)
                {
                case Blend::Cutout:
                    Simd::spriteStoreKey(fb, zb, line, zl, blocks, static_cast<uint16_t>(p.key));
                    break;
                case Blend::Alpha:
                    Simd::spriteAlpha(fb, zb, line, zl, blocks, p.a8, Simd::spriteDither(screenRow));
                    break;
                case Blend::Additive:
                    Simd::spriteAdd(fb, zb, line, zl, blocks, p.a8, Simd::spriteDither(screenRow));
                    break;
                default:
                    Simd::spriteStore(fb, zb, line, zl, blocks);
                    break;
                }
            }

            template <bool Extra>
            PIP3D_NOINLINE void rectChunk(const Pen &p, const RectJob &j, uint16_t *fbBase, uint16_t *zbBase) noexcept
            {
                const int bx0 = j.x0 & ~7;
                const int blocks = (((j.x1 + 8) & ~7) - bx0) >> 3;
                const int lead = j.x0 - bx0;
                const int n = j.x1 - j.x0 + 1;
                const int total = blocks << 3;
                alignas(16) uint16_t zl[kLine];
                alignas(16) uint16_t line[kLine];
                uint16_t offs[kLine];

                Simd::fill16(zl, static_cast<uint32_t>(blocks), static_cast<uint16_t>(j.d));
                for (int k = 0; k < lead; ++k)
                    zl[k] = 0;
                for (int k = lead + n; k < total; ++k)
                    zl[k] = 0;

                const uint32_t maskU = p.maskU, maskV = p.maskV, shiftU = p.shiftU;
                int32_t u = j.u0;
                for (int i = 0; i < n; ++i, u += j.du)
                    offs[i] = static_cast<uint16_t>((static_cast<uint32_t>(u >> 16) & maskU) << 1);

                constexpr int kExtra = Extra ? kLine : 1;
                alignas(16) uint16_t haze[kExtra];
                alignas(16) uint16_t cut[kExtra];
                const bool fogged = Extra && p.fog.on;
                const bool keyed = Extra && p.blend == Blend::Cutout;
                uint32_t f8 = 0;
                if constexpr (Extra)
                    if (fogged)
                    {
                        f8 = p.fog.level8(fogDepthOfCode(j.d));
                        Simd::fill16(haze, static_cast<uint32_t>(blocks),
                                     p.blend == Blend::Additive ? 0 : static_cast<uint16_t>(p.fog.color));
                    }
                const uint16_t *depth = zl;
                if constexpr (Extra)
                    if (keyed)
                        depth = cut;
                const Blend blend = keyed ? Blend::Opaque : p.blend;

                const bool rowDep = fogged || p.tinted;
                uint32_t last = ~0u;
                int32_t v = j.v0;
                for (int y = j.y0; y <= j.y1; ++y, v += j.dv)
                {
                    const uint32_t vi = static_cast<uint32_t>(v >> 16) & maskV;
                    const int sy = p.bandTop + y;
                    if (vi != last || rowDep)
                    {
                        last = vi;
                        const uint8_t *src = reinterpret_cast<const uint8_t *>(p.tex + (vi << shiftU));
                        uint16_t *dst = line + lead;
#pragma GCC unroll 4
                        for (int i = 0; i < n; ++i)
                            dst[i] = *reinterpret_cast<const uint16_t *>(src + offs[i]);
                        if constexpr (Extra)
                            if (keyed)
                                Simd::spriteKeyMask(cut, zl, line, static_cast<uint32_t>(blocks), static_cast<uint16_t>(p.key));
                        if (p.tinted)
                            Simd::spriteTint(line, static_cast<uint32_t>(blocks), p.tintLanes, Simd::spriteDither(sy));
                        if constexpr (Extra)
                            if (fogged)
                                Simd::spriteAlpha(line, kNoDepth.v, haze, kInFront.v, static_cast<uint32_t>(blocks), f8,
                                                  Simd::spriteDither(sy));
                    }
                    const size_t at = static_cast<size_t>(y) * p.stride + bx0;
                    compose(p, blend, fbBase + at, zbBase + at, line, depth, static_cast<uint32_t>(blocks), sy);
                }
            }

            inline void rectBlocks(const Pen &p, const RectJob &j, uint16_t *fbBase, uint16_t *zbBase) noexcept
            {
                const auto chunk = p.fog.on || (p.tinted && p.blend == Blend::Cutout) ? &rectChunk<true> : &rectChunk<false>;
                if (j.x1 - j.x0 < kChunk - 8)
                {
                    chunk(p, j, fbBase, zbBase);
                    return;
                }
                RectJob c = j;
                for (int x = j.x0; x <= j.x1;)
                {
                    c.x0 = x;
                    c.x1 = std::min<int>(j.x1, (x & ~7) + kChunk - 1);
                    c.u0 = static_cast<int32_t>(static_cast<uint32_t>(j.u0) +
                                                static_cast<uint32_t>(x - j.x0) * static_cast<uint32_t>(j.du));
                    chunk(p, c, fbBase, zbBase);
                    x = c.x1 + 1;
                }
            }

            template <bool PERSP>
            PIP3D_NOINLINE void triChunk(const Pen &p, const TriJob &t, uint16_t *fbBase, uint16_t *zbBase,
                                         int y, int xs, int xe, int from, int to) noexcept
            {
                const int bx0 = xs & ~7;
                const int blocks = (((xe + 8) & ~7) - bx0) >> 3;
                const int lead = xs - bx0;
                const int total = blocks << 3;
                alignas(16) uint16_t zl[kLine];
                alignas(16) uint16_t line[kLine];
                for (int k = 0; k < lead; ++k)
                    zl[k] = 0;
                for (int k = lead + (xe - xs + 1); k < total; ++k)
                    zl[k] = 0;

                const float dyF = (static_cast<float>(y) + 0.5f) - t.y2;
                const float px0 = (static_cast<float>(from) + 0.5f) - t.x2;
                const uint16_t *__restrict__ tex = p.tex;
                const uint32_t shiftU = p.shiftU;

                const uint32_t maskUh = p.maskU << 16, maskVh = (p.maskV << shiftU) << 16;
                int32_t zv = static_cast<int32_t>((t.z2 + dyF * t.dzDy + px0 * t.dzDx) * t.zGain + t.zBias) +
                             t.zStep * (xs - from);
                const int count = xe - xs + 1;
                uint16_t *__restrict__ ln = line + lead;
                uint16_t *__restrict__ zp = zl + lead;

                if constexpr (!PERSP)
                {
                    const float s = 65536.0f * t.invQ;
                    const uint32_t du = static_cast<uint32_t>(static_cast<int32_t>(t.duozDx * s));
                    const uint32_t dvs = static_cast<uint32_t>(static_cast<int32_t>(t.dvozDx * s)) << shiftU;
                    uint32_t u = static_cast<uint32_t>(static_cast<int32_t>((t.uoz2 + dyF * t.duozDy + px0 * t.duozDx) * s)) +
                                 du * static_cast<uint32_t>(xs - from);
                    uint32_t vs = (static_cast<uint32_t>(static_cast<int32_t>((t.voz2 + dyF * t.dvozDy + px0 * t.dvozDx) * s)) << shiftU) +
                                  dvs * static_cast<uint32_t>(xs - from);
#pragma GCC unroll 4
                    for (int i = 0; i < count; ++i, u += du, vs += dvs, zv += t.zStep)
                    {
                        ln[i] = tex[((u & maskUh) | (vs & maskVh)) >> 16];
                        zp[i] = static_cast<uint16_t>((static_cast<uint32_t>(zv) >> kZDepthShift) & kZDepthMask);
                    }
                }
                else
                {
                    const PerspRow r = perspRow(t, dyF);
                    int a = std::max(xs & ~7, from);
                    float ua, va;
                    perspAt(r, t, a, ua, va);
                    for (int x = xs; x <= xe;)
                    {
                        const int b = std::min((a & ~7) + 8, to + 1);
                        float ub, vb;
                        perspAt(r, t, b, ub, vb);
                        const float k = 65536.0f * kInvN[b - a];
                        const uint32_t du = static_cast<uint32_t>(static_cast<int32_t>((ub - ua) * k));
                        const uint32_t dvs = static_cast<uint32_t>(static_cast<int32_t>((vb - va) * k)) << shiftU;
                        uint32_t u = static_cast<uint32_t>(static_cast<int32_t>(ua * 65536.0f)) + du * static_cast<uint32_t>(x - a);
                        uint32_t vs = (static_cast<uint32_t>(static_cast<int32_t>(va * 65536.0f)) << shiftU) +
                                      dvs * static_cast<uint32_t>(x - a);
                        ua = ub;
                        va = vb;
                        a = b;
                        const int n = std::min(b - 1, xe) - x + 1;
                        uint16_t *l8 = ln + (x - xs);
                        uint16_t *z8 = zp + (x - xs);
#pragma GCC unroll 8
                        for (int i = 0; i < n; ++i, u += du, vs += dvs, zv += t.zStep)
                        {
                            l8[i] = tex[((u & maskUh) | (vs & maskVh)) >> 16];
                            z8[i] = static_cast<uint16_t>((static_cast<uint32_t>(zv) >> kZDepthShift) & kZDepthMask);
                        }
                        x += n;
                    }
                }

                const int sy = p.bandTop + y;
                Blend blend = p.blend;
                if (p.fog.on)
                    shade(p, line, zl, lead, lead + count - 1, ditherRow8(sy), bx0);
                else if (p.tinted)
                {
                    if (blend == Blend::Cutout)
                    {
                        Simd::spriteKeyMask(zl, zl, line, static_cast<uint32_t>(blocks), static_cast<uint16_t>(p.key));
                        blend = Blend::Opaque;
                    }
                    Simd::spriteTint(line, static_cast<uint32_t>(blocks), p.tintLanes, Simd::spriteDither(sy));
                }
                const size_t at = static_cast<size_t>(y) * p.stride + bx0;
                compose(p, blend, fbBase + at, zbBase + at, line, zl, static_cast<uint32_t>(blocks), sy);
            }

            template <bool PERSP>
            void triBlocks(const Pen &p, const TriJob &t, uint16_t *fbBase, uint16_t *zbBase,
                           int y, int xs, int xe, int from, int to) noexcept
            {
                if (to - from < spanLimit(p))
                {
                    t.scalar(p, t, fbBase, zbBase, y, xs, xe, from, to);
                    return;
                }
                for (int x = xs; x <= xe;)
                {
                    const int ce = std::min(xe, (x & ~7) + kChunk - 1);
                    triChunk<PERSP>(p, t, fbBase, zbBase, y, x, ce, from, to);
                    x = ce + 1;
                }
            }
#endif

            inline PIP3D_NOINLINE void triRows(const Pen &p, const TriJob &t, SpanFn span,
                                               uint16_t *fbBase, uint16_t *zbBase,
                                               float x0, float y0, float x1, float y1, float x2, float y2) noexcept
            {
                const float dy02 = y2 - y0, dy01 = y1 - y0, dy12 = y2 - y1;
                const auto slope = [](float dx, float dy) noexcept { return fabsf(dy) > 1e-6f ? dx * ::pip3D::fastReciprocal(dy) : 0.0f; };
                const float s02 = slope(x2 - x0, dy02);
                const float s01 = slope(x1 - x0, dy01);
                const float s12 = slope(x2 - x1, dy12);
                const int32_t step02 = static_cast<int32_t>(s02 * 65536.0f);
                const int32_t step01 = static_cast<int32_t>(s01 * 65536.0f);
                const int32_t step12 = static_cast<int32_t>(s12 * 65536.0f);

                const int startY = ::pip3D::fastCeil(y0 - 0.5f);
                const int midY = ::pip3D::fastCeil(y1 - 0.5f);
                const int endY = ::pip3D::fastCeil(y2 - 0.5f);

                auto run = [&](int ya, int yb, float xa, float ya0, float sa, int32_t stepA,
                               float xb, float yb0, float sb, int32_t stepB) {
                    int32_t ea = static_cast<int32_t>((xa + sa * ((static_cast<float>(ya) + 0.5f) - ya0)) * 65536.0f);
                    int32_t eb = static_cast<int32_t>((xb + sb * ((static_cast<float>(ya) + 0.5f) - yb0)) * 65536.0f);
                    for (int y = ya; y < yb; ++y, ea += stepA, eb += stepB)
                    {
                        int xs = (std::min(ea, eb) + 32767) >> 16;
                        int xe = (std::max(ea, eb) - 32769) >> 16;
                        const int from = std::max(xs, 0), to = std::min<int>(xe, p.stride - 1);
                        if (xs < t.minX)
                            xs = t.minX;
                        if (xe >= t.width)
                            xe = t.width - 1;
                        if (xs > xe)
                            continue;
                        span(p, t, fbBase, zbBase, y, xs, xe, from, to);
                    }
                };

                const int a0 = startY < 0 ? 0 : startY;
                const int a1 = midY > t.height ? t.height : midY;
                if (a0 < a1)
                    run(a0, a1, x0, y0, s02, step02, x0, y0, s01, step01);
                const int b0 = midY < 0 ? 0 : midY;
                const int b1 = endY > t.height ? t.height : endY;
                if (b0 < b1)
                    run(b0, b1, x0, y0, s02, step02, x1, y1, s12, step12);
            }
        }

        class SpriteBrush
        {
        public:
            SpriteBrush(const Texture &tex, const SpritePaint &paint, uint16_t *frame, ZBuffer *zbuf,
                        const DisplayConfig &cfg, float bandTop) noexcept
                : frame_(frame), zb_(zbuf ? zbuf->data() : nullptr), minX_(cfg.minX), width_(cfg.width),
                  height_(cfg.height), texW_(static_cast<float>(tex.width())), texH_(static_cast<float>(tex.height())), blend_(paint.blend)
            {
                pen_.tex = tex.data;
                pen_.maskU = tex.maskU();
                pen_.maskV = tex.maskV();
                pen_.shiftU = tex.shiftU;
                pen_.key = paint.key;
                const uint32_t a = static_cast<uint32_t>(paint.alpha) + (paint.alpha >> 7);
                pen_.a8 = a;
                pen_.tr = std::min<uint32_t>(paint.r, 256u);
                pen_.tg = std::min<uint32_t>(paint.g, 256u);
                pen_.tb = std::min<uint32_t>(paint.b, 256u);
                pen_.tinted = pen_.tr != 256 || pen_.tg != 256 || pen_.tb != 256;
                if (pen_.tinted)
                {
                    const uint16_t lanes[6] = {0x1F, static_cast<uint16_t>(pen_.tb), 0x3F, static_cast<uint16_t>(pen_.tg),
                                               0x1F, static_cast<uint16_t>(pen_.tr)};
                    for (int i = 0; i < 6; ++i)
                        pen_.tintLanes[i] = lanes[i];
                }
                pen_.stride = cfg.rowPixels();
                pen_.bandTop = static_cast<int32_t>(bandTop);
                pen_.fog.on = false;
                if (blend_ == Blend::Alpha && paint.alpha >= 255)
                    blend_ = Blend::Opaque;
                pen_.blend = blend_;
                skip_ = !frame_ || !zb_ || !pen_.tex ||
                        ((blend_ == Blend::Alpha || blend_ == Blend::Additive) && a == 0);
#if PIP3D_SIMD
                simd_ = ((minX_ | width_ | pen_.stride) & 7) == 0 &&
                        ((reinterpret_cast<uintptr_t>(frame_) | reinterpret_cast<uintptr_t>(zb_)) & 15) == 0 &&
                        width_ <= SURFACE_WIDTH && pen_.shiftU + tex.vShift() <= 16;
#endif
            }

            bool rect(float xl, float yt, float xr, float yb, float z,
                      float ul, float vt, float ur, float vb) noexcept
            {
                if (skip_)
                    return true;
                if (xr < xl || yb < yt)
                    return false;
                const float dx = xr - xl, dy = yb - yt;
                if (dx < 1e-4f || dy < 1e-4f)
                    return false;

                int x0 = ceilPx(xl), x1 = ceilPx(xr) - 1;
                int y0 = ceilPx(yt), y1 = ceilPx(yb) - 1;
                const int from = x0 > 0 ? x0 : 0;
                if (x0 < minX_)
                    x0 = minX_;
                if (x1 >= width_)
                    x1 = width_ - 1;
                if (y0 < 0)
                    y0 = 0;
                if (y1 >= height_)
                    y1 = height_ - 1;
                if (x0 > x1 || y0 > y1)
                    return true;

                float rx, ry;
                ::pip3D::fastReciprocal2(dx, dy, rx, ry);
                const float du = (ur - ul) * (texW_ * rx), dv = (vb - vt) * (texH_ * ry);
                detail::sprite::RectJob j;
                j.x0 = x0;
                j.x1 = x1;
                j.y0 = y0;
                j.y1 = y1;
                j.du = static_cast<int32_t>(du * 65536.0f);
                j.u0 = static_cast<int32_t>(static_cast<uint32_t>(static_cast<int32_t>((ul * texW_ + (static_cast<float>(from) + 0.5f - xl) * du) * 65536.0f)) +
                                            static_cast<uint32_t>(x0 - from) * static_cast<uint32_t>(j.du));
                j.v0 = static_cast<int32_t>((vt * texH_ + (static_cast<float>(y0) + 0.5f - yt) * dv) * 65536.0f);
                j.dv = static_cast<int32_t>(dv * 65536.0f);
                const int32_t zi = static_cast<int32_t>(z);
                if (zi <= 0)
                    return true;
                j.d = zCode(z);

                fogFor(z, z, z);
#if PIP3D_SIMD
                if (simd_)
                    detail::sprite::rectBlocks(pen_, j, frame_, zb_);
                else
#endif
                    detail::sprite::rectRows(pen_, j, frame_, zb_);
                return true;
            }

            bool fill(const SpriteVertex &a, const SpriteVertex &b, const SpriteVertex &c) noexcept
            {
                if (skip_)
                    return true;
                SpriteVertex v0 = a, v1 = b, v2 = c;
                if (v0.y > v1.y)
                    std::swap(v0, v1);
                if (v1.y > v2.y)
                    std::swap(v1, v2);
                if (v0.y > v1.y)
                    std::swap(v0, v1);
                if (v0.y == v2.y || (v0.x == v1.x && v1.x == v2.x))
                    return false;
                const ZMap zm = zMapOf(v0.z, v1.z, v2.z);
                if (unlikely(zm.exact))
                    return zSplit<SpriteVertex, 3>(a, b, c, [&](const SpriteVertex &x, const SpriteVertex &y, const SpriteVertex &z) { return fill(x, y, z); });

                const float dx02 = v0.x - v2.x, dy12 = v1.y - v2.y;
                const float dy02 = v0.y - v2.y, dx12 = v1.x - v2.x;
                const float det = dx02 * dy12 - dy02 * dx12;
                if (fabsf(det) < 1e-6f)
                    return false;
                const float id = fastReciprocal(det);

                float q[3], uo[3], vo[3];
                const SpriteVertex *vs[3] = {&v0, &v1, &v2};
                for (int i = 0; i < 3; ++i)
                {
                    q[i] = fastReciprocal(vs[i]->w);
                    uo[i] = vs[i]->u * texW_ * q[i];
                    vo[i] = vs[i]->v * texH_ * q[i];
                }

                detail::sprite::TriJob t;
                t.minX = minX_;
                t.width = width_;
                t.height = height_;
                t.x2 = v2.x;
                t.y2 = v2.y;
                grad(v0.z - v2.z, v1.z - v2.z, v2.z, dx02, dy02, dx12, dy12, id, t.z2, t.dzDx, t.dzDy);
                grad(q[0] - q[2], q[1] - q[2], q[2], dx02, dy02, dx12, dy12, id, t.q2, t.dqDx, t.dqDy);
                grad(uo[0] - uo[2], uo[1] - uo[2], uo[2], dx02, dy02, dx12, dy12, id, t.uoz2, t.duozDx, t.duozDy);
                grad(vo[0] - vo[2], vo[1] - vo[2], vo[2], dx02, dy02, dx12, dy12, id, t.voz2, t.dvozDx, t.dvozDy);
                t.zGain = zm.gain;
                t.zBias = zm.bias;
                t.zStep = static_cast<int32_t>(t.dzDx * zm.gain);
                t.invQ = fastReciprocal(q[2]);

                const bool persp = !(v0.w == v1.w && v1.w == v2.w);
                fogFor(v0.z, v1.z, v2.z);
                t.scalar = persp ? detail::sprite::scalarSpan<true>(pen_) : detail::sprite::scalarSpan<false>(pen_);
                detail::sprite::SpanFn span = t.scalar;
#if PIP3D_SIMD
                const float widest = std::max(std::max(v0.x, v1.x), v2.x) - std::min(std::min(v0.x, v1.x), v2.x);
                if (simd_ && widest >= static_cast<float>(detail::sprite::spanLimit(pen_)))
                    span = persp ? &detail::sprite::triBlocks<true> : &detail::sprite::triBlocks<false>;
#endif
                detail::sprite::triRows(pen_, t, span, frame_, zb_, v0.x, v0.y, v1.x, v1.y, v2.x, v2.y);
                return true;
            }

        private:
            static int ceilPx(float v) noexcept
            {
                const float s = v - 0.5f;
                const int i = static_cast<int>(s);
                return i + (s > static_cast<float>(i));
            }

            static void grad(float d02, float d12, float at2, float dx02, float dy02, float dx12, float dy12,
                             float id, float &base, float &dX, float &dY) noexcept
            {
                base = at2;
                dX = (d02 * dy12 - dy02 * d12) * id;
                dY = (dx02 * d12 - d02 * dx12) * id;
            }

            bool fogFor(float z0, float z1, float z2) noexcept
            {
                pen_.fog.on = false;
                if (unlikely(detail::g_fogState.enabled))
                {
                    pen_.fog.load();
                    if (detail::fogTriangleF8(z0, z1, z2, 0) == 0)
                        pen_.fog.on = false;
                }
                return pen_.fog.on;
            }

            detail::sprite::Pen pen_;
            uint16_t *frame_;
            uint16_t *zb_;
            int32_t minX_, width_, height_;
            float texW_, texH_;
            Blend blend_;
            bool skip_;
#if PIP3D_SIMD
            bool simd_ = false;
#endif
        };
    }

    using Rasterizer::SpriteBrush;
}
