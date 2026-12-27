#include "Rendering/Environment/Water/Shared.hpp"
#include "Rendering/Renderer.hpp"

namespace pip3D
{
    using namespace detail::water;
    void Water::splash(const Vector3 &at, float strength) noexcept
    {
        strength = clamp(strength, 0.05f, 3.0f);
        int slot = rippleCount_;
        if (slot >= kRipples)
        {
            slot = 0;
            for (int i = 1; i < kRipples; ++i)
                slot = ripples_[i].age > ripples_[slot].age ? i : slot;
        }
        else
            ++rippleCount_;
        ripples_[slot] = Ripple{at.x, at.z, 0.0f, strength};
        if (drops_)
        {
            EmitterConfig c = spray();
            c.speed = 1.6f + 1.4f * strength;
            c.sizeFrom = 0.26f * (0.7f + 0.3f * strength);
            c.sizeTo = 0.1f;
            c.alpha = 1.0f;
            drops_->burst(c, Vector3(at.x, height(at.x, at.z) + 0.02f, at.z), Vector3(0.0f, 1.0f, 0.0f),
                          6 + static_cast<int>(9.0f * strength));
        }
    }

    bool Water::cast(const Vector3 &from, const Vector3 &dir, float maxDist, Vector3 &hit) const noexcept
    {
        if (dir.y > -1e-5f && dir.y < 1e-5f)
            return false;
        float t = (level_ - from.y) / dir.y;
        for (int i = 0; i < 3 && t > 0.0f && t <= maxDist; ++i)
        {
            const float x = from.x + dir.x * t, z = from.z + dir.z * t;
            t = (height(x, z) - from.y) / dir.y;
        }
        if (!(t > 0.0f && t <= maxDist))
            return false;
        const Vector3 p(from.x + dir.x * t, from.y + dir.y * t, from.z + dir.z * t);
        bool inside = bodyCount_ == 0;
        for (int i = 0; i < bodyCount_ && !inside; ++i)
            inside = p.x > body_[i].minX && p.x < body_[i].maxX && p.z > body_[i].minZ && p.z < body_[i].maxZ;
        if (!inside)
            return false;
        hit = p;
        return true;
    }

    void Water::drawRipples(const Shade &s, int first, int last, const Simd::WaterRow *rows) const noexcept
    {
        if (s.below || !rippleCount_ || s.detail == 0)
            return;
        const ScreenProjector &P = s.P;
        uint16_t *fb = s.fb;
        const uint16_t *zb = s.zb;

        for (int gy = first; gy <= last; ++gy)
        {
            const Simd::WaterRow &o = rows[gy - first];
            if (!o.live)
                continue;
            const float v = static_cast<float>(gy) + 0.5f - P.centerY;
            Hit h0, h1;
            if (!solve(P, s.a0, s.b0, s.w0, s.u0, v, h0) || !solve(P, s.a0, s.b0, s.w0, s.u1, v, h1))
                continue;
            const float dx = (h1.x - h0.x) * s.invCols, dz = (h1.z - h0.z) * s.invCols;
            const float qa = dx * dx + dz * dz;
            if (qa < 1e-12f)
                continue;
            const float invQa = fastReciprocal(qa);
            const int32_t zRow = static_cast<int32_t>(zCode(P.wScale * 2.0f * fastReciprocal(h0.w + h1.w)));
            const int32_t zTol = (zRow >> 5) + 3;
            const int32_t row = (gy - s.bandTop) * SURFACE_WIDTH;

            for (int k = 0; k < rippleCount_; ++k)
            {
                const Ripple &rp = ripples_[k];
                const float fade = 1.0f - rp.age / rippleLife(rp.power);
                const float amp = rp.power * fade * fade;
                const float radius = 0.06f + (0.45f + 0.35f * rp.power) * rp.age;
                const float width = 0.06f + 0.12f * rp.age;
                const float reach = radius + kRingSpan * width;
                const float inner = radius - kRingSpan * width;
                const float foamR = 0.18f + 0.25f * rp.power;
                const float foamK = rp.age < 0.8f ? rp.power * (1.0f - rp.age * 1.25f) : 0.0f;
                const float crest = rp.age < 0.9f ? 0.35f * amp : 0.0f;

                const float px0 = h0.x - rp.x, pz0 = h0.z - rp.z;
                const float qb = px0 * dx + pz0 * dz;
                const float qc = px0 * px0 + pz0 * pz0 - reach * reach;
                const float disc = qb * qb - qa * qc;
                if (disc <= 0.0f)
                    continue;
                const float root = disc * fastInvSqrt(disc);
                const float xl = (-qb - root) * invQa, xr = (-qb + root) * invQa;
                if (xr < 0.0f || xl > s.columns - 1.0f)
                    continue;
                const int x0 = xl < 0.0f ? 0 : static_cast<int>(xl);
                const int x1 = xr > s.columns - 1.0f ? SURFACE_WIDTH - 1 : static_cast<int>(xr) + 1;
                int holeA = x1 + 1, holeB = x1;
                {
                    const float hr = inner > foamR * 2.0f || foamK <= 0.0f ? inner : 0.0f;
                    const float hc = px0 * px0 + pz0 * pz0 - hr * hr;
                    const float hd = qb * qb - qa * hc;
                    if (hr > 0.0f && hd > 0.0f)
                    {
                        const float hroot = hd * fastInvSqrt(hd);
                        holeA = static_cast<int>((-qb - hroot) * invQa) + 2;
                        holeB = static_cast<int>((-qb + hroot) * invQa) - 2;
                    }
                }

                float ex = rp.x - s.eye.x, ez = rp.z - s.eye.z;
                const float el = fastInvSqrt(ex * ex + ez * ez + 1e-6f);
                ex *= el;
                ez *= el;
                const float invW = fastReciprocal(width);
                const float invF = fastReciprocal(foamR * foamR);
                for (int x = x0; x <= x1; ++x)
                {
                    if (x == holeA && holeB > holeA)
                    {
                        x = holeB;
                        continue;
                    }
                    const uint16_t z = zb[row + x];
                    const int32_t dzv = static_cast<int32_t>(z & kZDepthMask) - zRow;
                    if (!(z & kZShadowFlag) || dzv > zTol || dzv < -zTol)
                        continue;
                    const float wx = px0 + dx * static_cast<float>(x);
                    const float wz = pz0 + dz * static_cast<float>(x);
                    const float d2 = wx * wx + wz * wz + 1e-8f;
                    const float invD = fastInvSqrt(d2);
                    const float u = (d2 * invD - radius) * invW;
                    const int ui = static_cast<int>((u + kRingSpan) * (kRingSteps / (2.0f * kRingSpan)));
                    const bool ring = u > -kRingSpan && ui >= 0 && ui < kRingSteps;
                    const float spot = foamK > 0.0f ? foamK * expTable(d2 * invF) * (0.4f + 0.6f * grain(wx, wz)) : 0.0f;
                    if (!ring && spot < 0.02f)
                        continue;
                    const float toward = (wx * ex + wz * ez) * invD;
                    const float slope = ring ? amp * kRing.slope[ui] * toward : 0.0f;
                    const bool dark = slope > 0.0f;
                    float w = (dark ? slope : -slope) * 0.9f;
                    w = w > 0.85f ? 0.85f : w;
                    float f = spot + (ring ? crest * kRing.crest[ui] : 0.0f);
                    f = f > 0.9f ? 0.9f : f;
                    if (w < 0.02f && f < 0.02f)
                        continue;

                    const uint16_t px = fb[row + x];
                    float c[3] = {static_cast<float>((px & 0x1F) << 6), static_cast<float>(px & 0x7E0),
                                  static_cast<float>((px >> 11) << 6)};
                    for (int ch = 0; ch < 3; ++ch)
                    {
                        const float target = static_cast<float>(o.a[ch] + (dark ? o.d[ch] : 0));
                        c[ch] += (target - c[ch]) * w;
                        c[ch] += (static_cast<float>(o.foamc[ch]) - c[ch]) * f;
                    }
                    const int32_t b = static_cast<int32_t>(c[0]) + o.dith[x & 3];
                    const int32_t gg = static_cast<int32_t>(c[1]) + o.dithg[x & 3];
                    const int32_t rr = static_cast<int32_t>(c[2]) + o.dith[x & 3];
                    const uint32_t b5 = static_cast<uint32_t>(b > 2047 ? 2047 : (b < 0 ? 0 : b)) >> 6;
                    const uint32_t g6 = static_cast<uint32_t>(gg > 2047 ? 2047 : (gg < 0 ? 0 : gg)) >> 5;
                    const uint32_t r5 = static_cast<uint32_t>(rr > 2047 ? 2047 : (rr < 0 ? 0 : rr)) >> 6;
                    fb[row + x] = static_cast<uint16_t>((r5 << 11) | (g6 << 5) | b5);
                }
            }
        }
    }
}
