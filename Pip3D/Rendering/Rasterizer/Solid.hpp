#pragma once

#include <cstdint>

#include "Core/Platform.hpp"
#include "Core/Display.hpp"
#include "Math/Vector.hpp"
#include "Rendering/Buffers/ZBuffer.hpp"
#include "Rendering/Lighting/Fog.hpp"
#include "Rendering/Simd/Rasterizer/Solid.hpp"

namespace pip3D
{
    namespace Rasterizer
    {
        namespace detail
        {
            using FaceColor = uint16_t (*)(const void *ctx) noexcept;
            bool fillFlat(const Vector3 &a, const Vector3 &b, const Vector3 &c, float bandTop, uint16_t color,
                          FaceColor colorOf, const void *ctx, uint16_t *frame, ZBuffer *zbuf, const DisplayConfig &cfg,
                          bool behindKnee) noexcept;

#if PIP3D_SIMD
            struct alignas(16) FlatJob
            {
                int32_t base;
                int32_t dzdx;
                int32_t mode;
                uint32_t color;
                int32_t ramp0[4];
                int32_t ramp1[4];
                uint16_t depthMask[8];
                int32_t xl, xr;
                int32_t dxl, dxr;
                int32_t zrow;
                int32_t dzdy;
                int32_t dz8;
                int32_t maxX;
                int32_t minX;
                intptr_t zp;
                intptr_t delta;
                int32_t rowBytes;
                intptr_t zEnd;
                intptr_t tab;
                int32_t xl2, xr2;
                int32_t dxl2, dxr2;
                int32_t zrow2;
                intptr_t zEnd2;
                const float *pa, *pb, *pc;
                float bandTop, gain, bias;
                int32_t height;
                intptr_t zRows;
                const float *k;
                int32_t probe;
            };
#endif

            class FlatBrush
            {
            public:
                FlatBrush(uint16_t *frame, ZBuffer *zbuf, const DisplayConfig &cfg, float bandTop, bool behindKnee) noexcept;

                PIP3D_FORCE_INLINE bool fill(const Vector3 &a, const Vector3 &b, const Vector3 &c, uint16_t color,
                                             FaceColor colorOf = nullptr, const void *ctx = nullptr) const noexcept
                {
                    const ZMap zm = behindKnee_ ? zMapFar() : zMapOf(a.z, b.z, c.z);
                    if (unlikely(!direct_ || zm.exact))
                        return fillSlow(a, b, c, color, colorOf, ctx, zm);
#if PIP3D_SIMD
                    return fillKernel(a, b, c, color, colorOf, ctx, zm);
#else
                    return false;
#endif
                }

            private:
                bool fillSlow(const Vector3 &a, const Vector3 &b, const Vector3 &c, uint16_t color, FaceColor colorOf,
                              const void *ctx, const ZMap &zm) const noexcept;
#if PIP3D_SIMD
                PIP3D_FORCE_INLINE bool fillKernel(const Vector3 &a, const Vector3 &b, const Vector3 &c, uint16_t color,
                                                   FaceColor colorOf, const void *ctx, const ZMap &zm) const noexcept
                {
                    job_.color = color;
                    job_.pa = &a.x;
                    job_.pb = &b.x;
                    job_.pc = &c.x;
                    job_.gain = zm.gain;
                    job_.bias = zm.bias;
                    job_.probe = colorOf != nullptr;
                    const uint32_t r = Simd::flatTri(job_);
                    if (likely(r == 0 || r == 3))
                        return true;
                    return fillRare(a, b, c, colorOf, ctx, zm, r);
                }
                bool fillRare(const Vector3 &a, const Vector3 &b, const Vector3 &c, FaceColor colorOf, const void *ctx,
                              const ZMap &zm, uint32_t r) const noexcept;

                mutable FlatJob job_;
                bool kernel_;
#endif
                uint16_t *frame_;
                ZBuffer *zbuf_;
                const DisplayConfig *cfg_;
                float bandTop_;
                bool behindKnee_;
                bool direct_;
            };
        }

        PIP3D_FORCE_INLINE bool fillTriangle(const Vector3 &a, const Vector3 &b, const Vector3 &c, float bandTop,
                                             uint16_t color, uint16_t *frame, ZBuffer *zbuf,
                                             const DisplayConfig &cfg) noexcept
        {
            return detail::fillFlat(a, b, c, bandTop, color, nullptr, nullptr, frame, zbuf, cfg, false);
        }

        namespace detail
        {
            PIP3D_FORCE_INLINE void fogFillSolid(const FogMix &fog,
                                                 const Vector3 &a, const Vector3 &b, const Vector3 &c,
                                                 float bandTop, uint16_t *frame, ZBuffer *zbuf,
                                                 const DisplayConfig &cfg) noexcept
            {
                fillTriangle(a, b, c, bandTop, static_cast<uint16_t>(fog.color), frame, zbuf, cfg);
            }

            PIP3D_NOINLINE inline bool fogDrawIfSolid(FogMix &fog,
                                                      float x0, float y0, float z0,
                                                      float x1, float y1, float z1,
                                                      float x2, float y2, float z2,
                                                      uint16_t *frame, ZBuffer *zbuf,
                                                      const DisplayConfig &cfg) noexcept
            {
                const int level = fogTriangleF8(z0, z1, z2, 0);
                if (level == 0)
                    fog.on = false;
                else if (level == static_cast<int>(kFogFull))
                {
                    fogFillSolid(fog, Vector3(x0, y0, z0), Vector3(x1, y1, z1), Vector3(x2, y2, z2), 0.0f,
                                 frame, zbuf, cfg);
                    return true;
                }
                return false;
            }
        }
    }

    using Rasterizer::fillTriangle;
}
