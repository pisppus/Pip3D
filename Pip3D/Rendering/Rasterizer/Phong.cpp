#include <type_traits>
#include <utility>

#include "Rendering/Rasterizer/Phong.hpp"

#include "Core/Display.hpp"
#include "Math/Dither.hpp"
#include "Math/Color.hpp"
#include "Rendering/Lighting/Fog.hpp"
#include "Rendering/Rasterizer/Solid.hpp"
#include "Rendering/Rasterizer/Edges.hpp"
#include "Rendering/Simd/Rasterizer/Gouraud.hpp"

namespace pip3D
{
    namespace Rasterizer::detail
    {
        namespace
        {
            namespace SK = ::pip3D::detail::shading;

            constexpr float kAttrScale = 65536.0f;
            constexpr float kAffineDepth = 1.05f;
            constexpr float kAffineDot = 0.88f;

            PIP3D_FORCE_INLINE float min3(float a, float b, float c) noexcept
            {
                const float m = a < b ? a : b;
                return m < c ? m : c;
            }

            PIP3D_FORCE_INLINE float max3(float a, float b, float c) noexcept
            {
                const float m = a > b ? a : b;
                return m > c ? m : c;
            }

            template <int N>
            struct Vtx
            {
                float x, y, z;
                float a[N];
            };

            template <int N>
            PIP3D_FORCE_INLINE void sort3(const Vtx<N> *&a, const Vtx<N> *&b, const Vtx<N> *&c) noexcept
            {
                if (a->y > b->y)
                    std::swap(a, b);
                if (b->y > c->y)
                    std::swap(b, c);
                if (a->y > b->y)
                    std::swap(a, b);
            }

            template <typename T, int N>
            struct Planes
            {
                T gx[N], gy[N], row[N];
                int32_t zx, zy, zrow;
                TriEdges e;
            };

            template <typename T, int N>
            PIP3D_FORCE_INLINE int setupPlanes(Planes<T, N> &p, const Vtx<N> *a, const Vtx<N> *b, const Vtx<N> *c,
                                               int height) noexcept
            {
                const int res = setupEdges(p.e, a->x, a->y, b->x, b->y, c->x, c->y, height);
                if (res != EDGE_DRAW)
                    return res;
                const DepthPlane dp = depthPlane(p.e, a->z, b->z, c->z, zMapOf(a->z, b->z, c->z));
                p.zx = dp.sx;
                p.zy = dp.sy;
                p.zrow = dp.row;
                for (int i = 0; i < N; ++i)
                {
                    float gx, gy, r;
                    planeOf(p.e, a->a[i], b->a[i], c->a[i], std::is_integral_v<T> ? kAttrScale : 1.0f, gx, gy, r);
                    p.gx[i] = static_cast<T>(gx);
                    p.gy[i] = static_cast<T>(gy);
                    p.row[i] = static_cast<T>(r);
                }
                return EDGE_DRAW;
            }

            template <typename T, int N, typename Draw>
            PIP3D_FORCE_INLINE void runRows(const Planes<T, N> &p, uint16_t *zb, uint16_t *frame, const DisplayConfig &cfg,
                                            Draw &&draw) noexcept
            {
                constexpr bool kFixed = std::is_integral_v<T>;
                const int32_t stride = cfg.rowPixels();
                uint16_t *zp = zb + static_cast<size_t>(p.e.from0) * stride;
                uint16_t *fp = frame + static_cast<size_t>(p.e.from0) * stride;
                int32_t zr = p.zrow;
                T row[N];
                for (int i = 0; i < N; ++i)
                    row[i] = p.row[i];

                forRows(
                    p.e, p.e.from0, cfg.minX, cfg.width - 1,
                    [&](int y, int32_t xs, int32_t xe) {
                        const uint16_t *PIP3D_RESTRICT bayer = ditherRow10(y);
                        T v[N];
                        float fx = static_cast<float>(xs);
                        if constexpr (kFixed)
                            for (int i = 0; i < N; ++i)
                                v[i] = row[i] + p.gx[i] * xs;
                        int32_t depth = zr + p.zx * xs;
                        uint16_t *zz = zp + xs;
                        uint16_t *ff = fp + xs;
                        for (int32_t x = xs; x <= xe; ++x, ++zz, ++ff)
                        {
                            const uint16_t d = static_cast<uint16_t>(depth >> 14);
                            if (d > (*zz & kZDepthMask))
                            {
                                if constexpr (!kFixed)
                                    for (int i = 0; i < N; ++i)
                                        v[i] = row[i] + p.gx[i] * fx;
                                draw(static_cast<const T *>(v), d, static_cast<int32_t>(bayer[x & 3]), zz, ff);
                            }
                            depth += p.zx;
                            if constexpr (kFixed)
                                for (int i = 0; i < N; ++i)
                                    v[i] += p.gx[i];
                            else
                                fx += 1.0f;
                        }
                    },
                    [&] {
                        zp += stride;
                        fp += stride;
                        zr += p.zy;
                        for (int i = 0; i < N; ++i)
                            row[i] += p.gy[i];
                    });
            }

            PIP3D_FORCE_INLINE bool fogClear(float z0, float z1, float z2) noexcept
            {
                const FogState &f = g_fogState;
                return !f.enabled || (z0 >= f.clearAbove && z1 >= f.clearAbove && z2 >= f.clearAbove);
            }

            PIP3D_FORCE_INLINE int fogLevelOf(float z0, float z1, float z2) noexcept
            {
                const FogState &f = g_fogState;
                if (!f.enabled || (z0 >= f.clearAbove && z1 >= f.clearAbove && z2 >= f.clearAbove))
                    return 0;
                const int l = fogTriangleF8(z0, z1, z2, 6);
                return (l > 0 && l < static_cast<int>(kFogFull)) ? l : (l == 0 ? 0 : -1);
            }

            PIP3D_FORCE_INLINE bool fogAbort(FogMix &fog, const Vector3 &p0, const Vector3 &p1, const Vector3 &p2,
                                             const PhongTarget &dst) noexcept
            {
                if (likely(!g_fogState.enabled))
                    return false;
                fog.load();
                return fogDrawIfSolid(fog, p0.x, p0.y - dst.bandTop, p0.z, p1.x, p1.y - dst.bandTop, p1.z, p2.x,
                                      p2.y - dst.bandTop, p2.z, dst.frame, dst.zbuf, *dst.cfg);
            }

            PIP3D_FORCE_INLINE bool smallFace(const Vector3 &p0, const Vector3 &p1, const Vector3 &p2,
                                              const Vector3 *n) noexcept
            {
                const float zMin = min3(p0.z, p1.z, p2.z);
                const float zMax = max3(p0.z, p1.z, p2.z);
                const float d01 = n[0].dot(n[1]);
                const float d12 = n[1].dot(n[2]);
                const float d20 = n[2].dot(n[0]);
                return zMin > 1e-3f && zMax <= kAffineDepth * zMin && min3(d01, d12, d20) >= kAffineDot;
            }

            template <int N>
            PIP3D_NOINLINE bool drawFull(const PhongTarget &dst, const Vector3 &p0, const Vector3 &p1,
                                         const Vector3 &p2, const SK::PixelEnv &env, const float (*attr)[13],
                                         uint16_t *zb) noexcept
            {
                Vtx<N> v[3];
                const Vector3 *const sp[3] = {&p0, &p1, &p2};
                for (int i = 0; i < 3; ++i)
                {
                    v[i].x = sp[i]->x;
                    v[i].y = sp[i]->y - dst.bandTop;
                    v[i].z = sp[i]->z;
                    for (int k = 0; k < N; ++k)
                        v[i].a[k] = attr[i][k];
                }
                const Vtx<N> *a = &v[0], *b = &v[1], *c = &v[2];
                sort3(a, b, c);

                Planes<int32_t, N> pl;
                const int res = setupPlanes(pl, a, b, c, dst.cfg->height);
                if (res != EDGE_DRAW)
                    return res != EDGE_CULLED;
                runRows(pl, zb, dst.frame, *dst.cfg,
                        [&](const int32_t *q, uint16_t d, int32_t bayer, uint16_t *z, uint16_t *f) {
                            *z = d;
                            *f = SK::pixel(env, q, bayer);
                        });
                return true;
            }

#if PIP3D_SIMD
            PIP3D_FORCE_INLINE bool drawBatched(const PhongTarget &dst, uint16_t *zb, const Vtx<3> *a, const Vtx<3> *b,
                                                const Vtx<3> *c, const SK::PixelEnv &env, int fogF8) noexcept
            {
                Planes<int32_t, 3> pl;
                const int res = setupPlanes(pl, a, b, c, dst.cfg->height);
                if (res != EDGE_DRAW)
                    return res != EDGE_CULLED;

                Simd::PhongBatch local;
                Simd::PhongBatch &batch = dst.batch ? *dst.batch : local;
                if (!dst.batch)
                {
                    batch.kc = &env.simd;
                    batch.vk = &Simd::phongVec;
                    batch.gk = &Simd::gouraudConst;
                    batch.count = 0;
                }

                int n = batch.count;

                int16_t fogKeep = 256;
                int32_t fogR = 0, fogG = 0, fogB = 0;
                if (fogF8 > 0)
                {
                    const FogState &fs = g_fogState;
                    fogKeep = static_cast<int16_t>(256 - fogF8);
                    fogR = static_cast<int32_t>(fs.colorRb >> 11) * fogF8;
                    fogG = static_cast<int32_t>(fs.colorG >> 5) * fogF8;
                    fogB = static_cast<int32_t>(fs.colorRb & 0x1Fu) * fogF8;
                    if (!batch.fog)
                    {
                        for (int i = 0; i < n; ++i)
                        {
                            batch.fkeep[i] = 256;
                            batch.fr[i] = batch.fg[i] = batch.fb[i] = 0;
                        }
                    }
                }

                const DisplayConfig &cfg = *dst.cfg;
                const TriEdges &e = pl.e;
                const int32_t stride = cfg.rowPixels();
                const int32_t minX = cfg.minX;
                const int32_t maxX = cfg.width - 1;
                uint16_t *zp = zb + static_cast<size_t>(e.from0) * stride;
                uint16_t *fp = dst.frame + static_cast<size_t>(e.from0) * stride;
                int y = e.from0;
                int32_t xl = e.xl, xr = e.xr, dxl = e.dxl, dxr = e.dxr, rows = e.rows;
                int32_t zr = pl.zrow;
                int32_t r0 = pl.row[0], r1 = pl.row[1], r2 = pl.row[2];
                const int32_t g0 = pl.gx[0], g1 = pl.gx[1], g2 = pl.gx[2], zx = pl.zx;

                for (int half = 0; half < 2; ++half)
                {
                    for (int r = 0; r < rows; ++r, ++y, zp += stride, fp += stride)
                    {
                        int32_t xs = xl >> 16;
                        int32_t xe = xr >> 16;
                        if (xs < minX)
                            xs = minX;
                        if (xe > maxX)
                            xe = maxX;
                        if (xs <= xe)
                        {
                            const uint16_t *PIP3D_RESTRICT bayer = ditherRow10(y);
                            int32_t v0 = r0 + g0 * xs, v1 = r1 + g1 * xs, v2 = r2 + g2 * xs;
                            int32_t depth = zr + zx * xs;
                            uint16_t *zz = zp + xs;
                            uint16_t *ff = fp + xs;
                            for (int32_t x = xs; x <= xe; ++x, ++zz, ++ff)
                            {
                                const uint16_t d = static_cast<uint16_t>(depth >> 14);
                                if (d > (*zz & kZDepthMask))
                                {
                                    batch.nx[n] = static_cast<int16_t>(v0 >> 3);
                                    batch.ny[n] = static_cast<int16_t>(v1 >> 3);
                                    batch.nz[n] = static_cast<int16_t>(v2 >> 3);
                                    const int32_t d8 = bayer[x & 3] >> 2;
                                    batch.dith[n] = static_cast<int16_t>(d8);
                                    batch.depth[n] = static_cast<int16_t>(d);
                                    batch.zp[n] = static_cast<int32_t>(reinterpret_cast<intptr_t>(zz));
                                    batch.fp[n] = static_cast<int32_t>(reinterpret_cast<intptr_t>(ff));
                                    if (fogF8 > 0)
                                    {
                                        batch.fkeep[n] = fogKeep;
                                        batch.fr[n] = static_cast<int16_t>(fogR + d8);
                                        batch.fg[n] = static_cast<int16_t>(fogG + d8);
                                        batch.fb[n] = static_cast<int16_t>(fogB + d8);
                                        batch.fog = 1;
                                    }
                                    else if (unlikely(batch.fog))
                                    {
                                        batch.fkeep[n] = 256;
                                        batch.fr[n] = batch.fg[n] = batch.fb[n] = 0;
                                    }
                                    if (++n == 8)
                                    {
                                        batch.count = 8;
                                        Simd::phongBatch(batch);
                                        n = 0;
                                    }
                                }
                                depth += zx;
                                v0 += g0;
                                v1 += g1;
                                v2 += g2;
                            }
                        }
                        xl += dxl;
                        xr += dxr;
                        zr += pl.zy;
                        r0 += pl.gy[0];
                        r1 += pl.gy[1];
                        r2 += pl.gy[2];
                    }
                    rows = half == 0 ? e.rows2 : 0;
                    if (!rows)
                        break;
                    xl = e.xl2;
                    xr = e.xr2;
                    dxl = e.dxl2;
                    dxr = e.dxr2;
                }
                batch.count = n;
                if (batch.count && !dst.batch)
                {
                    Simd::phongBatch(batch);
                    batch.count = 0;
                }
                return true;
            }
#endif
            PIP3D_NOINLINE bool drawAffine(const PhongTarget &dst, uint16_t *zb, const Vtx<3> *a, const Vtx<3> *b,
                                           const Vtx<3> *c, const SK::PixelEnv &env) noexcept
            {
                Planes<float, 3> pl;
                const int res = setupPlanes(pl, a, b, c, dst.cfg->height);
                if (res != EDGE_DRAW)
                    return res != EDGE_CULLED;
                runRows(pl, zb, dst.frame, *dst.cfg,
                        [&](const float *v, uint16_t d, int32_t bayer, uint16_t *z, uint16_t *f) {
                            *z = d;
                            *f = SK::pixelF(env, v[0], v[1], v[2], bayer);
                        });
                return true;
            }
        }

#if PIP3D_SIMD
        void initFullBatch(Simd::PhongFullBatch &batch, const SK::PixelEnv &env) noexcept
        {
            batch.kc = &env.full;
            batch.vk = &Simd::phongVec;
            batch.gk = &Simd::gouraudConst;
            batch.count = 0;
            batch.spec = 0;
        }

        namespace
        {
            template <int N>
            PIP3D_NOINLINE bool drawFullBatched(const PhongTarget &dst, const Vector3 &p0, const Vector3 &p1,
                                                const Vector3 &p2, const SK::PixelEnv &env, float (*attr)[13], bool spec,
                                                const Vector3 &view, uint16_t *zb, Simd::PhongFullBatch &batch) noexcept
            {
                Simd::PhongTri t;
                for (int i = 0; i < 24; ++i)
                {
                    t.q[i] = 0;
                    t.gx[i] = 0;
                    t.gy[i] = 0;
                }
                int slot[N];
                for (int i = 0; i < 3; ++i)
                    slot[i] = i;
                int p = 3;
                for (int l = 0; l < env.count; ++l)
                {
                    const int base = 3 + 7 * l;
                    if (env.point[l])
                    {
                        slot[p] = base;
                        slot[p + 1] = base + 1;
                        slot[p + 2] = base + 2;
                        slot[p + 3] = base + 3;
                        for (int v = 0; v < 3; ++v)
                            attr[v][p + 3] *= 0.5f;
                        p += 4;
                    }
                    else
                    {
                        t.q[base] = (env.lx[l] >> 1) << 3;
                        t.q[base + 1] = (env.ly[l] >> 1) << 3;
                        t.q[base + 2] = (env.lz[l] >> 1) << 3;
                        t.q[base + 3] = env.a[l] << 3;
                    }
                    if (spec)
                    {
                        slot[p] = base + 4;
                        slot[p + 1] = base + 5;
                        slot[p + 2] = base + 6;
                        p += 3;
                    }
                }
                for (int i = p; i < N; ++i)
                    slot[i] = 23;
                t.q[17] = static_cast<int32_t>(view.x * 8192.0f) << 3;
                t.q[18] = static_cast<int32_t>(view.y * 8192.0f) << 3;
                t.q[19] = static_cast<int32_t>(view.z * 8192.0f) << 3;

                Vtx<N> v[3];
                const Vector3 *const sp[3] = {&p0, &p1, &p2};
                for (int i = 0; i < 3; ++i)
                {
                    v[i].x = sp[i]->x;
                    v[i].y = sp[i]->y - dst.bandTop;
                    v[i].z = sp[i]->z;
                    for (int k = 0; k < N; ++k)
                        v[i].a[k] = attr[i][k];
                }
                const Vtx<N> *a = &v[0], *b = &v[1], *c = &v[2];
                sort3(a, b, c);

                Planes<int32_t, N> pl;
                const DisplayConfig &cfg = *dst.cfg;
                const int res = setupPlanes(pl, a, b, c, cfg.height);
                if (res != EDGE_DRAW)
                    return res != EDGE_CULLED;

                const TriEdges &e = pl.e;
                int32_t xs0 = e.xl >> 16;
                if (xs0 < cfg.minX)
                    xs0 = cfg.minX;
                for (int i = 0; i < N; ++i)
                {
                    const int k = slot[i];
                    t.gx[k] = pl.gx[i];
                    t.gy[k] = pl.gy[i];
                    t.q[k] = pl.row[i] + pl.gx[i] * xs0;
                }
                const int32_t stride = cfg.rowPixels();
                t.zrow = pl.zrow;
                t.zx = pl.zx;
                t.zy = pl.zy;
                t.xl = e.xl;
                t.xr = e.xr;
                t.dxl = e.dxl;
                t.dxr = e.dxr;
                t.rows = e.rows;
                t.xl2 = e.xl2;
                t.xr2 = e.xr2;
                t.dxl2 = e.dxl2;
                t.dxr2 = e.dxr2;
                t.rows2 = e.rows2;
                t.minX = cfg.minX;
                t.maxX = cfg.width - 1;
                t.zrowp = zb + static_cast<size_t>(e.from0) * stride;
                t.delta = static_cast<int32_t>(reinterpret_cast<intptr_t>(dst.frame) - reinterpret_cast<intptr_t>(zb));
                t.rowBytes = stride * 2;
                t.xcur = xs0;
                t.bayer = &kDitherMatrix10[0][0];
                t.bayerp = ditherRow10(e.from0);
                t.batch = &batch;
                t.spec = spec ? 1 : 0;
                Simd::phongTri(t);
                return true;
            }

            template <int N>
            PIP3D_NOINLINE bool drawFullLocal(const PhongTarget &dst, const Vector3 &p0, const Vector3 &p1,
                                              const Vector3 &p2, const SK::PixelEnv &env, float (*attr)[13], bool spec,
                                              const Vector3 &view, uint16_t *zb) noexcept
            {
                Simd::PhongFullBatch local;
                initFullBatch(local, env);
                const bool ok = drawFullBatched<N>(dst, p0, p1, p2, env, attr, spec, view, zb, local);
                if (local.count)
                    Simd::phongFull(local);
                return ok;
            }

            template <int N>
            PIP3D_FORCE_INLINE bool drawFullPick(const PhongTarget &dst, const Vector3 &p0, const Vector3 &p1,
                                                 const Vector3 &p2, const SK::PixelEnv &env, float (*attr)[13], bool spec,
                                                 const Vector3 &view, uint16_t *zb) noexcept
            {
                if (likely(dst.fbatch != nullptr))
                    return drawFullBatched<N>(dst, p0, p1, p2, env, attr, spec, view, zb, *dst.fbatch);
                return drawFullLocal<N>(dst, p0, p1, p2, env, attr, spec, view, zb);
            }

            bool drawFullSimd(const PhongTarget &dst, const Vector3 &p0, const Vector3 &p1, const Vector3 &p2,
                              const SK::PixelEnv &env, float (*attr)[13], int attrs, bool spec, const Vector3 &view,
                              uint16_t *zb) noexcept
            {
                if (attrs <= 3)
                    return drawFullPick<3>(dst, p0, p1, p2, env, attr, spec, view, zb);
                if (attrs <= 7)
                    return drawFullPick<7>(dst, p0, p1, p2, env, attr, spec, view, zb);
                if (attrs <= 10)
                    return drawFullPick<10>(dst, p0, p1, p2, env, attr, spec, view, zb);
                return drawFullPick<13>(dst, p0, p1, p2, env, attr, spec, view, zb);
            }
        }
#endif

        bool fillPhongTableExact(const PhongTarget &dst, const Vector3 &p0, const Vector3 &p1, const Vector3 &p2,
                                 const float (*normal)[3], const SK::PixelEnv &env) noexcept
        {
            if (unlikely(!dst.frame || !dst.zbuf))
                return true;
            uint16_t *const zb = dst.zbuf->data();
            if (unlikely(!zb))
                return true;

            const float zMax = max3(p0.z, p1.z, p2.z);
            if (unlikely(!(zMax > 1e-3f)))
                return false;
            const float s = fastReciprocal(zMax);

            const float k0 = p0.z * s, k1 = p1.z * s, k2 = p2.z * s;
            const Vtx<3> v0{p0.x, p0.y - dst.bandTop, p0.z, {normal[0][0] * k0, normal[0][1] * k0, normal[0][2] * k0}};
            const Vtx<3> v1{p1.x, p1.y - dst.bandTop, p1.z, {normal[1][0] * k1, normal[1][1] * k1, normal[1][2] * k1}};
            const Vtx<3> v2{p2.x, p2.y - dst.bandTop, p2.z, {normal[2][0] * k2, normal[2][1] * k2, normal[2][2] * k2}};
            const Vtx<3> *a = &v0, *b = &v1, *c = &v2;
            sort3(a, b, c);

            FogMix fog;
            if (fogAbort(fog, p0, p1, p2, dst))
                return true;

            Planes<float, 3> pl;
            const int res = setupPlanes(pl, a, b, c, dst.cfg->height);
            if (res != EDGE_DRAW)
                return res != EDGE_CULLED;

            const bool fogOn = fog.on;
            runRows(pl, zb, dst.frame, *dst.cfg,
                    [&](const float *v, uint16_t code, int32_t bayer, uint16_t *z, uint16_t *f) {
                        *z = code;
                        uint16_t out = SK::pixelExact(env, v[0], v[1], v[2], bayer);
                        if (unlikely(fogOn))
                            out = fog.blend8(out, fog.level8(fogDepthOfCode(code)), static_cast<uint32_t>(bayer) >> 2);
                        *f = out;
                    });
            return true;
        }

        PIP3D_NOINLINE static bool splitPhongTable(const PhongTarget &dst, const Vector3 &p0, const Vector3 &p1,
                                                   const Vector3 &p2, const float (*normal)[3],
                                                   const SK::PixelEnv &env) noexcept
        {
            struct V
            {
                float x, y, z, n[3];
            };
            const V in[3] = {{p0.x, p0.y, p0.z, {normal[0][0], normal[0][1], normal[0][2]}},
                             {p1.x, p1.y, p1.z, {normal[1][0], normal[1][1], normal[1][2]}},
                             {p2.x, p2.y, p2.z, {normal[2][0], normal[2][1], normal[2][2]}}};
            return zSplit<V, 3>(in[0], in[1], in[2], [&](const V &a, const V &b, const V &c) {
                const float n[3][3] = {{a.n[0], a.n[1], a.n[2]}, {b.n[0], b.n[1], b.n[2]}, {c.n[0], c.n[1], c.n[2]}};
                return fillPhongTable(dst, Vector3(a.x, a.y, a.z), Vector3(b.x, b.y, b.z), Vector3(c.x, c.y, c.z), n, env);
            });
        }

        bool PIP3D_IRAM_LIT fillPhongTable(const PhongTarget &dst, const Vector3 &p0, const Vector3 &p1,
                                           const Vector3 &p2, const float (*normal)[3], const SK::PixelEnv &env) noexcept
        {
            if (unlikely(!dst.frame || !dst.zbuf))
                return true;
            if (unlikely(zMapOf(p0.z, p1.z, p2.z).exact))
                return splitPhongTable(dst, p0, p1, p2, normal, env);
            uint16_t *const zb = dst.zbuf->data();
            if (unlikely(!zb))
                return true;

            const float zMin = min3(p0.z, p1.z, p2.z);
            const float zMax = max3(p0.z, p1.z, p2.z);
            const float (*const n)[3] = normal;
            const float d01 = n[0][0] * n[1][0] + n[0][1] * n[1][1] + n[0][2] * n[1][2];
            const float d12 = n[1][0] * n[2][0] + n[1][1] * n[2][1] + n[1][2] * n[2][2];
            const float d20 = n[2][0] * n[0][0] + n[2][1] * n[0][1] + n[2][2] * n[0][2];
            const int fogLevel = fogLevelOf(p0.z, p1.z, p2.z);
#if PIP3D_SIMD
            const bool fogOk = fogLevel == 0 || (fogLevel > 0 && env.simdOk);
#else
            const bool fogOk = fogLevel == 0;
#endif
            if (unlikely(!(zMin > 1e-3f && zMax <= kAffineDepth * zMin) || min3(d01, d12, d20) < kAffineDot || !fogOk))
                return fillPhongTableExact(dst, p0, p1, p2, normal, env);

            const Vtx<3> v0{p0.x, p0.y - dst.bandTop, p0.z, {n[0][0], n[0][1], n[0][2]}};
            const Vtx<3> v1{p1.x, p1.y - dst.bandTop, p1.z, {n[1][0], n[1][1], n[1][2]}};
            const Vtx<3> v2{p2.x, p2.y - dst.bandTop, p2.z, {n[2][0], n[2][1], n[2][2]}};
            const Vtx<3> *a = &v0, *b = &v1, *c = &v2;
            sort3(a, b, c);

#if PIP3D_SIMD
            if (likely(env.simdOk))
                return drawBatched(dst, zb, a, b, c, env, fogLevel);
#endif
            return drawAffine(dst, zb, a, b, c, env);
        }

        bool fillPhongFullExact(const PhongTarget &dst, const Vector3 &p0, const Vector3 &p1, const Vector3 &p2,
                                const PhongFace &f) noexcept
        {
            if (unlikely(!dst.frame || !dst.zbuf))
                return true;
            uint16_t *const zb = dst.zbuf->data();
            if (unlikely(!zb))
                return true;

            const float zMax = max3(p0.z, p1.z, p2.z);
            if (unlikely(!(zMax > 1e-3f)))
                return false;
            const float s = fastReciprocal(zMax);

            const Vector3 *const sp[3] = {&p0, &p1, &p2};
            Vtx<6> v[3];
            for (int i = 0; i < 3; ++i)
            {
                const float k = sp[i]->z * s;
                v[i].x = sp[i]->x;
                v[i].y = sp[i]->y - dst.bandTop;
                v[i].z = sp[i]->z;
                v[i].a[0] = f.world[i].x * k;
                v[i].a[1] = f.world[i].y * k;
                v[i].a[2] = f.world[i].z * k;
                v[i].a[3] = f.normal[i].x * k;
                v[i].a[4] = f.normal[i].y * k;
                v[i].a[5] = f.normal[i].z * k;
            }
            const Vtx<6> *a = &v[0], *b = &v[1], *c = &v[2];
            sort3(a, b, c);

            FogMix fog;
            if (fogAbort(fog, p0, p1, p2, dst))
                return true;

            Planes<float, 6> pl;
            const int res = setupPlanes(pl, a, b, c, dst.cfg->height);
            if (res != EDGE_DRAW)
                return res != EDGE_CULLED;

            const bool fogOn = fog.on;
            runRows(pl, zb, dst.frame, *dst.cfg,
                    [&](const float *q, uint16_t code, int32_t bayer, uint16_t *z, uint16_t *out565) {
                        *z = code;
                        const float inv = fastReciprocal(zOfCode(code) * s);
                        float nx = q[3], ny = q[4], nz = q[5];
                        const float nk = fastInvSqrt(nx * nx + ny * ny + nz * nz + 1e-20f);
                        nx *= nk;
                        ny *= nk;
                        nz *= nk;

                        float r, g, bl;
                        SK::light(Vector3(q[0] * inv, q[1] * inv, q[2] * inv), Vector3(nx, ny, nz), f.camPos,
                                  f.lights, f.lightCount, f.r, f.g, f.b, r, g, bl);
                        const int32_t ir = clamp((static_cast<int32_t>(r * 31744.0f) + bayer) >> 10, 0, 31);
                        const int32_t ig = clamp((static_cast<int32_t>(g * 64512.0f) + bayer) >> 10, 0, 63);
                        const int32_t ib = clamp((static_cast<int32_t>(bl * 31744.0f) + bayer) >> 10, 0, 31);
                        uint16_t out = static_cast<uint16_t>((ir << 11) | (ig << 5) | ib);
                        if (unlikely(fogOn))
                            out = fog.blend8(out, fog.level8(fogDepthOfCode(code)), static_cast<uint32_t>(bayer) >> 2);
                        *out565 = out;
                    });
            return true;
        }

        PIP3D_NOINLINE static bool drawFullScalar(const PhongTarget &dst, const Vector3 &p0, const Vector3 &p1,
                                                  const Vector3 &p2, const SK::PixelEnv &shared, const float (*attr)[13],
                                                  int attrs, bool spec, const Vector3 &view, uint16_t *zb) noexcept
        {
            SK::PixelEnv env = shared;
            env.useSpec = spec;
            SK::setView(env, view.x, view.y, view.z);
            if (attrs <= 3)
                return drawFull<3>(dst, p0, p1, p2, env, attr, zb);
            if (attrs <= 6)
                return drawFull<6>(dst, p0, p1, p2, env, attr, zb);
            if (attrs <= 10)
                return drawFull<10>(dst, p0, p1, p2, env, attr, zb);
            return drawFull<13>(dst, p0, p1, p2, env, attr, zb);
        }

        PIP3D_NOINLINE static bool splitPhongFull(const PhongTarget &dst, const Vector3 &p0, const Vector3 &p1,
                                                  const Vector3 &p2, const PhongFace &f,
                                                  const SK::PixelEnv *shared) noexcept
        {
            struct V
            {
                float x, y, z, w[3], n[3];
            };
            const Vector3 *const sp[3] = {&p0, &p1, &p2};
            V in[3];
            for (int i = 0; i < 3; ++i)
                in[i] = {sp[i]->x, sp[i]->y, sp[i]->z, {f.world[i].x, f.world[i].y, f.world[i].z}, {f.normal[i].x, f.normal[i].y, f.normal[i].z}};
            return zSplit<V, 6>(in[0], in[1], in[2], [&](const V &a, const V &b, const V &c) {
                PhongFace g = f;
                const V *const q[3] = {&a, &b, &c};
                for (int i = 0; i < 3; ++i)
                {
                    g.world[i] = Vector3(q[i]->w[0], q[i]->w[1], q[i]->w[2]);
                    g.normal[i] = Vector3(q[i]->n[0], q[i]->n[1], q[i]->n[2]);
                }
                return fillPhongFull(dst, Vector3(a.x, a.y, a.z), Vector3(b.x, b.y, b.z),
                                     Vector3(c.x, c.y, c.z), g, shared);
            });
        }

        bool fillPhongFull(const PhongTarget &dst, const Vector3 &p0, const Vector3 &p1, const Vector3 &p2,
                           const PhongFace &f, const SK::PixelEnv *shared) noexcept
        {
            if (unlikely(zMapOf(p0.z, p1.z, p2.z).exact))
                return splitPhongFull(dst, p0, p1, p2, f, shared);
            if (unlikely(!shared || f.lightCount > 2 || !SK::tables() ||
                         (SK::viewTerms() && !SK::view()) || !fogClear(p0.z, p1.z, p2.z) || !dst.frame || !dst.zbuf ||
                         !dst.zbuf->data() || !smallFace(p0, p1, p2, f.normal)))
                return fillPhongFullExact(dst, p0, p1, p2, f);

            Vector3 view(0.0f, 0.0f, 0.0f);
            const bool spec = SK::specMaybe(f.world, f.normal, f.camPos, f.lights, f.lightCount, view);
            const int attrs = SK::affineAttrs(f.lights, f.lightCount, spec);
            if (unlikely(attrs > 13))
                return fillPhongFullExact(dst, p0, p1, p2, f);

            float attr[3][13] = {};
            for (int i = 0; i < 3; ++i)
                SK::affineVertex(f.world[i], f.normal[i], f.camPos, f.lights, f.lightCount, spec, attr[i]);

            uint16_t *const zb = dst.zbuf->data();
#if PIP3D_SIMD
            if (likely(shared->fullOk))
                return drawFullSimd(dst, p0, p1, p2, *shared, attr, attrs, spec, view, zb);
#endif
            return drawFullScalar(dst, p0, p1, p2, *shared, attr, attrs, spec, view, zb);
        }
    }
}
