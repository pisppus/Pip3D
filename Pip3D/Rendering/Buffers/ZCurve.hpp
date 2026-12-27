#pragma once

#include <cstdint>

#include "Core/Platform.hpp"
#include "Core/Display.hpp"
#include "Math/FastMath.hpp"

namespace pip3D
{
    inline constexpr uint16_t kZDepthMask = 0x7FFFu;
    inline constexpr uint16_t kZShadowFlag = 0x8000u;
    inline constexpr uint16_t kZDepthMax = 0x7FFEu;
    inline constexpr uint16_t kZClearDepth = 0x0000u;

    inline constexpr float kZUnits = 16383.0f;
    inline constexpr int32_t kZDepthShift = 14;
    inline constexpr float kZDepthScale = static_cast<float>(1 << kZDepthShift);

    struct ZCurve
    {
        float knee;
        float farK;
        float nearK;
        float kneeCode;
        float nearBias;
        float invFarK;
        float invNearK;
        float farGain;
        float nearGain;
        float nearBiasFx;
        uint32_t kneeI;
        uint32_t kneeCodeI;
        uint32_t farQ16;
        uint32_t nearMul;
    };

    inline ZCurve g_zCurve{};

    inline constexpr float kZNearK = 0.5f;
    static_assert(1.0f / kZNearK == 2.0f, "the integer decode multiplies by 1 / kZNearK");

    inline void zCurveSet(float knee) noexcept
    {
        constexpr float kMin = 64.0f;
        knee = knee < kMin ? kMin : (knee > kZUnits ? kZUnits : knee);
        ZCurve &c = g_zCurve;
        const float nearK = kZNearK;
        const float farK = (static_cast<float>(kZDepthMax) - nearK * (kZUnits - knee)) / knee;
        c.knee = knee;
        c.nearK = nearK;
        c.farK = farK;
        c.kneeCode = farK * knee;
        c.nearBias = c.kneeCode - nearK * knee;
        c.invFarK = 1.0f / farK;
        c.invNearK = 1.0f / nearK;
        c.farGain = farK * kZDepthScale;
        c.nearGain = nearK * kZDepthScale;
        c.nearBiasFx = c.nearBias * kZDepthScale;
        c.kneeI = static_cast<uint32_t>(knee);
        c.kneeCodeI = static_cast<uint32_t>(c.kneeCode);
        c.farQ16 = static_cast<uint32_t>(65536.0f / farK + 0.5f);
        c.nearMul = 2u;
    }

    inline const bool g_zCurveReady = (zCurveSet(512.0f), true);
    inline constexpr float kSteepPlane = 6.25e12f;

    PIP3D_FORCE_INLINE int32_t zWrap32(float v) noexcept
    {
        const int32_t r = static_cast<int32_t>(v);
        if (likely(r != INT32_MAX && r != INT32_MIN))
            return r;
        const int32_t n = static_cast<int32_t>(v * (1.0f / 4294967296.0f) + (v >= 0.0f ? 0.5f : -0.5f));
        return static_cast<int32_t>(v - static_cast<float>(n) * 4294967296.0f);
    }

    PIP3D_FORCE_INLINE int32_t zSubMul(int32_t a, int32_t b, int32_t c) noexcept
    {
        return static_cast<int32_t>(static_cast<uint32_t>(a) - static_cast<uint32_t>(b) * static_cast<uint32_t>(c));
    }

    struct ZMap
    {
        float gain;
        float bias;
        bool exact;
    };

    PIP3D_FORCE_INLINE ZMap zMapFar() noexcept
    {
        return {g_zCurve.farGain, 0.0f, false};
    }

    PIP3D_FORCE_INLINE ZMap zMapOf(float z0, float z1, float z2) noexcept
    {
        const ZCurve &c = g_zCurve;

        const float hi = z0 > z1 ? (z0 > z2 ? z0 : z2) : (z1 > z2 ? z1 : z2);
        if (hi <= c.knee)
            return {c.farGain, 0.0f, false};
        const float lo = z0 < z1 ? (z0 < z2 ? z0 : z2) : (z1 < z2 ? z1 : z2);
        if (lo >= c.knee)
            return {c.nearGain, c.nearBiasFx, false};
        if (!(lo < c.knee && hi > c.knee))
            return {c.farGain, 0.0f, false};
        return {kZDepthScale, 0.0f, true};
    }

    template <typename V, int NPersp, typename Draw>
    PIP3D_NOINLINE bool zSplit(const V &a, const V &b, const V &c, Draw &&draw) noexcept
    {
        static_assert(sizeof(V) % sizeof(float) == 0);
        constexpr int kN = static_cast<int>(sizeof(V) / sizeof(float));
        const float knee = g_zCurve.knee;
        const V in[3] = {a, b, c};
        V poly[2][4];
        int count[2] = {0, 0};
        for (int e = 0; e < 3; ++e)
        {
            const V &p = in[e];
            const V &q = in[e == 2 ? 0 : e + 1];
            const int sp = p.z > knee ? 1 : 0;
            const int sq = q.z > knee ? 1 : 0;
            poly[sp][count[sp]++] = p;
            if (sp != sq)
            {
                const V &lo = sp ? q : p;
                const V &hi = sp ? p : q;
                const float t = (knee - lo.z) * fastReciprocal(hi.z - lo.z);
                const float *fp = reinterpret_cast<const float *>(&lo);
                const float *fq = reinterpret_cast<const float *>(&hi);
                V cut;
                float *o = reinterpret_cast<float *>(&cut);
                for (int i = 0; i < kN; ++i)
                    o[i] = fp[i] + t * (fq[i] - fp[i]);
                const float inv = fastReciprocal(knee);
                for (int i = 3; i < 3 + NPersp; ++i)
                    o[i] = (fp[i] * lo.z + t * (fq[i] * hi.z - fp[i] * lo.z)) * inv;
                cut.z = knee;
                poly[0][count[0]++] = cut;
                poly[1][count[1]++] = cut;
            }
        }
        bool drew = false;
        for (int s = 0; s < 2; ++s)
        {
            if (count[s] >= 3)
                drew |= draw(poly[s][0], poly[s][1], poly[s][2]);
            if (count[s] == 4)
                drew |= draw(poly[s][0], poly[s][2], poly[s][3]);
        }
        return drew || count[0] + count[1] < 3;
    }

    PIP3D_FORCE_INLINE uint32_t zCode(float z) noexcept
    {
        const ZCurve &c = g_zCurve;
        const float v = z <= c.knee ? z * c.farK : z * c.nearK + c.nearBias;
        const int32_t i = static_cast<int32_t>(v);
        return i < 1 ? 1u : (i > static_cast<int32_t>(kZDepthMax) ? static_cast<uint32_t>(kZDepthMax) : static_cast<uint32_t>(i));
    }

    PIP3D_FORCE_INLINE float zOfCode(uint32_t code) noexcept
    {
        const ZCurve &c = g_zCurve;
        const float v = static_cast<float>(code);
        return v <= c.kneeCode ? v * c.invFarK : (v - c.nearBias) * c.invNearK;
    }

    PIP3D_FORCE_INLINE uint32_t zUnitsOfCode(uint32_t code) noexcept
    {
        const ZCurve &c = g_zCurve;
        const uint32_t z = code <= c.kneeCodeI ? (code * c.farQ16 + 32768u) >> 16 : c.kneeI + (code - c.kneeCodeI) * c.nearMul;
        return z ? z : 1u;
    }

    PIP3D_FORCE_INLINE uint32_t zCellUnits(uint32_t cell) noexcept
    {
        const uint32_t code = cell & kZDepthMask;
        return code ? zUnitsOfCode(code) : 0u;
    }

    class ZKnee
    {
    public:
        void sample(const uint16_t *band) noexcept
        {
            constexpr uint32_t kW = SURFACE_WIDTH;
            for (uint32_t y = 0; y < SCREEN_BAND_HEIGHT; y += 8)
            {
                const uint16_t *row = band + y * kW;
                for (uint32_t x = (y & 8u); x < kW; x += 16)
                {
                    const uint32_t cell = row[x];
                    const uint32_t code = cell & kZDepthMask;
                    if (code && !(cell & kZShadowFlag))
                    {
                        ++hist_[code >> 7];
                        ++total_;
                    }
                }
            }
        }

        void next() noexcept
        {
            if (!auto_)
                return;
            if (total_ >= 64)
            {
                const uint32_t want = total_ / 50u;
                uint32_t acc = 0;
                int bin = 255;
                for (; bin > 0; --bin)
                {
                    acc += hist_[bin];
                    if (acc > want)
                        break;
                }
                const float target = zOfCode((static_cast<uint32_t>(bin) << 7) + 127u) * 1.25f;
                if (target > knee_ * 1.1f)
                    knee_ = target;
                else if (target < knee_ * 0.75f)
                    knee_ += (target - knee_) * 0.15f;
                knee_ = knee_ < 64.0f ? 64.0f : (knee_ > kZUnits ? kZUnits : knee_);
            }
            for (uint16_t &h : hist_)
                h = 0;
            total_ = 0;
            zCurveSet(knee_);
        }

        void setAuto(bool on) noexcept { auto_ = on; }
        void fix(float knee) noexcept
        {
            auto_ = false;
            knee_ = knee;
            zCurveSet(knee_);
        }

    private:
        uint16_t hist_[256] = {};
        uint32_t total_ = 0;
        float knee_ = 2048.0f;
        bool auto_ = true;
    };
}
