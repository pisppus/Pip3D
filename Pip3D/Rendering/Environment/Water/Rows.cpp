#include <cstring>

#include "Rendering/Environment/Water/Shared.hpp"
#include "Rendering/Renderer.hpp"

namespace pip3D
{
    using namespace detail::water;

    void Water::shade(Renderer &r, float level, int detail, Shade &s) const noexcept
    {
        static Shade cache;
        static const Water *cacheOwner = nullptr;
        static uint32_t cacheFrame = ~0u;
        static float cacheLevel = 0.0f;
        static int cacheDetail = -1;
        if (cacheOwner == this && cacheFrame == frame_ && cacheLevel == level && cacheDetail == detail)
        {
            s = cache;
            s.bandTop = g_bandOffsetY;
            s.fb = r.frameBuffer_.getBuffer();
            s.zb = r.zBuffer_.data();
            return;
        }
        const Camera &cam = r.camera_;
        s.P = r.projector_;
        const ScreenProjector &P = s.P;
        s.eye = cam.eye;
        s.level = level;
        s.below = s.eye.y < level;
        s.H = fabsf(s.eye.y - level);
        s.vfov = cam.fovY * kDegToRad;
        s.focal = static_cast<float>(SCREEN_HEIGHT) * 0.5f / tanf(s.vfov * 0.5f);
        s.columns = static_cast<float>(r.viewport_.width);
        s.invCols = 1.0f / (s.columns - 1.0f);
        s.invScale = 1.0f / P.wScale;
        s.u0 = 0.5f - P.centerX;
        s.u1 = s.columns - 0.5f - P.centerX;
        s.a0 = P.ay * level + P.atx;
        s.b0 = P.by * level + P.bty;
        s.w0 = P.wy * level + P.wtx;
        s.rowsPerRad = static_cast<float>(SCREEN_HEIGHT) / s.vfov;
        s.near = cam.zNear;
        s.sky = &r.sky_;
        s.skyOn = s.sky->isEnabled();
        s.haze = rgbOf(r.getFogColor().rgb565);
        s.fog = Rasterizer::detail::FogMix::now();
        s.fogColor = rgbOf(static_cast<uint16_t>(s.fog.color));

        const float light = light_;
        s.body = scale(rgbOf((s.below ? fog_ : deep_).rgb565), s.below ? 1.0f : light);
        const Rgb shallow = rgbOf(shallow_.rgb565);
        const float peak = shallow.r > shallow.g ? (shallow.r > shallow.b ? shallow.r : shallow.b)
                                                 : (shallow.g > shallow.b ? shallow.g : shallow.b);
        const float invPeak = 1.0f / (peak > 1.0f ? peak : 1.0f);
        const Rgb sunTone = rgbOf(r.sunColor_.rgb565);
        s.foamColor = scale(mix(Rgb{255.0f, 255.0f, 255.0f}, sunTone, 0.2f), 0.35f + 0.6f * light);
        s.under = rgbOf(fog_.rgb565);
        s.window = rgbOf(skyTop_.rgb565);
        s.sunLit = mix(sunTone, Rgb{255.0f, 255.0f, 255.0f}, 0.5f);
        const float t[3] = {shallow.b * invPeak, shallow.g * invPeak, shallow.r * invPeak};
        for (int c = 0; c < 3; ++c)
            s.tint[c] = static_cast<uint16_t>(2048.0f * (0.45f + 0.55f * t[c]) + 0.5f);

        const float sunPower = r.sunEnabled_ ? clamp(r.sunIntensity_, 0.0f, 1.0f) : 0.0f;
        s.glintK = glint_ * sunPower;
        s.glintOn = false;
        s.detail = detail;
        s.sunX = s.sunY = 0.0f;
        s.rx = s.ry = 1.0f;
        if (detail >= 2 && !s.below && s.glintK > 0.02f && r.sunDir_.y > 0.02f)
        {
            const float far = cam.zFar * 0.85f;
            const Vector3 away(s.eye.x + r.sunDir_.x * far, s.eye.y - r.sunDir_.y * far, s.eye.z + r.sunDir_.z * far);
            if (P.wx * away.x + P.wy * away.y + P.wz * away.z + P.wtx > cam.zNear)
            {
                const Vector3 sp = P.project(away);
                s.sunX = clamp(sp.x, -4000.0f, 4000.0f);
                s.sunY = clamp(sp.y, -4000.0f, 4000.0f);
                s.rx = r.sunDiskScreenRadius() * 0.7f + 4.0f;
                s.ry = s.rx * 1.8f;
                s.glintOn = true;
            }
        }
        {
            const Vector3 f = cam.forward();
            const float fl = fastInvSqrt(f.x * f.x + f.z * f.z + 1e-6f);
            const float fx = f.x * fl, fz = f.z * fl;
            float ref = 0.0f;
            for (int i = 0; i < kWaves; ++i)
            {
                const float d = dirX_[i] * fx + dirZ_[i] * fz;
                ref += kTwoPi * cycles_[i] * amp_[i] * absf(d);
            }
            s.sFloor = kFloor * ref;
        }
        s.bandTop = g_bandOffsetY;
        s.fb = r.frameBuffer_.getBuffer();
        s.zb = r.zBuffer_.data();
        cache = s;
        cacheOwner = this;
        cacheFrame = frame_;
        cacheLevel = level;
        cacheDetail = detail;
    }

    void Water::buildRows(const Shade &s, int first, int last, Simd::WaterRow *rows) const noexcept
    {
        const ScreenProjector &P = s.P;
        const float invRx = 1.0f / s.rx, invRy = 1.0f / s.ry;
        float elevOf[kChunkRows], smaxOf[kChunkRows], zOf[kChunkRows];
        bool anchor[kChunkRows] = {};

        const auto colours = [&](Simd::WaterRow &o, float elev, float smax, float zRow) {
            const auto skyAt = [&](float e) -> Rgb {
                if (!s.skyOn)
                    return s.haze;
                return rgbOf(s.sky->colorAt(static_cast<int>(static_cast<float>(SCREEN_HEIGHT) * 0.5f - e * s.rowsPerRad)).rgb565);
            };
            const auto look = [&](float alpha, float &f) -> Rgb {
                const float sn = fastSin(elev + alpha);
                if (s.below)
                {
                    f = 1.0f;
                    const float k = smooth(0.62f, 0.74f, sn);
                    const float zen = smooth(0.74f, 1.0f, sn);
                    const Rgb base = scale(mix(scale(s.under, 0.8f), s.window, k), 0.9f + 0.25f * zen);
                    const float c = 0.16f + 0.26f * k;
                    return scale(base, alpha >= 0.0f ? 1.0f + c : 1.0f - c);
                }
                float e = elev + 2.0f * alpha;
                e = e < 0.0f ? 0.0f : (e > 1.5f ? 1.5f : e);
                f = fresnel(sn, sky_);
                float lit = 1.0f - alpha * kBodySlope;
                lit = lit < 0.55f ? 0.55f : (lit > 1.45f ? 1.45f : lit);
                return mix(scale(s.body, lit), skyAt(e), f);
            };
            float fa, fb, fm;
            Rgb ca = look(-smax, fa);
            Rgb cb = look(smax, fb);
            fm = s.below ? 1.0f : fresnel(fastSin(elev), sky_);
            Rgb bodyFog = s.body, foamFog = s.foamColor, sunFog = s.sunLit;
            if (s.fog.on)
            {
                const float f = static_cast<float>(s.fog.level8(Rasterizer::detail::fogDepth(zRow))) * (1.0f / 256.0f);
                ca = mix(ca, s.fogColor, f);
                cb = mix(cb, s.fogColor, f);
                bodyFog = mix(s.body, s.fogColor, f);
                foamFog = mix(s.foamColor, s.fogColor, f);
                sunFog = scale(s.sunLit, 1.0f - f);
            }
            put(o.a, ca);
            int16_t b[4];
            put(b, cb);
            for (int ch = 0; ch < 4; ++ch)
                o.d[ch] = static_cast<int16_t>(b[ch] - o.a[ch]);
            put(o.body, bodyFog);
            put(o.foamc, foamFog);
            put(o.sun, sunFog);
            o.fk = static_cast<int16_t>((1.0f - fm) * 64.0f + 0.5f);
        };

        Hit prev;
        const bool prevOkFirst = solve(P, s.a0, s.b0, s.w0, s.u0, static_cast<float>(first) - 0.5f - P.centerY, prev);
        bool prevOk = prevOkFirst;
        for (int gy = first; gy <= last; ++gy)
        {
            const int at = gy - first;
            Simd::WaterRow &o = rows[at];
            const float v = static_cast<float>(gy) + 0.5f - P.centerY;
            Hit h0, h1;
            const bool ok0 = solve(P, s.a0, s.b0, s.w0, s.u0, v, h0);
            const bool live = ok0 && solve(P, s.a0, s.b0, s.w0, s.u1, v, h1) &&
                              P.wScale > 24.0f * h0.w && P.wScale > 24.0f * h1.w;
            const Hit hp = prev;
            const bool hpOk = prevOk;
            prev = h0;
            prevOk = ok0;
            o.live = live ? 1 : 0;
            if (!live)
                continue;

            const float dx = (h1.x - h0.x) * s.invCols;
            const float dz = (h1.z - h0.z) * s.invCols;
            const float zRow = P.wScale * 2.0f * fastReciprocal(h0.w + h1.w);
            float vx = (h0.x + h1.x) * 0.5f - s.eye.x, vz = (h0.z + h1.z) * 0.5f - s.eye.z;
            const float d2 = vx * vx + vz * vz + 1e-8f;
            const float inv = fastInvSqrt(d2);
            const float ahead = d2 * inv;
            vx *= inv;
            vz *= inv;
            const float sideInv = fastInvSqrt(dx * dx + dz * dz + 1e-18f);
            const float sx = dx * sideInv, sz = dz * sideInv;
            const float elev = atanApprox(s.H * fastReciprocal(ahead + 1e-4f));

            const float rowDx = hpOk ? h0.x - hp.x : 0.0f;
            const float rowDz = hpOk ? h0.z - hp.z : 0.0f;
            float c[kWaves], l[kWaves], stepAbs[kWaves], sum = 0.0f;
            int16_t x0s[kWaves];
            uint16_t steps[kWaves];
            for (int i = 0; i < kWaves; ++i)
            {
                const float step = cycles_[i] * (dirX_[i] * dx + dirZ_[i] * dz);
                const float vstep = cycles_[i] * (dirX_[i] * rowDx + dirZ_[i] * rowDz);
                const float sa = absf(step);
                const float va = absf(vstep);
                stepAbs[i] = sa;
                float fade = ((sa > va ? sa : va) - kFadeFrom) * (1.0f / (kFadeTo - kFadeFrom));
                fade = fade < 0.0f ? 0.0f : (fade > 1.0f ? 1.0f : fade);
                fade = 1.0f - fade * fade * (3.0f - 2.0f * fade);
                if (i > 0 && fade <= 0.0f)
                {
                    c[i] = l[i] = 0.0f;
                    x0s[i] = 0;
                    steps[i] = 1;
                    continue;
                }
                const float k = kTwoPi * cycles_[i] * amp_[i] * fade;
                const float along = dirX_[i] * vx + dirZ_[i] * vz;
                c[i] = k * (s.below && along < 0.0f ? -along : along);
                l[i] = k * (dirX_[i] * sx + dirZ_[i] * sz);

                const float sq = step * 65536.0f;
                const uint16_t st = static_cast<uint16_t>(static_cast<int32_t>(sq + (sq >= 0.0f ? 0.5f : -0.5f)) | 1);
                const uint16_t inv16 = inverse16(st);
                float ph = cycles_[i] * (dirX_[i] * h0.x + dirZ_[i] * h0.z) + phase_[i];
                ph -= static_cast<float>(static_cast<int32_t>(ph));
                ph += ph < 0.0f ? 1.0f : 0.0f;
                uint16_t p = static_cast<uint16_t>(static_cast<int32_t>(ph * 65536.0f));
                int16_t x0 = static_cast<int16_t>(static_cast<uint16_t>(p * inv16));
                for (int tries = 0; x0 > kX0Max && tries < 16; ++tries)
                    x0 = static_cast<int16_t>(static_cast<uint16_t>(++p * inv16));
                if (x0 > kX0Max)
                {
                    x0 = 0;
                    c[i] = l[i] = 0.0f;
                }
                x0s[i] = x0;
                steps[i] = st;
                sum += absf(c[i]);
            }
            const float smax = sum * (1.0f / kGain);
            const float wd = sum > s.sFloor ? sum : s.sFloor;
            const float wk = wd > 1e-6f ? 64.0f * kGain * fastReciprocal(wd) : 0.0f;

            o.gly = WATER_NO_GLINT;
            bool glint = false;
            if (s.glintOn)
            {
                const float reach = s.ry + 2.0f * smax * s.focal + 2.0f;
                const float dy = static_cast<float>(gy) + 0.5f - s.sunY;
                if (dy > -reach && dy < reach)
                {
                    glint = true;
                    o.gly = sat(dy * 256.0f * invRy);
                    o.gv = sat(smax * s.focal * 4096.0f * invRy);
                    o.gx = sat(s.sunX);
                    o.gk = sat(65536.0f * invRx);
                    o.gi = sat(256.0f * s.glintK);
                }
            }

            int n = 0, genIndex = -1;
            const int maxWaves = s.detail == 0 ? 1 : (s.detail == 1 ? 3 : kWaves);
            for (int i = 0; i < maxWaves; ++i)
            {
                const float w = c[i] * wk;
                const int16_t wi = static_cast<int16_t>(w + (w >= 0.0f ? 0.5f : -0.5f));
                const int16_t hi = glint ? sat(-1024.0f * l[i] * s.focal * invRx) : static_cast<int16_t>(0);
                if (i > 0 && !wi && !hi)
                    continue;
                if (i > 0 && genIndex < 0)
                    genIndex = i;
                o.x0[n] = x0s[i];
                o.step[n] = steps[i];
                o.w[n] = wi;
                o.h[n] = hi;
                ++n;
            }
            const int chain = n - 1;
            const int slots = chain == 0 ? 0 : (chain <= 2 ? 2 : (chain <= 4 ? 4 : WATER_SLOTS));
            for (int i = n; i <= slots; ++i)
            {
                o.x0[i] = 0;
                o.step[i] = 1;
                o.w[i] = 0;
                o.h[i] = 0;
            }
            o.waves = static_cast<uint8_t>(slots);
            int32_t wsum = 0, hsum = 0;
            for (int i = 0; i <= slots; ++i)
            {
                wsum += o.w[i];
                hsum += o.h[i];
            }
            o.bias = static_cast<int16_t>(-wsum);
            o.hb = sat(-0.5f * static_cast<float>(hsum));
            o.gxa = 0;
            o.gxb = -1;
            if (glint)
            {
                float sq = 1.0f;
                for (int i = 0; i <= slots; ++i)
                    sq += static_cast<float>(o.h[i]) * static_cast<float>(o.h[i]);
                const float spread = 0.866f * sq * fastInvSqrt(sq);
                const float reach = (256.0f + spread) * 256.0f *
                                        fastReciprocal(static_cast<float>(o.gk > 1 ? o.gk : 1)) +
                                    2.0f;
                const float gxf = static_cast<float>(o.gx);
                o.gxa = sat(gxf - reach);
                o.gxb = sat(gxf + reach);
            }
            const float warp = kWarp * length_ * sideInv;
            float kwf = warp > kWarpMax ? kWarpMax : warp;
            const float lim0 = 0.3f * fastReciprocal(stepAbs[0] + 1e-6f);
            const float kw0 = kwf < lim0 ? kwf : lim0;
            const float lim1 = genIndex > 0 ? 0.3f * fastReciprocal(stepAbs[genIndex] + 1e-6f) : 1.0e6f;
            const float kw1 = kwf * kChain < lim1 ? kwf * kChain : lim1;
            o.kw = static_cast<int16_t>(kw0 + 0.5f);
            o.kw2 = static_cast<int16_t>(kw1 + 0.5f);

            elevOf[at] = elev;
            smaxOf[at] = smax;
            zOf[at] = zRow;
            if ((at & 3) == 0 || gy == last)
            {
                colours(o, elev, smax, zRow);
                anchor[at] = true;
            }

            for (int ch = 0; ch < 3; ++ch)
                o.tint[ch] = s.tint[ch];
            o.tint[3] = 0;
            const uint16_t *bayer = ditherRow10(gy);
            for (int i = 0; i < 4; ++i)
            {
                o.dith[i] = static_cast<uint16_t>(bayer[i] >> (kDitherBits - 6));
                o.dithg[i] = static_cast<uint16_t>(bayer[i] >> (kDitherBits - 5));
            }

            const bool nearRow = zRow > g_zCurve.knee;
            o.knee = static_cast<int16_t>(g_zCurve.kneeCode);
            o.kr = nearRow ? static_cast<int16_t>(32768.0f * g_zCurve.nearK / g_zCurve.farK) : static_cast<int16_t>(0);
            const float zz = zRow * zRow * s.invScale * (nearRow ? g_zCurve.nearK : g_zCurve.farK);
            const float invDist = fastInvSqrt(d2 + s.H * s.H);
            float deep = (s.below || s.detail == 0) ? 0.0f : clarity_ * zz * fastReciprocal(1.0f + clarity_ * invDist);
            deep = deep > 16383.0f ? 16383.0f : deep;
            o.deep = 0;
            o.mulq = 0;
            o.foam = 0;
            o.mulf = 0;
            if (deep >= 2.0f)
            {
                o.deep = static_cast<int16_t>(deep);
                const float q = 2097152.0f * fastReciprocal(static_cast<float>(o.deep));
                o.mulq = static_cast<uint16_t>(q > 65535.0f ? 65535.0f : q);
                float foam = foam_ > 0.0f ? (0.06f + 0.3f * foam_) * zz : 0.0f;
                foam = foam > deep ? deep : foam;
                if (foam >= 2.0f)
                {
                    o.foam = static_cast<int16_t>(foam);
                    const float m = 2097152.0f * fastReciprocal(static_cast<float>(o.foam));
                    o.mulf = static_cast<uint16_t>(m > 65535.0f ? 65535.0f : m);
                }
            }
        }

        for (int gy = first; gy <= last; ++gy)
        {
            const int at = gy - first;
            Simd::WaterRow &o = rows[at];
            if (!o.live || anchor[at])
                continue;
            int lo = at - 1, hi = at + 1;
            while (lo >= 0 && !(rows[lo].live && anchor[lo]))
                --lo;
            while (hi <= last - first && !(rows[hi].live && anchor[hi]))
                ++hi;
            if (lo < 0 || hi > last - first || hi - lo > 4)
            {
                colours(o, elevOf[at], smaxOf[at], zOf[at]);
                continue;
            }
            const Simd::WaterRow &A = rows[lo];
            const Simd::WaterRow &B = rows[hi];
            const int32_t t = ((at - lo) << 8) / (hi - lo);
            const auto lerp = [t](int16_t a, int16_t b) -> int16_t { return static_cast<int16_t>(a + (((static_cast<int32_t>(b) - a) * t) >> 8)); };
            for (int ch = 0; ch < 4; ++ch)
            {
                o.a[ch] = lerp(A.a[ch], B.a[ch]);
                o.d[ch] = static_cast<int16_t>(lerp(static_cast<int16_t>(A.a[ch] + A.d[ch]), static_cast<int16_t>(B.a[ch] + B.d[ch])) - o.a[ch]);
                o.body[ch] = lerp(A.body[ch], B.body[ch]);
                o.foamc[ch] = lerp(A.foamc[ch], B.foamc[ch]);
                o.sun[ch] = lerp(A.sun[ch], B.sun[ch]);
            }
            o.fk = lerp(A.fk, B.fk);
        }
    }
}
