#pragma once

#include <cmath>
#include <cstdint>
#include <type_traits>
#include <utility>

#include "Math/FastMath.hpp"
#include "Rendering/Rasterizer/Edges.hpp"
#include "Rendering/Rasterizer/Textured/Kernel.hpp"
#include "Rendering/Rasterizer/Textured/Spans.hpp"
#include "Rendering/Rasterizer/Textured/Textured.hpp"

namespace pip3D
{
    namespace Rasterizer
    {
        namespace detail
        {
            constexpr int kMaxSplit = 2;
            constexpr float kChunkTol = 1.4f;
            constexpr float kPerspTol = 2.8f;
            constexpr float kPerspCut = 9.0f;
            constexpr int kSimdMinWidth = 28;
            constexpr int kSimdMinWidthLit = 20;
            constexpr int kSimdMinWidthFog = 14;
            constexpr int kSimdMinChunk = 12;
            constexpr float kFogTinySize = 16.0f;
            constexpr float kFastPerspSize = 24.0f;
            constexpr float kWideLimit = 12000.0f;

            constexpr float kLevelScale[9] = {
                65536.0f, 32768.0f, 16384.0f, 8192.0f, 4096.0f, 2048.0f, 1024.0f, 512.0f, 256.0f};

            struct TintTable
            {
                uint8_t w5[32];
                uint8_t w6[64];
            };

            constexpr TintTable makeTintTable() noexcept
            {
                TintTable t{};
                for (uint32_t i = 0; i < 32; ++i)
                    t.w5[i] = static_cast<uint8_t>(((i + (i >> 4)) * 33u + 16u) >> 5);
                for (uint32_t i = 0; i < 64; ++i)
                    t.w6[i] = static_cast<uint8_t>(((i + (i >> 5)) * 65u + 32u) >> 6);
                return t;
            }

            inline constexpr TintTable kTintTable = makeTintTable();

            PIP3D_FORCE_INLINE void tintScale(uint16_t tint, TriJob &g) noexcept
            {
                g.tk = static_cast<int32_t>((static_cast<uint32_t>(kTintTable.w5[tint >> 11]) << 11) |
                                            kTintTable.w5[tint & 0x1Fu]);
                g.tg = kTintTable.w6[(tint >> 5) & 0x3Fu];
            }

            PIP3D_FORCE_INLINE void tintScale(const TexLight &l, TriJob &g) noexcept
            {
                const uint32_t r = (l.wr * 33u + 4096u) >> 13;
                const uint32_t b = (l.wb * 33u + 2048u) >> 12;
                const uint32_t gr = (l.wg * 65u + 8192u) >> 14;
                g.tk = static_cast<int32_t>(((r > 33u ? 33u : r) << 11) | (b > 33u ? 33u : b));
                g.tg = static_cast<int32_t>(gr > 65u ? 65u : gr);
            }

            PIP3D_FORCE_INLINE float log2Approx(float x) noexcept
            {
                const uint32_t bits = __builtin_bit_cast(uint32_t, x);
                return static_cast<float>(static_cast<int32_t>((bits >> 23) & 0xFF) - 127) +
                       static_cast<float>((bits >> 15) & 0xFF) * (1.0f / 256.0f);
            }

            PIP3D_FORCE_INLINE int mipLevel(float dm, int maxLevel) noexcept
            {
                if (dm <= 1.0f)
                    return 0;
                const int lvl = static_cast<int>(log2Approx(dm) + g_mipmapBias + 0.5f);
                return lvl < 0 ? 0 : (lvl > maxLevel ? maxLevel : lvl);
            }

            PIP3D_FORCE_INLINE float fma(float a, float b, float c) noexcept
            {
#if defined(__GNUC__)
                return __builtin_fmaf(a, b, c);
#else
                return std::fma(a, b, c);
#endif
            }

            struct Planes
            {
                float a, b, c, d, ex, ey;

                PIP3D_FORCE_INLINE float at(float f0, float f1, float f2, float &gx, float &gy) const noexcept
                {
                    const float d02 = f0 - f2;
                    const float d12 = f1 - f2;
                    gx = fma(-d12, b, d02 * a);
                    gy = fma(-d02, d, d12 * c);
                    return fma(ey, gy, fma(ex, gx, f2));
                }
            };

            struct LmPersp
            {
                const LmSrc *src;
                float mr, mgx, mgy;
                float nr, ngx, ngy;
            };

            struct SpanSegment
            {
                int32_t xl, xr, dxl, dxr;
                int rows;
            };

            struct SpanList
            {
                SpanSegment seg[3];
                int count, row0;
                intptr_t zp;
                int32_t dz, dzy, zrow;
            };

            struct PerspPlanes
            {
                float zr, zgx, zgy;
                float ur, ugx, ugy;
                float vr, vgx, vgy;
                int32_t rx, ry;
                int32_t lRef[3];
                TexLight light;
                const LmPersp *lm;
            };

            template <typename V>
            struct TexTri
            {
                const V *p0, *p1, *p2;
                Planes pl;
                float zr, zgx, zgy;
                int rx, ry, ys0;
                float bboxW;
            };

            struct TexCore
            {
                static PIP3D_FORCE_INLINE void bind(const TexBrush &c, TriJob &g) noexcept
                {
                    TexState &st = *c.st_;
                    if (st.triOwner == c.serial_)
                        return;
                    st.triOwner = c.serial_;
#if PIP3D_SIMD
                    st.frontOwner = 0;
#endif
                    g.maxX = c.surf_.width - 1;
                    g.minX = c.surf_.minX;
                    g.bayer = kDitherMatrix10[0];
                    g.tile = c.tiled_;
                    g.rowBytes = c.surf_.stride * 2;
                    g.delta = static_cast<int32_t>(reinterpret_cast<intptr_t>(c.surf_.frame) -
                                                   reinterpret_cast<intptr_t>(c.surf_.zb));
                }

                template <typename V>
                static PIP3D_FORCE_INLINE bool edges(const TexBrush &c, const V &a, const V &b, const V &d,
                                                     TexTri<V> &e) noexcept
                {
                    const V *p0 = &a, *p1 = &b, *p2 = &d;
                    if (p0->y > p1->y)
                        std::swap(p0, p1);
                    if (p1->y > p2->y)
                        std::swap(p1, p2);
                    if (p0->y > p1->y)
                        std::swap(p0, p1);

                    const float x0 = p0->x, y0 = p0->y - c.bandTop_;
                    const float x1 = p1->x, y1 = p1->y - c.bandTop_;
                    const float x2 = p2->x, y2 = p2->y - c.bandTop_;
                    TriEdges t;
                    if (setupEdges(t, x0, y0, x1, y1, x2, y2, c.height_) != EDGE_DRAW)
                        return false;

                    TriJob &g = c.st_->tri;
                    bind(c, g);
                    Planes &pl = e.pl;
                    pl.a = t.dy12 * t.invDet;
                    pl.b = t.dy02 * t.invDet;
                    pl.c = t.dx02 * t.invDet;
                    pl.d = t.dx12 * t.invDet;

                    const intptr_t rowBytes = g.rowBytes;
                    g.row0 = t.from0;
                    g.xl = t.xl;
                    g.xr = t.xr;
                    g.dxl = t.dxl;
                    g.dxr = t.dxr;
                    g.zp = reinterpret_cast<intptr_t>(c.surf_.zb) + t.from0 * rowBytes;
                    g.zEnd = g.zp + t.rows * rowBytes;
                    g.zEnd2 = 0;
                    if (t.rows2)
                    {
                        g.xl2 = t.xl2;
                        g.xr2 = t.xr2;
                        g.dxl2 = t.dxl2;
                        g.dxr2 = t.dxr2;
                        g.zEnd2 = g.zEnd + t.rows2 * rowBytes;
                    }

                    const int rx = static_cast<int>(x2);
                    const int ry = static_cast<int>(y2);
                    pl.ex = static_cast<float>(rx) + 0.5f - x2;
                    pl.ey = static_cast<float>(ry) + 0.5f - y2;

                    float zgx, zgy;
                    const float zr = pl.at(p0->z, p1->z, p2->z, zgx, zgy);
                    const ZMap &zm = c.st_->zm;
                    g.dz = static_cast<int32_t>(zgx * zm.gain);
                    g.dzy = static_cast<int32_t>(zgy * zm.gain);
                    g.zrow = static_cast<int32_t>(zr * zm.gain + zm.bias) + g.dzy * (t.from0 - ry) - g.dz * rx;

                    e.p0 = p0;
                    e.p1 = p1;
                    e.p2 = p2;
                    e.zr = zr;
                    e.zgx = zgx;
                    e.zgy = zgy;
                    e.rx = rx;
                    e.ry = ry;
                    e.ys0 = t.from0;
                    e.bboxW = maxf(x0, maxf(x1, x2)) - minf(x0, minf(x1, x2));
                    return true;
                }

                static void finish(const TexBrush &c, TriJob &g, const TexLight &light, int fogLevel,
                                   bool fogPlain) noexcept;
                static void persp(const TexBrush &c, const TriJob &g, const PerspPlanes &pp, int fogLevel) noexcept;
                static void perspWhite(const TexBrush &c, const SpanList &s, const PerspPlanes &pp, float least, float most, float size) noexcept;
                static bool quad(const TexBrush &c, const TexVertex *v, const ZMap &zm) noexcept;
                static PIP3D_FORCE_INLINE bool fastPersp(const TexBrush &c, const TexLight &l, int fogLevel) noexcept
                {
                    return l.mode == kWhite && fogLevel == 0 && c.su_ >= 1 && (c.su_ + c.sv_) <= 16 && (c.simd_ || !PIP3D_SIMD);
                }

#if PIP3D_SIMD
                static PIP3D_FORCE_INLINE void bindJob(const TexBrush &c) noexcept
                {
                    TexState &st = *c.st_;
                    if (st.jobOwner == c.serial_)
                        return;
                    st.jobOwner = c.serial_;
                    jobBind(st, c.surf_.frame, c.surf_.zb, c.surf_.minX, c.surf_.width, c.surf_.stride);
                    if (c.surf_.fog.on)
                        jobFog(st.job, c.surf_.fog, 0);
                }

                static void bindFront(const TexBrush &c) noexcept;
#endif
            };

            template <typename V>
            struct TexDraw
            {
                using Light = std::conditional_t<std::is_same_v<V, LmVertex>, LmSrc, TexLight>;

                static bool draw(const TexBrush &c, const V &a, const V &b, const V &d, const Light &lt,
                                 int depth) noexcept;
                template <bool Persp>
                static bool raster(const TexBrush &c, const V &a, const V &b, const V &d, const Light &lt,
                                   int fogLevel, bool fogPlain) noexcept;
            };
        }

#if PIP3D_SIMD
        PIP3D_FORCE_INLINE int TexBrush::fillFront(const TexVertex &a, const TexVertex &b, const TexVertex &c,
                                                   uint16_t tint, const ZMap &zm) const noexcept
        {
            detail::FrontCtx &f = st_->front;
            detail::TriJob &g = st_->tri;
            if (unlikely(st_->frontOwner != serial_))
                detail::TexCore::bindFront(*this);
            f.zScale = zm.gain * (1.0f / kZDepthScale);
            f.zAdd = zm.bias * (1.0f / kZDepthScale);
            f.v0 = &a.x;
            f.v1 = &b.x;
            f.v2 = &c.x;
            f.skipPersp = 0;
            const bool white = tint == 0xFFFF;
            f.scalarOk = white ? okWhite_ : okTint_;
            if (!white && scalar_)
                detail::tintScale(tint, g);
            Simd::texTri(&f, cut_);
            const int st = f.status;
            if (likely(st == 0))
                return 1;
            if (st == 2)
                return 0;
            if (st != 4 || tiled_)
                return -1;
            detail::TexLight lt;
            detail::tintWeights(tint, lt);
            g.wr = lt.wr;
            g.wg = lt.wg;
            g.wb = lt.wb;
            g.fogLevel = 0;
            detail::TexCore::finish(*this, g, lt, 0, false);
            return 1;
        }
#endif

        PIP3D_FORCE_INLINE bool TexBrush::fillQuad(const TexVertex *v, uint16_t tint, bool behindKnee) const noexcept
        {
            if (tint == 0xFFFF && (simd_ || !PIP3D_SIMD) && !surf_.fog.on && st_ && su_ >= 1 && su_ + sv_ <= 16)
            {
                const ZMap zm = behindKnee ? zMapFar() : zMapOf(minf(v[0].z, v[1].z), v[2].z, maxf(maxf(v[0].z, v[1].z), v[3].z));
                const float lo = minf(minf(v[0].z, v[1].z), minf(v[2].z, v[3].z)), hi = maxf(maxf(v[0].z, v[1].z), maxf(v[2].z, v[3].z));
                if ((behindKnee || !(lo < g_zCurve.knee && hi > g_zCurve.knee)) && detail::TexCore::quad(*this, v, zm))
                    return true;
            }
            const bool first = fillInline(v[0], v[1], v[2], tint, behindKnee);
            return fillInline(v[0], v[2], v[3], tint, behindKnee) | first;
        }

        PIP3D_FORCE_INLINE bool TexBrush::fillInline(const TexVertex &a, const TexVertex &b, const TexVertex &c,
                                                     uint16_t tint, bool behindKnee) const noexcept
        {
#if PIP3D_SIMD
            if (likely(plain_))
            {
                const ZMap zm = behindKnee ? zMapFar() : zMapOf(a.z, b.z, c.z);
                if (unlikely(zm.exact))
                    return fillSplit(a, b, c, tint);
                st_->zm = zm;
                const int done = fillFront(a, b, c, tint, zm);
                return likely(done >= 0) ? done != 0 : fillGeneral(a, b, c, tint);
            }
#endif
            return fillDepth(a, b, c, tint, behindKnee);
        }

        namespace detail
        {
            PIP3D_FORCE_INLINE bool TexAccess::fillInline(const TexBrush &brush, const TexVertex &a, const TexVertex &b,
                                                          const TexVertex &c, uint16_t tint, bool behindKnee) noexcept
            {
                return brush.fillInline(a, b, c, tint, behindKnee);
            }
        }
    }
}
