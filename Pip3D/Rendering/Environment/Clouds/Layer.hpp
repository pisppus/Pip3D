#pragma once

#include "Core/Platform.hpp"
#include "Core/Display.hpp"
#include "Math/Dither.hpp"
#include "Math/Color.hpp"
#include "Math/FastMath.hpp"
#include "Math/Vector.hpp"
#include "Rendering/Simd/Environment/Clouds.hpp"
#include "Rendering/Environment/Clouds/Data.hpp"
#include "Resources/Psram.hpp"

namespace pip3D::detail
{
#if PIP3D_PSRAM
    inline const uint16_t *g_cloudsTex[3] = {reinterpret_cast<const uint16_t *>(&s_cloudsTex0[0][0]),
                                             reinterpret_cast<const uint16_t *>(&s_cloudsTex1[0][0]),
                                             reinterpret_cast<const uint16_t *>(&s_cloudsTex2[0][0])};

    inline void cloudsResident() noexcept
    {
        static bool done = false;
        if (done)
            return;
        done = true;
        g_cloudsTex[0] = static_cast<const uint16_t *>(psramCopy(g_cloudsTex[0], sizeof(s_cloudsTex0)));
        g_cloudsTex[1] = static_cast<const uint16_t *>(psramCopy(g_cloudsTex[1], sizeof(s_cloudsTex1)));
        g_cloudsTex[2] = static_cast<const uint16_t *>(psramCopy(g_cloudsTex[2], sizeof(s_cloudsTex2)));
    }
#else
    inline const uint16_t *const g_cloudsTex[3] = {reinterpret_cast<const uint16_t *>(&s_cloudsTex0[0][0]),
                                                   reinterpret_cast<const uint16_t *>(&s_cloudsTex1[0][0]),
                                                   reinterpret_cast<const uint16_t *>(&s_cloudsTex2[0][0])};

    inline void cloudsResident() noexcept {}
#endif

    struct CloudMacro
    {
        float density, warpU, warpV;
    };

    inline CloudMacro cloudMacro(float u, float v) noexcept
    {
        const int32_t mu = static_cast<int32_t>(u * (256.0f / 32.0f)) - 128;
        const int32_t mv = static_cast<int32_t>(v * (256.0f / 32.0f)) - 128;
        const uint32_t x0 = static_cast<uint32_t>(mu >> 8) & 63u, y0 = static_cast<uint32_t>(mv >> 8) & 63u;
        const uint32_t x1 = (x0 + 1u) & 63u, y1 = (y0 + 1u) & 63u;
        const int32_t fx = mu & 255, fy = mv & 255;
        const uint32_t c00 = s_cloudsMacro[y0][x0], c10 = s_cloudsMacro[y0][x1];
        const uint32_t c01 = s_cloudsMacro[y1][x0], c11 = s_cloudsMacro[y1][x1];
        const auto channel = [&](int shift) {
            const int32_t a = static_cast<int32_t>((c00 >> shift) & 255u) * (256 - fx) + static_cast<int32_t>((c10 >> shift) & 255u) * fx;
            const int32_t b = static_cast<int32_t>((c01 >> shift) & 255u) * (256 - fx) + static_cast<int32_t>((c11 >> shift) & 255u) * fx;
            return static_cast<float>(a * (256 - fy) + b * fy) * (1.0f / (65536.0f * 127.0f)) - 128.0f / 127.0f;
        };
        return {channel(0), channel(8), channel(16)};
    }
}

namespace pip3D
{
    namespace detail
    {
        struct CloudAccess;
    }

    class alignas(16) CloudLayer
    {
    public:
        CloudLayer() noexcept = default;
        CloudLayer(const CloudLayer &) = delete;
        CloudLayer &operator=(const CloudLayer &) = delete;

        void setEnabled(bool on) noexcept
        {
            enabled_ = on;
            if (on)
                detail::cloudsResident();
        }
        bool isEnabled() const noexcept { return enabled_; }

        void setColor(Color c) noexcept
        {
            if (c.rgb565 != color_.rgb565)
            {
                color_ = c;
                dirty_ = true;
            }
        }
        Color getColor() const noexcept { return color_; }

        void setShadowColor(Color c) noexcept
        {
            shadow_ = c;
            shadowAuto_ = false;
            dirty_ = true;
        }
        void setShadowColorAuto() noexcept
        {
            shadowAuto_ = true;
            dirty_ = true;
        }

        void setAlpha(float a) noexcept
        {
            alpha_ = a < 0.0f ? 0.0f : (a > 1.0f ? 1.0f : a);
            alphaMul_ = alpha_ * kFullMul;
        }
        float getAlpha() const noexcept { return alpha_; }

        void setHeight(float metres) noexcept { height_ = metres < 1.0f ? 1.0f : metres; }
        float getHeight() const noexcept { return height_; }

        void setScale(float metres) noexcept
        {
            scale_ = metres < 1.0f ? 1.0f : metres;
            uvScale_ = 0.0f;
        }
        float getScale() const noexcept { return scale_; }

        void setWind(float degrees, float speed) noexcept
        {
            float s, c;
            fastSinCos(degrees * kDegToRad, s, c);
            windX_ = c * speed;
            windZ_ = s * speed;
        }

        void reset() noexcept
        {
            setColor(Color(CLOUDS_DEFAULT_COLOR));
            setShadowColorAuto();
            setAlpha(1.0f);
        }

    private:
        friend struct detail::CloudAccess;

        static constexpr float kFullMul = 257.0f;
        static constexpr float kMacroTiles = 8.0f;
        static constexpr int32_t kSegment = 96;
        static constexpr float kWarpTexels = 30.0f;
        static constexpr float kDome = 0.30f;
        static constexpr float kFadeSinLo = 0.004f, kFadeSinHi = 0.16f;
        static constexpr float kCrisp = 0.95f;
        static constexpr float kLiftRange = 40.0f;

        struct Knot
        {
            float u, v;
            int32_t off, mul;
        };

        static PIP3D_FORCE_INLINE Knot knot(float u, float v, float rowMul) noexcept
        {
            const detail::CloudMacro m = detail::cloudMacro(u, v);
            const float cut = clamp(0.30f - m.density * 0.75f, 0.0f, 0.80f);
            const int32_t off = static_cast<int32_t>(cut * 255.0f);
            return {u + m.warpU * kWarpTexels, v + m.warpV * kWarpTexels, off,
                    static_cast<int32_t>(rowMul * (255.0f * kCrisp) * fastReciprocal(static_cast<float>(255 - off)))};
        }

        alignas(16) mutable uint16_t kb_[12] = {};
        float height_ = 800.0f;
        float driftX_ = 0.0f, driftZ_ = 0.0f;
        float windX_ = 0.0f, windZ_ = 0.0f;
        mutable float tanHalfV_ = -1.0f, tanHalfH_ = -1.0f, uvScale_ = 0.0f;
        mutable float vfov_ = -1.0f, hfov_ = -1.0f;
        float alphaMul_ = kFullMul;
        float alpha_ = 1.0f;
        float scale_ = 1000.0f;
        Color color_ = Color(CLOUDS_DEFAULT_COLOR);
        Color shadow_;
        bool shadowAuto_ = true;
        Color sky_ = rgb(56, 130, 228);
        Color hazeTone_;
        uint16_t hazeAmount_ = 0;
        bool enabled_ = false;
        mutable bool dirty_ = true;
        mutable detail::Rgb8x shown_ = {}, shaded_ = {};

        static PIP3D_FORCE_INLINE PIP3D_HOT uint16_t
        blendPix(uint32_t dst, uint32_t dstW, uint32_t litW, uint32_t shadowW, const detail::Rgb8x &lit, const detail::Rgb8x &shadow,
                 uint32_t dth) noexcept
        {
            const uint32_t r = ((dst >> 11) * dstW + lit.r * litW + shadow.r * shadowW + dth) >> 14;
            const uint32_t g = (((dst >> 5) & 0x3Fu) * dstW + lit.g * litW + shadow.g * shadowW + dth) >> 14;
            const uint32_t b = ((dst & 0x1Fu) * dstW + lit.b * litW + shadow.b * shadowW + dth) >> 14;
            return static_cast<uint16_t>((r << 11) | (g << 5) | b);
        }

        PIP3D_NOINLINE void buildColor() const noexcept
        {
            const detail::Rgb8x base = detail::Rgb8x::of(color_);
            detail::Rgb8x shade = detail::Rgb8x::of(shadow_);
            if (shadowAuto_)
            {
                const detail::Rgb8x sky = detail::Rgb8x::of(sky_);
                shade = {static_cast<uint16_t>((base.r * 118u + sky.r * 112u) >> 8), static_cast<uint16_t>((base.g * 118u + sky.g * 112u) >> 8),
                         static_cast<uint16_t>((base.b * 118u + sky.b * 112u) >> 8)};
            }
            const detail::Rgb8x tone = detail::Rgb8x::of(hazeTone_);
            shown_ = hazeAmount_ ? detail::hazeOf(base, tone, hazeAmount_) : base;
            shaded_ = hazeAmount_ ? detail::hazeOf(shade, tone, hazeAmount_) : shade;
            const uint16_t k[12] = {0x1Fu, shown_.b, shaded_.b, 1u, 0x3Fu, shown_.g, shaded_.g, 1u,
                                    0x1Fu, shown_.r, shaded_.r, 1u};
            for (int i = 0; i < 12; ++i)
                kb_[i] = k[i];
            dirty_ = false;
        }

        void setSkyTone(Color top) noexcept
        {
            if (top.rgb565 != sky_.rgb565)
            {
                sky_ = top;
                dirty_ = true;
            }
        }

        void setHaze(Color tone, uint32_t amount) noexcept
        {
            const uint16_t a = amount > 256u ? 256u : static_cast<uint16_t>(amount);
            if (a == hazeAmount_ && (a == 0 || tone.rgb565 == hazeTone_.rgb565))
                return;
            hazeAmount_ = a;
            hazeTone_ = tone;
            dirty_ = true;
        }

        void drift(float dt) noexcept
        {
            driftX_ += windX_ * dt;
            driftZ_ += windZ_ * dt;
            const float period = scale_ * kMacroTiles, half = period * 0.5f;
            driftX_ += driftX_ > half ? -period : (driftX_ < -half ? period : 0.0f);
            driftZ_ += driftZ_ > half ? -period : (driftZ_ < -half ? period : 0.0f);
        }

        PIP3D_FORCE_INLINE void prepare(float vfovRad, float hfovRad) const noexcept
        {
            if (unlikely(dirty_))
                buildColor();
            if (unlikely(vfovRad != vfov_))
            {
                vfov_ = vfovRad;
                tanHalfV_ = tanf(vfovRad * 0.5f);
            }
            if (unlikely(hfovRad != hfov_))
            {
                hfov_ = hfovRad;
                tanHalfH_ = tanf(hfovRad * 0.5f);
            }
            if (unlikely(uvScale_ == 0.0f))
                uvScale_ = static_cast<float>(CLOUDS_PANO_W) * fastReciprocal(scale_);
        }

        template <uint16_t HEIGHT>
        bool coversBand(int16_t bandOffY, const Vector3 &camFwd, const Vector3 &camRight, const Vector3 &rawCamUp) const noexcept
        {
            if (!enabled_)
                return false;
            Vector3 camUp = camRight.cross(camFwd);
            if (camUp.lengthSquared() < 1e-4f)
                camUp = rawCamUp;
            const float invHalfH = 2.0f / static_cast<float>(SCREEN_HEIGHT);
            for (int edge = 0; edge < 2; ++edge)
            {
                const int16_t globalY = static_cast<int16_t>(bandOffY + (edge ? HEIGHT - 1 : 0));
                const float yN = 1.0f - (static_cast<float>(globalY) + 0.5f) * invHalfH;
                if (camFwd.y + yN * tanHalfV_ * camUp.y > kFadeSinLo)
                    return true;
            }
            return false;
        }

        template <uint16_t WIDTH, uint16_t HEIGHT, bool VECTOR>
        PIP3D_NOINLINE void
        draw(uint16_t *__restrict__ buf, int16_t bandOffY, const Vector3 &camPos, const Vector3 &camFwd, const Vector3 &camRight,
             const Vector3 &rawCamUp, float vfovRad, float hfovRad, unsigned part, unsigned parts) const noexcept
        {
            if (unlikely(!enabled_))
                return;

            prepare(vfovRad, hfovRad);

            const float height = height_ - camPos.y;
            const float lift = clamp(height * (1.0f / kLiftRange), 0.0f, 1.0f);
            if (unlikely(lift <= 0.0f))
                return;

            Vector3 camUp = camRight.cross(camFwd);
            if (unlikely(camUp.lengthSquared() < 1e-4f))
                camUp = rawCamUp;

            const float tanHalfVfov = tanHalfV_;
            const float tanHalfHfov = tanHalfH_;
            const float invHalfH = 2.0f / static_cast<float>(SCREEN_HEIGHT);
            const float invHalfW = 2.0f / static_cast<float>(SCREEN_WIDTH);
            const float uvScale = uvScale_;

            constexpr uint32_t kMipLevels = 3;
            constexpr float kMipRatio1 = 0.5f, kMipRatio2 = 1.0f;
            constexpr float kMagnified = 0.95f;
            const float texelStepPerM = invHalfW * tanHalfHfov * uvScale;

            const float rightStepX = invHalfW * tanHalfHfov * camRight.x;
            const float rightStepZ = invHalfW * tanHalfHfov * camRight.z;
            const float baseRx = camFwd.x - tanHalfHfov * camRight.x;
            const float baseRz = camFwd.z - tanHalfHfov * camRight.z;

            const float period = scale_ * kMacroTiles;
            const float halfPeriod = period * 0.5f;
            float planeX = camPos.x - driftX_;
            float planeZ = camPos.z - driftZ_;
            planeX -= period * floorf((planeX + halfPeriod) * fastReciprocal(period));
            planeZ -= period * floorf((planeZ + halfPeriod) * fastReciprocal(period));

            const uint16_t *PIP3D_RESTRICT texLevel[kMipLevels] = {detail::g_cloudsTex[0], detail::g_cloudsTex[1], detail::g_cloudsTex[2]};
            constexpr uint32_t strideLevel[kMipLevels] = {CLOUDS_STRIDE0, CLOUDS_STRIDE1, CLOUDS_STRIDE2};

            constexpr int32_t widthHalf = WIDTH >> 1;
            static_assert(widthHalf % 4 == 0, "half the width must be a multiple of 4");

            for (uint16_t yb = static_cast<uint16_t>(part); yb < HEIGHT; yb = static_cast<uint16_t>(yb + parts))
            {
                const int16_t globalY = static_cast<int16_t>(bandOffY + yb);
                const float yN = 1.0f - (static_cast<float>(globalY) + 0.5f) * invHalfH;
                const float yFactor = yN * tanHalfVfov;

                const float vy = camFwd.y + yFactor * camUp.y;
                if (vy <= kFadeSinLo)
                    continue;

                const float len2 = 1.0f + yFactor * yFactor;
                const float sinUp = vy * fastInvSqrt(len2);
                const float rowMul = alphaMul_ * lift * smooth01(clamp((sinUp - kFadeSinLo) * (1.0f / (kFadeSinHi - kFadeSinLo)), 0.0f, 1.0f));
                if (unlikely(rowMul < 1.0f))
                    continue;

                const float texelRatio = texelStepPerM * height * fastReciprocal(vy + kDome * len2 * fastInvSqrt(len2));
                const uint32_t lvl = texelRatio > kMipRatio2 ? 2u : (texelRatio > kMipRatio1 ? 1u : 0u);
                const uint16_t *PIP3D_RESTRICT tex = texLevel[lvl];
                const uint32_t stride = strideLevel[lvl];
                const uint32_t mask = 255u >> lvl;

                const float rowX = baseRx + yFactor * camUp.x, rowZ = baseRz + yFactor * camUp.z;
                const auto knotAt = [&](float x) {
                    const float side = (x * invHalfW - 1.0f) * tanHalfHfov;
                    const float d2 = len2 + side * side;
                    const float t = height * fastReciprocal(vy + kDome * d2 * fastInvSqrt(d2));
                    return knot((planeX + (rowX + rightStepX * x) * t) * uvScale, (planeZ + (rowZ + rightStepZ * x) * t) * uvScale, rowMul);
                };
                const float toFixed = 65536.0f / static_cast<float>(1u << lvl);

                const uint16_t *PIP3D_RESTRICT dithRow = kDitherMatrix10[static_cast<unsigned>(globalY) & 3u];
                const detail::Rgb8x lit = shown_, shade = shaded_;

                int32_t jitterU[2][8] = {}, jitterV[2][8] = {};
                if (texelRatio < kMagnified * static_cast<float>(1u << lvl))
                {
                    const unsigned row = static_cast<unsigned>(globalY) & 3u, turned = (row + 2u) & 3u;
                    for (unsigned l = 0; l < 8; ++l)
                    {
                        const unsigned x = l & 3u;
                        jitterU[0][l] = static_cast<int32_t>(kDitherMatrix10[row][x]) * 64 + 2048 - 32768;
                        jitterV[0][l] = static_cast<int32_t>(kDitherMatrix10[(x + 1u) & 3u][turned]) * 64 + 2048 - 32768;
                    }
                }

                uint16_t *PIP3D_RESTRICT fbRow16 = buf + static_cast<size_t>(yb) * WIDTH;
#if PIP3D_SIMD
                alignas(16) Simd::CloudRow job;
                if constexpr (VECTOR)
                {
                    const uint16_t bias = static_cast<uint16_t>(lvl ? 0 : sizeof(detail::s_cloudsTex0) / 8);
                    const uint16_t kt[8] = {static_cast<uint16_t>(mask), 1u, 32768u, static_cast<uint16_t>(stride >> 1), 1u,
                                            static_cast<uint16_t>(0u - bias), 0u, 0u};
                    job.tab = reinterpret_cast<const uint32_t *>(tex) + bias;
                    job.kb = kb_;
                    job.dith[0] = Simd::kCloudDither.v[0][static_cast<unsigned>(globalY) & 3u];
                    job.dith[1] = Simd::kCloudDither.v[1][static_cast<unsigned>(globalY) & 3u];
                    for (int i = 0; i < 8; ++i)
                    {
                        job.kt[i] = kt[i];
                        job.k16384[i] = 16384u;
                    }
                }
#endif
                Knot from = knotAt(0.0f);
                for (int32_t at = 0; at < widthHalf;)
                {
                    const int32_t pairs = widthHalf - at < kSegment / 2 ? widthHalf - at : kSegment / 2;
                    const Knot to = knotAt(static_cast<float>((at + pairs) * 2));
                    const float perPair = fastReciprocal(static_cast<float>(pairs));
                    const int32_t uStart = static_cast<int32_t>(from.u * toFixed), vStart = static_cast<int32_t>(from.v * toFixed);
                    uint32_t uu = static_cast<uint32_t>(uStart), vv = static_cast<uint32_t>(vStart);
                    const uint32_t duStep = static_cast<uint32_t>(static_cast<int32_t>((to.u - from.u) * toFixed * perPair));
                    const uint32_t dvStep = static_cast<uint32_t>(static_cast<int32_t>((to.v - from.v) * toFixed * perPair));
                    const int32_t groups = pairs / 8;
                    const int32_t offStep = groups ? (to.off - from.off) / groups : 0;
                    const int32_t mulStep = groups ? (to.mul - from.mul) / groups : 0;
                    int32_t x2 = 0;
#if PIP3D_SIMD
                    if constexpr (VECTOR)
                    {
                        if (groups > 0)
                        {
                            job.dst = reinterpret_cast<uint32_t *>(fbRow16 + at * 2);
                            job.groups = static_cast<uint32_t>(groups);
                            for (int i = 0; i < 8; ++i)
                            {
                                job.off[i] = static_cast<int16_t>(from.off);
                                job.offStep[i] = static_cast<int16_t>(offStep);
                                job.mul[i] = static_cast<int16_t>(from.mul);
                                job.mulStep[i] = static_cast<int16_t>(mulStep);
                            }
                            Simd::cloudWalk(job.vt[0], uu, vv, duStep, dvStep, jitterU[0], jitterV[0]);
                            pip3d_cloud_row(&job);
                            x2 = groups * 8;
                            uu += static_cast<uint32_t>(x2) * duStep;
                            vv += static_cast<uint32_t>(x2) * dvStep;
                        }
                    }
#endif
                    for (; x2 < pairs; ++x2)
                    {
                        const int32_t g = x2 / 8 < groups ? x2 / 8 : groups;
                        const int32_t off = from.off + g * offStep, mul = from.mul + g * mulStep;
                        const unsigned lane = static_cast<unsigned>(x2) & 7u;
                        const uint32_t texel = tex[(((vv + static_cast<uint32_t>(jitterV[0][lane])) >> 16 & mask) * stride) +
                                                   ((uu + static_cast<uint32_t>(jitterU[0][lane])) >> 16 & mask)];
                        uu += duStep;
                        vv += dvStep;
                        int32_t a = static_cast<int32_t>(texel & 0xFFu) - off;
                        a = a > 0 ? a : 0;
                        uint32_t A = static_cast<uint32_t>(a * mul + 31) >> 5;
                        A = A < 2048u ? A : 2048u;
                        if (A == 0u)
                            continue;
                        const uint32_t litW = (A * (texel >> 8) + 128u) >> 8;
                        for (size_t side = 0; side < 2; ++side)
                        {
                            const size_t px = static_cast<size_t>(at + x2) * 2u + side;
                            fbRow16[px] = blendPix(fbRow16[px], 16384u - 8u * A, litW, A - litW, lit, shade,
                                                   static_cast<uint32_t>(dithRow[px & 3u]) << 4);
                        }
                    }
                    from = to;
                    at += pairs;
                }
            }
        }
    };

    namespace detail
    {
        struct CloudAccess
        {
            static void haze(CloudLayer &c, Color tone, uint32_t amount) noexcept { c.setHaze(tone, amount); }
            static void sky(CloudLayer &c, Color top) noexcept { c.setSkyTone(top); }
            static void drift(CloudLayer &c, float dt) noexcept { c.drift(dt); }
            static void prepare(const CloudLayer &c, float vfov, float hfov) noexcept { c.prepare(vfov, hfov); }
            template <uint16_t HEIGHT>
            static bool coversBand(const CloudLayer &c, int16_t bandTop, const Vector3 &fwd, const Vector3 &right, const Vector3 &up) noexcept
            {
                return c.coversBand<HEIGHT>(bandTop, fwd, right, up);
            }
            template <uint16_t WIDTH, uint16_t HEIGHT, bool VECTOR = (PIP3D_SIMD != 0)>
            static void draw(const CloudLayer &c, uint16_t *buf, int16_t bandTop, const Vector3 &eye, const Vector3 &fwd,
                             const Vector3 &right, const Vector3 &up, float vfov, float hfov, unsigned part = 0, unsigned parts = 1) noexcept
            {
                c.draw<WIDTH, HEIGHT, VECTOR>(buf, bandTop, eye, fwd, right, up, vfov, hfov, part, parts);
            }
        };
    }
}
