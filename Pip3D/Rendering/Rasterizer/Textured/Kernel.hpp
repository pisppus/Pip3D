#pragma once

#include <cstddef>
#include <cstdint>

#include "Core/Platform.hpp"
#include "Math/Dither.hpp"
#include "Rendering/Buffers/ZBuffer.hpp"
#include "Rendering/Lighting/Fog.hpp"
#include "Rendering/Rasterizer/Textured/Spans.hpp"
#include "Rendering/Simd/Common/EdgeMasks.hpp"
#include "Rendering/Simd/Rasterizer/Persp.hpp"
#include "Rendering/Simd/Rasterizer/Texture.hpp"
#include "Rendering/Simd/Rasterizer/Triangle.hpp"

#if PIP3D_SIMD

namespace pip3D
{
    namespace Rasterizer
    {
        namespace detail
        {
            constexpr int kFrac = 6;
            constexpr int kChunkGroups = 8;

            struct alignas(16) LightJob
            {
                int16_t wv[3][8];
                int16_t rl[3][8];
                int16_t dwg[4];
                int16_t lw4[4];
                int16_t tmpw[4];
                int32_t lrow[3];
                int32_t lx[3];
                int32_t ly[3];
                int32_t pad;
                uint16_t lit[11][8];
            };

            struct alignas(16) Job
            {
                int32_t ramp0[4];
                int32_t ramp1[4];
                int16_t ru[8];
                int16_t rv[8];
                int16_t mu, mv;
                int32_t uvb;
                int32_t zbase;
                int16_t wm[4];
                LightJob *g;
                uintptr_t litTab;
                uintptr_t litP;
                int32_t dz8;
                int16_t du8, dv8;
                int32_t pad1[2];
                int16_t zspill[8];
                uint16_t hole[8];
                int16_t spill[8];
                int32_t light;
                uintptr_t tex;
                uintptr_t kc;
                uintptr_t tabL;
                uintptr_t tabR;
                uintptr_t ones;
                int32_t delta;
                uintptr_t ks;
                uintptr_t spillp;
                int32_t maxX;
                int32_t chunk;
                int32_t umask;
                int32_t vmask;
                intptr_t zp;
                int32_t rowBytes;
                intptr_t zEnd;
                intptr_t zEnd2;
                int32_t xl, xr, dxl, dxr;
                int32_t xl2, xr2, dxl2, dxr2;
                int32_t zrow, dzdy;
                int32_t urow, duy;
                int32_t vrow, dvy;
                int32_t dzdx, dux, dvx;
                int32_t ng, xa, ml, mr;
                int32_t minX;
                int32_t skew;

                int32_t fogOn;
                uintptr_t fogLevels;
                int32_t fogBlue, fogGreen, fogRed;
                int32_t fogRow;
                uintptr_t fogDither;
                int32_t fogRet;
                uint16_t fogRec[8];
                uint16_t fogK[9][8];
                uintptr_t lm;
                uint32_t fogKneeCode, fogFarQ16, fogKneeZ, fogNearMul;
            };

            struct alignas(16) LmJob
            {
                int16_t pvec[8], kvec[8];
                int16_t umax[8], vmax[8];
                uint16_t tileMask[8], fracMask[8];
                uint16_t tilesX[8], ones[8];
                uint16_t quadBit[8], valueMask[8], three[8];
                int16_t tmp[4];
                int16_t dus, dvs;
                int32_t gx, idx, xs, xe;
                int32_t urow, vrow, dux, dvx, duy, dvy;
                const uint32_t *tiles;
                const uint32_t *descs;
                const uint32_t *nodes;
                int32_t plain, base, pad[2];
                uint16_t cmask[3][8];
                uint16_t kmul[3][8];
                uint16_t corner[4][8];
                int16_t fx[8], fy[8];
                int16_t save[2][8];
                int16_t pts[3][8];
                uint16_t n0[8], n1[8], odd[8];
            };
            static_assert(kHole + PIP3D_TEX_HOLE_GAP == 0x10000, "the set-up kernel finds holes by this sum");
            static_assert(Simd::lmLayoutMatches<LmJob>(), "Simd::texRows expects this layout of LmJob");

            struct alignas(16) FrontCtx
            {
                const float *v0, *v1, *v2;
                float bandTop, texW, texH;
                int32_t height, maxLevel;
                float mipBias;
                intptr_t zRows;
                TriJob *job;
                float eps, half, c65536, zScale, inv256;
                int32_t leftBias, rightBias;
                float scratch[24];
                int32_t status;
                float levelScale[9];
                struct Level
                {
                    const uint16_t *data;
                    int32_t mu, mvs, su, sv;
                    int32_t pad[3];
                };
                Level level[9];
                int32_t skipPersp;
                float zEps, perspK, perspTol;
                int32_t scalarOk, simdOk;
                float minWidth;
                int32_t stepLimit;
                float zAdd;
            };
            static_assert(sizeof(FrontCtx::Level) == 32, "the kernel steps level[] by 32 bytes");

            static_assert(Simd::texLayoutMatches<Job, LightJob>(),
                          "Simd::texRows expects this layout of Job and LightJob");
            static_assert(Simd::texTriLayoutMatches<FrontCtx, TriJob, TexVertex>(),
                          "Simd::texTri expects this layout of FrontCtx, TriJob and TexVertex");

            struct alignas(16) KConst
            {
                uint16_t v[7][8];
                int32_t key;
            };

            alignas(16) inline const int16_t kKs[8] PIP3D_FAST_DATA = {0, 4096, 8192, 12288, 16384, 20480, 24576, 28672};

            alignas(16) inline const uint16_t kFogDitherVec[4][8] PIP3D_FAST_DATA = {
                {8, 136, 40, 168, 8, 136, 40, 168},
                {200, 72, 232, 104, 200, 72, 232, 104},
                {56, 184, 24, 152, 56, 184, 24, 152},
                {248, 120, 216, 88, 248, 120, 216, 88}};

            struct LitDither
            {
                alignas(16) uint16_t row[4][3][8];
                constexpr LitDither() : row()
                {
                    for (int y = 0; y < 4; ++y)
                        for (int x = 0; x < 8; ++x)
                        {
                            const uint16_t m = kDitherMatrix10[y][x];
                            row[y][0][x] = m;
                            row[y][1][x] = static_cast<uint16_t>(m >> 5);
                            row[y][2][x] = static_cast<uint16_t>(m >> 5);
                        }
                }
            };
            alignas(16) inline const LitDither kLitDither PIP3D_FAST_DATA{};

            PIP3D_FORCE_INLINE void fill8(uint16_t *dst, uint32_t value) noexcept
            {
                uint32_t *d = reinterpret_cast<uint32_t *>(dst);
                const uint32_t w = (value & 0xFFFFu) * 0x00010001u;
                d[0] = d[1] = d[2] = d[3] = w;
            }

            PIP3D_FORCE_INLINE void kconstSize(KConst &kc, uint32_t su, uint32_t sv) noexcept
            {
                const int32_t key = static_cast<int32_t>(su | (sv << 8));
                if (likely(kc.key == key))
                    return;
                fill8(kc.v[1], 1u << (13 - kFrac));
                fill8(kc.v[2], 1u << (su + 13 - kFrac));
                fill8(kc.v[3], (1u << (su - 1)) - 1u);
                fill8(kc.v[4], ((1u << sv) - 1u) << (su - 1));
                fill8(kc.v[5], 1u << kFrac);
                fill8(kc.v[6], 0xFF00u);
                kc.key = key;
            }

            struct TileConst
            {
                alignas(16) uint16_t v[9][8];
                int32_t key = -1;
            };

            PIP3D_FORCE_INLINE void tileSize(TileConst &tc, uint32_t su, uint32_t sv) noexcept
            {
                const int32_t key = static_cast<int32_t>(su | (sv << 8));
                if (likely(tc.key == key))
                    return;
                fill8(tc.v[0], 0x7FFFu);
                fill8(tc.v[1], 1u << (15 - kFrac));
                fill8(tc.v[2], ((1u << (su - 1)) - 1u) << 2);
                fill8(tc.v[3], 1u << (14 - kFrac));
                fill8(tc.v[4], 3u);
                fill8(tc.v[5], 1u << (su + 13 - kFrac));
                fill8(tc.v[6], ((1u << sv) - 4u) << (su - 1));
                fill8(tc.v[7], 1u << kFrac);
                fill8(tc.v[8], 0xFF00u);
                tc.key = key;
            }

            PIP3D_FORCE_INLINE void kconstInit(KConst &kc) noexcept
            {
                fill8(kc.v[0], 0x7FFFu);
                kc.key = -1;
            }

            PIP3D_FORCE_INLINE void jobFogRow(Job &job, int row) noexcept
            {
                job.fogRow = row & 3;
                if (job.fogOn)
                {
                    const uint32_t *t = reinterpret_cast<const uint32_t *>(kFogDitherVec[row & 3]);
                    for (int k = 1; k < 9; k += 3)
                    {
                        uint32_t *d = reinterpret_cast<uint32_t *>(job.fogK[k]);
                        d[0] = t[0];
                        d[1] = t[1];
                        d[2] = t[2];
                        d[3] = t[3];
                    }
                }
                if (job.light)
                {
                    LightJob &lj = *job.g;
                    for (int k = 0; k < 3; ++k)
                    {
                        const uint32_t *t = reinterpret_cast<const uint32_t *>(kLitDither.row[row & 3][k]);
                        uint32_t *d = reinterpret_cast<uint32_t *>(lj.lit[1 + 4 * k]);
                        d[0] = t[0];
                        d[1] = t[1];
                        d[2] = t[2];
                        d[3] = t[3];
                    }
                }
            }

            PIP3D_FORCE_INLINE void jobFog(Job &job, const FogMix &fog, int row) noexcept
            {
                const ZCurve &z = g_zCurve;
                job.fogKneeCode = z.kneeCodeI;
                job.fogFarQ16 = z.farQ16;
                job.fogKneeZ = z.kneeI;
                job.fogNearMul = z.nearMul;
                job.fogOn = 1;
                job.fogLevels = reinterpret_cast<uintptr_t>(fog.table8);
                job.fogBlue = fog.fb;
                job.fogGreen = fog.fg;
                job.fogRed = fog.fr;
                job.fogDither = reinterpret_cast<uintptr_t>(&kFogDitherVec[0][0]);
                fill8(job.fogK[0], 0x1Fu);
                fill8(job.fogK[2], 1u);
                fill8(job.fogK[3], 0x3Fu);
                fill8(job.fogK[5], 1u);
                fill8(job.fogK[6], 0x1Fu);
                fill8(job.fogK[8], 1u);
                jobFogRow(job, row);
            }

            template <typename State>
            PIP3D_FORCE_INLINE void jobBind(State &st, uint16_t *frame, uint16_t *zb, int32_t minX, int32_t width,
                                            int32_t stride) noexcept
            {
                Job &job = st.job;
                kconstInit(st.kc);
                fill8(job.hole, kHole);
                job.g = &st.lightJob;
                job.tabL = reinterpret_cast<uintptr_t>(&Simd::edgeMasks.left[0][0]);
                job.tabR = reinterpret_cast<uintptr_t>(&Simd::edgeMasks.right[0][0]);
                job.ones = job.tabL;
                job.delta = static_cast<int32_t>(reinterpret_cast<intptr_t>(frame) - reinterpret_cast<intptr_t>(zb));
                job.ks = reinterpret_cast<uintptr_t>(&kKs[0]);
                job.spillp = reinterpret_cast<uintptr_t>(&job.spill[0]);
                job.maxX = width - 1;
                job.minX = minX;
                job.skew = 0;
                job.rowBytes = stride * 2;
                job.kc = reinterpret_cast<uintptr_t>(&st.kc);
                job.fogOn = 0;
                job.lm = reinterpret_cast<uintptr_t>(&st.lmJob);
                lmConstInit(st.lmJob);
                LightJob &lj = st.lightJob;
                fill8(lj.lit[0], 0xF800u);
                fill8(lj.lit[2], 0x7C00u);
                fill8(lj.lit[3], 0x8000u);
                fill8(lj.lit[4], 0x07E0u);
                fill8(lj.lit[6], 0x07E0u);
                fill8(lj.lit[7], 0x001Fu);
                fill8(lj.lit[8], 0x8000u);
                fill8(lj.lit[10], 512u);
                job.litTab = reinterpret_cast<uintptr_t>(&kLitDither.row[0][0][0]);
                job.litP = reinterpret_cast<uintptr_t>(&lj.lit[0][0]);
            }

            PIP3D_FORCE_INLINE void jobDepth(Job &job, int32_t dzdx) noexcept
            {
                job.ramp0[0] = 0;
                job.ramp0[1] = dzdx;
                job.ramp0[2] = dzdx + dzdx;
                job.ramp0[3] = dzdx + dzdx + dzdx;
                const int32_t d4 = dzdx * 4;
                job.ramp1[0] = d4;
                job.ramp1[1] = d4 + dzdx;
                job.ramp1[2] = d4 + dzdx + dzdx;
                job.ramp1[3] = d4 + dzdx + dzdx + dzdx;
                job.dz8 = dzdx * 8;
                job.dzdx = dzdx;
            }

            PIP3D_FORCE_INLINE void jobShade(Job &job, const TexLight &l) noexcept
            {
                job.wm[0] = static_cast<int16_t>(l.wr);
                job.wm[1] = static_cast<int16_t>(l.wg);
                job.wm[2] = static_cast<int16_t>(l.wb);
                job.light = l.mode;
            }

            constexpr int32_t kMaxLightStep = 1 << 20;

            PIP3D_FORCE_INLINE bool lightFitsLanes(const int32_t *lx) noexcept
            {
                return lx[0] <= kMaxLightStep && lx[0] >= -kMaxLightStep && lx[1] <= kMaxLightStep &&
                       lx[1] >= -kMaxLightStep && lx[2] <= kMaxLightStep && lx[2] >= -kMaxLightStep;
            }

            PIP3D_FORCE_INLINE void jobLight(LightJob &g, const int32_t *lrow, const int32_t *lx,
                                             const int32_t *ly) noexcept
            {
                for (int i = 0; i < 3; ++i)
                {
                    g.lrow[i] = lrow[i];
                    g.lx[i] = lx[i];
                    g.ly[i] = ly[i];
                }
                g.dwg[0] = static_cast<int16_t>((lx[0] + 128) >> 8);
                g.dwg[1] = static_cast<int16_t>((lx[1] + 64) >> 7);
                g.dwg[2] = static_cast<int16_t>((lx[2] + 256) >> 9);
                g.lw4[0] = static_cast<int16_t>((lx[0] + 256) >> 9);
                g.lw4[1] = static_cast<int16_t>((lx[1] + 128) >> 8);
                g.lw4[2] = static_cast<int16_t>((lx[2] + 512) >> 10);
            }

            PIP3D_FORCE_INLINE void lmConstInit(LmJob &l) noexcept
            {
                fill8(l.tileMask, 0x007Fu);
                fill8(l.quadBit, 0x0010u);
                fill8(l.valueMask, 0x3FFFu);
                fill8(l.three, 3u);
                fill8(l.fracMask, 0x000Fu);
                fill8(l.ones, 1u);
                fill8(l.cmask[0], 0xF800u);
                fill8(l.cmask[1], 0x07E0u);
                fill8(l.cmask[2], 0x001Fu);
                for (int k = 0; k < 8; ++k)
                {
                    l.pvec[k] = static_cast<int16_t>(k * 8);
                    l.kvec[k] = static_cast<int16_t>(k);
                }
            }

            PIP3D_FORCE_INLINE void lmStep(LmJob &l, int32_t dux, int32_t dvx) noexcept
            {
                auto s16 = [](int32_t d) {
                    d >>= 6;
                    return static_cast<int16_t>(d < -32768 ? -32768 : (d > 32767 ? 32767 : d));
                };
                l.dux = dux;
                l.dvx = dvx;
                l.dus = s16(dux);
                l.dvs = s16(dvx);
            }

            PIP3D_FORCE_INLINE void jobLightmap(LmJob &l, const LmSrc &s, int32_t urow, int32_t vrow, int32_t dux,
                                                int32_t dvx, int32_t duy, int32_t dvy) noexcept
            {
                l.tiles = s.tiles;
                l.descs = s.tiles + ((s.tilesX * s.tilesY + 1) >> 1);
                l.nodes = s.nodes;
                l.plain = s.plain ? 1 : 0;
                fill8(reinterpret_cast<uint16_t *>(l.umax), static_cast<uint32_t>((s.w - 1) * 16));
                fill8(reinterpret_cast<uint16_t *>(l.vmax), static_cast<uint32_t>((s.h - 1) * 16));
                fill8(l.tilesX, static_cast<uint32_t>(s.tilesX));
                fill8(l.kmul[0], s.kr);
                fill8(l.kmul[1], s.kg);
                fill8(l.kmul[2], s.kb);
                l.urow = urow;
                l.vrow = vrow;
                l.duy = duy;
                l.dvy = dvy;
                lmStep(l, dux, dvx);
            }

            PIP3D_FORCE_INLINE void jobTexture(Job &job, KConst &kc, const uint16_t *data, uint32_t su,
                                               uint32_t sv) noexcept
            {
                kconstSize(kc, su, sv);
                job.tex = reinterpret_cast<uintptr_t>(data);
                job.umask = static_cast<int32_t>((1u << (su + kFrac)) - 1u);
                job.vmask = static_cast<int32_t>((1u << (sv + kFrac)) - 1u);
            }

            PIP3D_FORCE_INLINE void jobStep(Job &job, int32_t dux, int32_t dvx) noexcept
            {
                job.dux = dux;
                job.dvx = dvx;
                job.du8 = static_cast<int16_t>((dux + 64) >> 7);
                job.dv8 = static_cast<int16_t>((dvx + 64) >> 7);
                job.mu = static_cast<int16_t>((dux + 128) >> 8);
                job.mv = static_cast<int16_t>((dvx + 128) >> 8);

                const int32_t adux = dux < 0 ? -dux : dux, advx = dvx < 0 ? -dvx : dvx;
                const int32_t step = adux > advx ? adux : advx;
                int chunk = kChunkGroups;
                while (chunk > 1 && chunk * step > 2048000)
                    chunk >>= 1;
                job.chunk = chunk;
            }
        }
    }
}

#endif

namespace pip3D::Rasterizer::detail
{
    struct TexState
    {
        TriJob tri;
        Simd::PerspJob persp;
        uint32_t perspOwner = 0;
        ZMap zm{};
        uint32_t triOwner = 0;
        uint32_t brushSerial = 0;
#if PIP3D_SIMD
        FrontCtx front;
        uint32_t frontOwner = 0;
        Job job;
        LightJob lightJob;
        LmJob lmJob;
        KConst kc;
        TileConst tc;
        uint32_t jobOwner = 0;
#endif
    };
}
