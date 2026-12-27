#include <cmath>
#include <cstddef>

#include "Math/FastMath.hpp"
#include "Math/Vector.hpp"
#include "Rendering/Lighting/Fog.hpp"
#include "Rendering/Rasterizer/Solid.hpp"
#include "Resources/CubeMap.hpp"
#include "Rendering/Rasterizer/Textured/Shared.hpp"

namespace pip3D
{
    namespace Rasterizer
    {
        namespace detail
        {
            namespace
            {
                constexpr int kEnvChunk = 16;
                struct InvTable
                {
                    float v[kEnvChunk + 1];
                    constexpr InvTable() : v()
                    {
                        v[0] = 0.0f;
                        for (int i = 1; i <= kEnvChunk; ++i)
                            v[i] = 1.0f / static_cast<float>(i);
                    }
                };
                constexpr InvTable kInvTable;

                struct EnvPoint
                {
                    int face;
                    int32_t u, v;
                };

                struct EnvPlanes
                {
                    float xr, xgx, xgy;
                    float yr, ygx, ygy;
                    float zr, zgx, zgy;
                };

                struct PosPlanes
                {
                    float xr, xgx, xgy;
                    float yr, ygx, ygy;
                    float zr, zgx, zgy;
                };

                PIP3D_FORCE_INLINE EnvPoint envPoint(float x, float y, float z, float span) noexcept
                {
                    const CubeHit h = cubeLookup(x, y, z);
                    float s = h.s, t = h.t;
                    s = s > 0.0f ? (s < 1.0f ? s : 1.0f) : 0.0f;
                    t = t > 0.0f ? (t < 1.0f ? t : 1.0f) : 0.0f;
                    const int32_t last = static_cast<int32_t>(span) - 1;
                    const int32_t u = static_cast<int32_t>(s * span), v = static_cast<int32_t>(t * span);
                    return {h.face, u < last ? u : last, v < last ? v : last};
                }

                template <int Fg, bool Add>
                SpanFn envSpan(int sh) noexcept
                {
                    if (Add)
                        return &span<kFlat, Fg, true>;
                    return sh == kWhite ? &span<kWhite, Fg, false> : &span<kFlat, Fg, false>;
                }

                SpanFn pickEnvSpan(int sh, int fog, bool add) noexcept
                {
                    if (fog == kFogOff)
                        return add ? envSpan<kFogOff, true>(sh) : envSpan<kFogOff, false>(sh);
                    if (fog == kFogPerPixel)
                        return add ? envSpan<kFogPerPixel, true>(sh) : envSpan<kFogPerPixel, false>(sh);
                    return add ? envSpan<kFogStipple, true>(sh) : envSpan<kFogStipple, false>(sh);
                }
            }

            struct EnvDraw
            {
                static bool fill(const TexBrush &c, const EnvVertex &a, const EnvVertex &b, const EnvVertex &d,
                                 const EnvShade &shade) noexcept;
            };

            bool EnvDraw::fill(const TexBrush &c, const EnvVertex &a, const EnvVertex &b, const EnvVertex &d,
                               const EnvShade &shade) noexcept
            {
                if (unlikely(!c.surf_.frame || !c.surf_.zb))
                    return false;
                if (absf((a.x - d.x) * (b.y - d.y) - (a.y - d.y) * (b.x - d.x)) < 1e-6f)
                    return false;

                TexLight light;
                const uint32_t wr = static_cast<uint32_t>(clamp(shade.wr, 0.0f, 1.0f) * kWhiteR + 0.5f);
                const uint32_t wg = static_cast<uint32_t>(clamp(shade.wg, 0.0f, 1.0f) * kWhiteG + 0.5f);
                const uint32_t wb = static_cast<uint32_t>(clamp(shade.wb, 0.0f, 1.0f) * kWhiteB + 0.5f);
                if (wr != kWhiteR || wg != kWhiteG || wb != kWhiteB)
                {
                    light.mode = kFlat;
                    light.wr = wr;
                    light.wg = wg;
                    light.wb = wb;
                }
                const bool add = shade.add != 0;
                if (add)
                    light.mode = kFlat;

                int fogLevel = 0;
                if (c.surf_.fog.on)
                {
                    const float ext = maxf(maxf(a.x, maxf(b.x, d.x)) - minf(a.x, minf(b.x, d.x)),
                                           maxf(a.y, maxf(b.y, d.y)) - minf(a.y, minf(b.y, d.y)));
                    const int level = fogFaceLevel(c.surf_.fog, a.z, b.z, d.z, ext <= kFogTinySize, 4);
                    if (level == static_cast<int>(kFogFull))
                    {
                        fogFillSolid(c.surf_.fog, Vector3(a.x, a.y, a.z), Vector3(b.x, b.y, b.z),
                                     Vector3(d.x, d.y, d.z), c.bandTop_, c.surf_.frame, c.zbuf_, *c.cfg_);
                        return true;
                    }
                    fogLevel = level;
                }

                TexTri<EnvVertex> e;
                if (!TexCore::edges(c, a, b, d, e))
                    return true;
                const TriJob &g = c.st_->tri;
                const EnvVertex *p0 = e.p0, *p1 = e.p1, *p2 = e.p2;

                EnvPlanes pl;
                pl.xr = e.pl.at(p0->rx * p0->z, p1->rx * p1->z, p2->rx * p2->z, pl.xgx, pl.xgy);
                pl.yr = e.pl.at(p0->ry * p0->z, p1->ry * p1->z, p2->ry * p2->z, pl.ygx, pl.ygy);
                pl.zr = e.pl.at(p0->rz * p0->z, p1->rz * p1->z, p2->rz * p2->z, pl.zgx, pl.zgy);

                const CubeMap *const box = shade.map;
                PosPlanes pp3;
                if (box)
                {
                    pp3.xr = e.pl.at(p0->px * p0->z, p1->px * p1->z, p2->px * p2->z, pp3.xgx, pp3.xgy);
                    pp3.yr = e.pl.at(p0->py * p0->z, p1->py * p1->z, p2->py * p2->z, pp3.ygx, pp3.ygy);
                    pp3.zr = e.pl.at(p0->pz * p0->z, p1->pz * p1->z, p2->pz * p2->z, pp3.zgx, pp3.zgy);
                }

                const uint32_t su = c.su_, sv = c.su_;
                const float span = static_cast<float>(1u << su) * 65536.0f;
                const size_t faceStride = static_cast<size_t>(1u) << (su + su);
                const uint16_t *const data = c.lvlData_[0];
                const uint32_t vs = su + sv > 16 ? 16 - sv : su;

#if PIP3D_SIMD
                const bool useSimd = c.simd_ && !add && su >= 1 && (su + sv) <= 16;
                TexState &st = *c.st_;
                Job &job = st.job;
                int jobSu = -1;
                if (useSimd)
                {
                    TexCore::bindJob(c);
                    jobDepth(job, g.dz);
                    jobShade(job, light);
                    job.fogOn = fogLevel != 0;
                    job.dzdy = 0;
                    job.duy = job.dvy = 0;
                    job.dxl = job.dxr = 0;
                    job.zEnd2 = 0;
                }
#else
                constexpr bool useSimd = false;
#endif
                const SpanFn fn = pickEnvSpan(light.mode, fogLevel == 0 ? kFogOff : (fogLevel < 0 ? kFogPerPixel : kFogStipple), add);
                Run pa;
                pa.dz = g.dz;
                pa.wr = light.wr;
                pa.wg = light.wg;
                pa.wb = light.wb;
                pa.add = shade.add;
                pa.dlr = pa.dlg = pa.dlb = 0;
                pa.lr = pa.lg = pa.lb = 0;
                pa.fog = c.surf_.fog;
                pa.fogLevel = static_cast<uint32_t>(fogLevel);

                const int32_t maxX = g.maxX;
                const int32_t minX = g.minX;
                const int surfaceMax = static_cast<int>(g.rowBytes >> 1) - 1;
                const float frx = static_cast<float>(e.rx);
                int32_t zrowY = g.zrow;
                int32_t xl = g.xl, xr = g.xr, dxl = g.dxl, dxr = g.dxr;
                intptr_t zEnd = g.zEnd;
                intptr_t zp = g.zp;
                const intptr_t rowBytes = g.rowBytes;
                int y = g.row0;
                for (;;)
                {
                    for (; zp != zEnd; zp += rowBytes, ++y)
                    {
                        const int first = (xl >> 16) > 0 ? (xl >> 16) : 0;
                        const int last = (xr >> 16) < surfaceMax ? (xr >> 16) : surfaceMax;
                        const int xs = first > minX ? first : minX;
                        const int xe = last < maxX ? last : maxX;
                        xl += dxl;
                        xr += dxr;
                        const int32_t zrowHere = zrowY;
                        zrowY += g.dzy;
                        if (xs > xe)
                            continue;
                        {
                            const uint16_t *const zr = reinterpret_cast<const uint16_t *>(zp);
                            int32_t zz = zrowHere + g.dz * xs;
                            int x = xs;
                            while (x <= xe && static_cast<uint16_t>(zz >> kZDepthShift) <= (zr[x] & kZDepthMask))
                            {
                                zz += g.dz;
                                ++x;
                            }
                            if (x > xe)
                                continue;
                        }

                        const float dyr = static_cast<float>(y - e.ry);
                        const float xB = pl.xr + pl.xgy * dyr - pl.xgx * frx;
                        const float yB = pl.yr + pl.ygy * dyr - pl.ygx * frx;
                        const float zB = pl.zr + pl.zgy * dyr - pl.zgx * frx;
                        const float wB = e.zr + e.zgy * dyr - e.zgx * frx;
                        float qx = 0.0f, qy = 0.0f, qz = 0.0f;
                        if (box)
                        {
                            qx = pp3.xr + pp3.xgy * dyr - pp3.xgx * frx;
                            qy = pp3.yr + pp3.ygy * dyr - pp3.ygx * frx;
                            qz = pp3.zr + pp3.zgy * dyr - pp3.zgx * frx;
                        }
                        auto lookup = [&](int px) -> EnvPoint {
                            const float fx = static_cast<float>(px);
                            float rx = xB + pl.xgx * fx, ry = yB + pl.ygx * fx, rz = zB + pl.zgx * fx;
                            if (box)
                            {
                                const float inv = fastReciprocal(wB + e.zgx * fx);
                                rx *= inv;
                                ry *= inv;
                                rz *= inv;
                                cubeProject(box->box, (qx + pp3.xgx * fx) * inv, (qy + pp3.ygx * fx) * inv,
                                            (qz + pp3.zgx * fx) * inv, rx, ry, rz);
                            }
                            return envPoint(rx, ry, rz, span);
                        };

                        auto emit = [&](int cs, int n, const EnvPoint &q0, const EnvPoint &q1) {
                            if (cs > xe || cs + n <= xs)
                                return;
                            const float inv = kInvTable.v[n];
                            const int32_t du = static_cast<int32_t>(static_cast<float>(q1.u - q0.u) * inv);
                            const int32_t dv = static_cast<int32_t>(static_cast<float>(q1.v - q0.v) * inv);
                            const uint16_t *const faceData = data + static_cast<size_t>(q0.face) * faceStride;
                            const int32_t adu = du < 0 ? -du : du, adv = dv < 0 ? -dv : dv;
#if PIP3D_SIMD
                            if (useSimd && n >= kSimdMinChunk && (adu > adv ? adu : adv) < (30 << 16))
                            {
                                if (static_cast<int>(su) != jobSu)
                                {
                                    jobTexture(job, st.kc, faceData, su, sv);
                                    jobSu = static_cast<int>(su);
                                }
                                else
                                    job.tex = reinterpret_cast<uintptr_t>(faceData);
                                jobStep(job, du, dv);
                                job.zp = zp;
                                job.zEnd = zp + rowBytes;
                                job.xl = cs << 16;
                                job.xr = (cs + n - 1) << 16;
                                job.zrow = zrowHere;
                                jobFogRow(job, y);
                                job.urow = q0.u - du * cs;
                                job.vrow = q0.v - dv * cs;
                                Simd::texRows(&job);
                                return;
                            }
#endif
                            const int lo = cs > xs ? cs : xs;
                            const int hi = cs + n - 1 < xe ? cs + n - 1 : xe;
                            pa.fb = reinterpret_cast<uint16_t *>(zp + g.delta) + lo;
                            pa.zb = reinterpret_cast<uint16_t *>(zp) + lo;
                            pa.x = static_cast<uint32_t>(lo);
                            pa.y = static_cast<uint32_t>(y);
                            pa.n = hi - lo + 1;
                            pa.z = zrowHere + g.dz * lo;
                            pa.u = q0.u + du * (lo - cs);
                            pa.v = static_cast<int32_t>(static_cast<uint32_t>(q0.v + dv * (lo - cs)) << vs);
                            pa.du = du;
                            pa.dv = static_cast<int32_t>(static_cast<uint32_t>(dv) << vs);
                            pa.data = faceData;
                            pa.mu = (1u << su) - 1u;
                            pa.mvs = ((1u << sv) - 1u) << vs;
                            pa.sx = su - vs;
                            fn(pa);
                        };

                        auto split = [&](auto &&self, int cs, int n, const EnvPoint &q0, const EnvPoint &q1) -> void {
                            if (q0.face == q1.face)
                            {
                                emit(cs, n, q0, q1);
                                return;
                            }
                            if (n <= 1)
                            {
                                emit(cs, 1, q0, q0);
                                return;
                            }
                            const int h = n >> 1;
                            const EnvPoint m = lookup(cs + h);
                            self(self, cs, h, q0, m);
                            self(self, cs + h, n - h, m, q1);
                        };

                        int cs = first;
                        const int second = (first + kEnvChunk) & ~7;
                        if (xs >= second)
                            cs = second + ((xs - second) & ~(kEnvChunk - 1));
                        EnvPoint q0 = lookup(cs);
                        while (cs <= xe)
                        {
                            int next = (cs + kEnvChunk) & ~7;
                            if (next > last + 1)
                                next = last + 1;
                            const EnvPoint q1 = lookup(next);
                            split(split, cs, next - cs, q0, q1);
                            cs = next;
                            q0 = q1;
                        }
                    }
                    if (zEnd == g.zEnd2 || g.zEnd2 == 0)
                        break;
                    zEnd = g.zEnd2;
                    xl = g.xl2;
                    xr = g.xr2;
                    dxl = g.dxl2;
                    dxr = g.dxr2;
                }
                return true;
            }
        }

        bool TexBrush::fillEnv(const detail::EnvVertex &a, const detail::EnvVertex &b, const detail::EnvVertex &c,
                               const detail::EnvShade &shade) const noexcept
        {
            const ZMap zm = zMapOf(a.z, b.z, c.z);
            if (unlikely(!st_))
                return false;
            if (unlikely(zm.exact))
                return zSplit<detail::EnvVertex, 6>(a, b, c, [&](const detail::EnvVertex &x, const detail::EnvVertex &y, const detail::EnvVertex &z) { return fillEnv(x, y, z, shade); });
            st_->zm = zm;
            return detail::EnvDraw::fill(*this, a, b, c, shade);
        }
    }
}
