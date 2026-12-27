#pragma once

#include <cstddef>
#include <cstdint>

#include "Core/Platform.hpp"
#include "Math/Dither.hpp"
#include "Rendering/Buffers/ZBuffer.hpp"
#include "Resources/Lightmap.hpp"
#include "Rendering/Lighting/Fog.hpp"
#include "Rendering/Rasterizer/Textured/Textured.hpp"

namespace pip3D
{
    namespace Rasterizer
    {
        namespace detail
        {
            enum Shade : uint8_t
            {
                kWhite = 0,
                kFlat = 1,
                kGouraud = 2,
                kLightmap = 3,
            };

            constexpr uint32_t kWhiteR = 8192, kWhiteG = 16384, kWhiteB = 4096;

            struct TexLight
            {
                uint8_t mode = kWhite;
                uint32_t wr = kWhiteR, wg = kWhiteG, wb = kWhiteB;
            };

            PIP3D_FORCE_INLINE uint16_t tintTexel(uint16_t c, uint32_t wr, uint32_t wg, uint32_t wb, uint32_t d10) noexcept
            {
                const uint32_t r = ((((c >> 11) << 11) * wr >> 14) + d10) >> 10;
                const uint32_t g = (((((c >> 5) & 0x3Fu) << 5) * wg >> 14) + (d10 >> 5)) >> 5;
                const uint32_t b = ((((((c & 0x1Fu) << 2) * wb) >> 9) + (d10 >> 5)) >> 5);
                return static_cast<uint16_t>((r << 11) | (g << 5) | b);
            }

            PIP3D_FORCE_INLINE uint32_t lightWeight(int32_t l, int shift, int32_t maxW) noexcept
            {
                const int32_t w = l >> shift;
                return static_cast<uint32_t>(w < 0 ? 0 : (w > maxW ? maxW : w));
            }

            PIP3D_FORCE_INLINE uint32_t chanWeight(uint32_t x, int bits, uint32_t one) noexcept
            {
                const uint32_t l8 = (x << (8 - bits)) | (x >> (2 * bits - 8));
                return ((l8 + (l8 >> 7)) * one) >> 8;
            }

            PIP3D_FORCE_INLINE void tintWeights(uint16_t tint, TexLight &l) noexcept
            {
                if (tint == 0xFFFF)
                    return;
                l.wr = chanWeight((tint >> 11) & 0x1Fu, 5, kWhiteR);
                l.wg = chanWeight((tint >> 5) & 0x3Fu, 6, kWhiteG);
                l.wb = chanWeight(tint & 0x1Fu, 5, kWhiteB);
                l.mode = kFlat;
            }

            PIP3D_FORCE_INLINE TexLight flatLight(float r, float g, float b) noexcept
            {
                TexLight l;
                if (r == 1.0f && g == 1.0f && b == 1.0f)
                    return l;
                l.wr = static_cast<uint32_t>(clamp(r, 0.0f, 1.0f) * kWhiteR + 0.5f);
                l.wg = static_cast<uint32_t>(clamp(g, 0.0f, 1.0f) * kWhiteG + 0.5f);
                l.wb = static_cast<uint32_t>(clamp(b, 0.0f, 1.0f) * kWhiteB + 0.5f);
                l.mode = (l.wr == kWhiteR && l.wg == kWhiteG && l.wb == kWhiteB) ? kWhite : kFlat;
                return l;
            }

            struct LmSrc
            {
                const uint32_t *tiles;
                const uint32_t *nodes;
                int32_t w, h, tilesX, tilesY;
                uint32_t kr, kg, kb;
                bool plain;
            };

            PIP3D_FORCE_INLINE void lmSource(LmSrc &s, const Lightmap &lm, float r, float g, float b) noexcept
            {
                auto k = [](float t, float full) { return static_cast<uint32_t>((t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t)) * full); };
                s.tiles = lm.data;
                s.nodes = lm.nodes;
                s.w = lm.width;
                s.h = lm.height;
                s.tilesX = static_cast<int32_t>(lm.tilesX());
                s.tilesY = static_cast<int32_t>(lm.tilesY());
                s.kr = k(r, 4228.0f);
                s.kg = k(g, 33280.0f);
                s.kb = k(b, 4228.0f);
                s.plain = false;
            }

            PIP3D_FORCE_INLINE void lmWeights(const LmSrc &s, int32_t u, int32_t v, uint32_t &wr, uint32_t &wg,
                                              uint32_t &wb) noexcept
            {
                int32_t lu = u >> 12, lv = v >> 12;
                const int32_t umax = (s.w - 1) * 16, vmax = (s.h - 1) * 16;
                lu = lu < 0 ? 0 : (lu > umax ? umax : lu);
                lv = lv < 0 ? 0 : (lv > vmax ? vmax : lv);
                const uint32_t count = static_cast<uint32_t>(s.tilesX * s.tilesY);
                const uint32_t entry = reinterpret_cast<const uint16_t *>(s.tiles)[(lv >> 7) * s.tilesX + (lu >> 7)];
                const uint32_t code = entry >> 14, val = entry & 0x3FFFu;
                uint32_t tile = val * 2 | ((1 + code + (code >> 1)) << 16);
                if (code == 3)
                    tile = s.tiles[((count + 1) >> 1) + val + ((lu >> 6) & 1) + ((lv >> 6) & 1) * 2];
                const uint32_t info = tile >> 16, M = info & 15;
                const uint32_t mask = (info & 16) ? 63u : 127u;
                const uint32_t stride = ((M * (mask + 1)) >> 7) + 1;
                const uint32_t su = ((lu & mask) * M) >> 3, sv = ((lv & mask) * M) >> 3;
                const int32_t fx = static_cast<int32_t>(su & 15), fy = static_cast<int32_t>(sv & 15);
                const uint32_t n0 = (tile & 0xFFFFu) + (sv >> 4) * stride + (su >> 4), n1 = n0 + stride;
                const uint16_t *nd = reinterpret_cast<const uint16_t *>(s.nodes);
                const uint32_t c[4] = {nd[n0], nd[n0 + 1], nd[n1], nd[n1 + 1]};
                auto chan = [&](uint32_t mask, uint32_t k, int sar) {
                    int32_t q[4];
                    for (int i = 0; i < 4; ++i)
                        q[i] = static_cast<int32_t>(((c[i] & mask) * k) >> sar);
                    const int32_t t = q[0] + (((q[1] - q[0]) * fx) >> 4);
                    const int32_t b = q[2] + (((q[3] - q[2]) * fx) >> 4);
                    const int32_t r = t + (((b - t) * fy) >> 4);
                    return static_cast<uint32_t>(r < 0 ? 0 : r);
                };
                wr = chan(0xF800u, s.kr, 15);
                wg = chan(0x07E0u, s.kg, 12);
                wb = chan(0x001Fu, s.kb, 5);
            }

            enum FogKind : uint8_t
            {
                kFogOff = 0,
                kFogStipple = 1,
                kFogFlat = 2,
                kFogPerPixel = 3,
            };

            struct alignas(16) TriJob
            {
                int32_t dz, du, dv;
                const uint16_t *data;
                int32_t mu, mvs;
                int32_t maxX, delta, rowBytes;
                int32_t dzy, duy, dvy;
                int32_t zrow, urow, vrow;
                intptr_t zp, zEnd;
                int32_t xl, xr, dxl, dxr;
                intptr_t zEnd2;
                int32_t xl2, xr2, dxl2, dxr2;
                uint32_t wr, wg, wb;
                int32_t row0;
                int32_t lrow[3], lx[3], ly[3];
                uint32_t su, sv;
                uint32_t fogLevel;
                float bboxW;
                int32_t dvu, dvyu, vrowu;
                int32_t sx;
                int32_t tk, tg;
                int32_t minX;
                const uint16_t *bayer;
                const LmSrc *lm;
                int32_t lmu, lmv, lmdux, lmdvx, lmduy, lmdvy;
                bool tile;
            };

            struct Run
            {
                uint16_t *fb;
                uint16_t *zb;
                int32_t n;
                int32_t z, dz, u, du, v, dv;
                int32_t lr, lg, lb, dlr, dlg, dlb;
                const uint16_t *data;
                uint32_t mu, mvs, sx;
                uint32_t wr, wg, wb;
                uint32_t add;
                FogMix fog;
                uint32_t fogLevel;
                uint32_t x, y;
                const LmSrc *lm;
                int32_t lu, lv, dlu, dlv;
                uint32_t tile = 0;
            };

            template <int Sh, int Fg, bool Add = false, bool Cut = false>
            PIP3D_FORCE_INLINE void pixels(const Run &a) noexcept
            {
                uint16_t *PIP3D_RESTRICT zb = a.zb;
                uint16_t *PIP3D_RESTRICT fb = a.fb;
                const int32_t dz = a.dz, du = a.du, dv = a.dv;
                const uint32_t mu = a.mu, mvs = a.mvs, sx = a.sx;
                const uint16_t *PIP3D_RESTRICT data = a.data;
                int32_t z = a.z, u = a.u, v = a.v;
                int32_t lr = a.lr, lg = a.lg, lb = a.lb;
                int32_t lu = a.lu, lv = a.lv;
                const int n = a.n;
                const uint16_t *PIP3D_RESTRICT bayerRow = ditherRow10(static_cast<int>(a.y));
                const uint16_t *PIP3D_RESTRICT bayerRow8 = ditherRow8(static_cast<int>(a.y));
#ifdef __GNUC__
#pragma GCC unroll 1
#endif
                for (int i = 0; i < n; ++i)
                {
                    const uint16_t d = static_cast<uint16_t>(z >> kZDepthShift);
                    uint16_t t = 0;
                    bool seen = d > (zb[i] & kZDepthMask);
                    if (seen)
                    {
                        uint32_t off = (((static_cast<uint32_t>(v) >> 16) & mvs) << sx) |
                                       ((static_cast<uint32_t>(u) >> 16) & mu);
                        if (unlikely(a.tile))
                            off = tiledTexel(off & mu, off >> (a.tile & 15u), a.tile & 15u);
                        t = data[off];
                        if constexpr (Cut)
                            seen = t != kHole;
                    }
                    if (seen)
                    {
                        zb[i] = d;
                        if constexpr (Sh == kGouraud)
                            t = tintTexel(t, lightWeight(lr, 11, kWhiteR), lightWeight(lg, 10, kWhiteG),
                                          lightWeight(lb, 12, kWhiteB), bayerRow[(a.x + i) & 3]);
                        else if constexpr (Sh == kLightmap)
                        {
                            uint32_t wr, wg, wb;
                            lmWeights(*a.lm, lu, lv, wr, wg, wb);
                            t = tintTexel(t, wr, wg, wb, bayerRow[(a.x + i) & 3]);
                        }
                        else if constexpr (Sh == kFlat)
                            t = tintTexel(t, a.wr, a.wg, a.wb, bayerRow[(a.x + i) & 3]);
                        if constexpr (Add)
                            t = static_cast<uint16_t>(t + a.add);
                        if constexpr (Fg == kFogStipple)
                            t = a.fog.blend8(t, a.fogLevel, bayerRow8[(a.x + i) & 3]);
                        else if constexpr (Fg == kFogFlat)
                            t = a.fog.blend8(t, a.fogLevel, 128u);
                        else if constexpr (Fg == kFogPerPixel)
                            t = a.fog.blend8(t, a.fog.level8(fogDepthOfCode(d)), bayerRow8[(a.x + i) & 3]);
                        fb[i] = t;
                    }
                    z += dz;
                    u += du;
                    v += dv;
                    if constexpr (Sh == kGouraud)
                    {
                        lr += a.dlr;
                        lg += a.dlg;
                        lb += a.dlb;
                    }
                    if constexpr (Sh == kLightmap)
                    {
                        lu += a.dlu;
                        lv += a.dlv;
                    }
                }
            }

            template <int Sh, int Fg, bool Add = false, bool Cut = false>
            PIP3D_NOINLINE void span(const Run &a) noexcept
            {
                pixels<Sh, Fg, Add, Cut>(a);
            }

            using SpanFn = void (*)(const Run &);

            template <int Sh, bool Cut>
            PIP3D_FORCE_INLINE SpanFn pickFog(int fog) noexcept
            {
                return fog == kFogOff ? &span<Sh, kFogOff, false, Cut>
                                      : (fog == kFogPerPixel ? &span<Sh, kFogPerPixel, false, Cut>
                                                             : &span<Sh, kFogStipple, false, Cut>);
            }

            template <bool Cut>
            PIP3D_FORCE_INLINE SpanFn pickSpanOf(int sh, int fog) noexcept
            {
                return sh == kWhite      ? pickFog<kWhite, Cut>(fog)
                       : sh == kFlat     ? pickFog<kFlat, Cut>(fog)
                       : sh == kLightmap ? pickFog<kLightmap, Cut>(fog)
                                         : pickFog<kGouraud, Cut>(fog);
            }

            PIP3D_FORCE_INLINE SpanFn pickSpan(int sh, int fog, bool cutout) noexcept
            {
                return cutout ? pickSpanOf<true>(sh, fog) : pickSpanOf<false>(sh, fog);
            }

            template <int Sh, int Fg, bool Cut>
            PIP3D_NOINLINE void walk(const Surface &s, const TriJob &w) noexcept
            {
                Run r;
                r.dz = w.dz;
                r.du = w.du;
                r.dv = w.dv;
                r.dlr = w.lx[0];
                r.dlg = w.lx[1];
                r.dlb = w.lx[2];
                r.data = w.data;
                r.mu = static_cast<uint32_t>(w.mu);
                r.mvs = static_cast<uint32_t>(w.mvs);
                r.sx = static_cast<uint32_t>(w.sx);
                r.wr = w.wr;
                r.wg = w.wg;
                r.wb = w.wb;
                r.fog = s.fog;
                r.fogLevel = w.fogLevel;
                r.lm = w.lm;
                r.dlu = w.lmdux;
                r.dlv = w.lmdvx;
                r.tile = w.tile ? 16u | w.su : 0u;

                int32_t zrow = w.zrow, urow = w.urow, vrow = w.vrow;
                int32_t lr = w.lrow[0], lg = w.lrow[1], lb = w.lrow[2];
                int32_t lmu = w.lmu, lmv = w.lmv;
                int32_t xl = w.xl, xr = w.xr, dxl = w.dxl, dxr = w.dxr;
                intptr_t zEnd = w.zEnd;
                intptr_t zEnd2 = w.zEnd2;
                intptr_t zp = w.zp;
                const int32_t maxX = w.maxX;
                const int32_t minX = w.minX;
                const intptr_t rowBytes = w.rowBytes;
                uint32_t y = static_cast<uint32_t>(w.row0);
                for (;;)
                {
                    while (zp != zEnd)
                    {
                        int xs = xl >> 16;
                        int xe = xr >> 16;
                        xl += dxl;
                        xr += dxr;
                        if (xs < minX)
                            xs = minX;
                        if (xe > maxX)
                            xe = maxX;
                        if (xs <= xe)
                        {
                            r.zb = reinterpret_cast<uint16_t *>(zp) + xs;
                            r.fb = reinterpret_cast<uint16_t *>(zp + w.delta) + xs;
                            r.n = xe - xs + 1;
                            r.z = zrow + w.dz * xs;
                            r.u = urow + w.du * xs;
                            r.v = vrow + w.dv * xs;
                            r.lr = lr + w.lx[0] * xs;
                            r.lg = lg + w.lx[1] * xs;
                            r.lb = lb + w.lx[2] * xs;
                            r.lu = lmu + w.lmdux * xs;
                            r.lv = lmv + w.lmdvx * xs;
                            r.x = static_cast<uint32_t>(xs);
                            r.y = y;
                            pixels<Sh, Fg, false, Cut>(r);
                        }
                        zrow += w.dzy;
                        urow += w.duy;
                        vrow += w.dvy;
                        if constexpr (Sh == kGouraud)
                        {
                            lr += w.ly[0];
                            lg += w.ly[1];
                            lb += w.ly[2];
                        }
                        if constexpr (Sh == kLightmap)
                        {
                            lmu += w.lmduy;
                            lmv += w.lmdvy;
                        }
                        zp += rowBytes;
                        ++y;
                    }
                    if (zEnd2 == 0)
                        break;
                    zEnd = zEnd2;
                    zEnd2 = 0;
                    xl = w.xl2;
                    xr = w.xr2;
                    dxl = w.dxl2;
                    dxr = w.dxr2;
                }
            }

            using WalkFn = void (*)(const Surface &, const TriJob &);

            template <int Sh, bool Cut>
            PIP3D_FORCE_INLINE WalkFn pickWalkFog(int fog) noexcept
            {
                return fog == kFogOff ? &walk<Sh, kFogOff, Cut>
                                      : (fog == kFogPerPixel ? &walk<Sh, kFogPerPixel, Cut>
                                         : fog == kFogFlat   ? &walk<Sh, kFogFlat, Cut>
                                                             : &walk<Sh, kFogStipple, Cut>);
            }

            template <bool Cut>
            PIP3D_FORCE_INLINE WalkFn pickWalkOf(int sh, int fog) noexcept
            {
                return sh == kWhite      ? pickWalkFog<kWhite, Cut>(fog)
                       : sh == kFlat     ? pickWalkFog<kFlat, Cut>(fog)
                       : sh == kLightmap ? pickWalkFog<kLightmap, Cut>(fog)
                                         : pickWalkFog<kGouraud, Cut>(fog);
            }

            PIP3D_FORCE_INLINE WalkFn pickWalk(int sh, int fog, bool cutout) noexcept
            {
                return cutout ? pickWalkOf<true>(sh, fog) : pickWalkOf<false>(sh, fog);
            }
        }
    }
}
