#include "Math/FastMath.hpp"
#include "Rendering/Lighting/Shafts/Shared.hpp"

#pragma GCC optimize("Os")

namespace pip3D::detail::shafts
{
    namespace
    {
        constexpr float kGain = 0.2f;
        constexpr float kNearest = 0.5f;
        constexpr float kRing = 1.0824f;
        constexpr int kSides = 8;

        struct View
        {
            const ScreenProjector *p;
            float invFocal, focal, zNear;

            Vector3 vec(const Vector3 &d) const
            {
                return Vector3(invFocal * (p->ax * d.x + p->ay * d.y + p->az * d.z),
                               invFocal * (p->bx * d.x + p->by * d.y + p->bz * d.z),
                               p->wx * d.x + p->wy * d.y + p->wz * d.z);
            }

            Vector3 point(const Vector3 &q) const
            {
                const Vector3 r = vec(q);
                return Vector3(r.x + invFocal * p->atx, r.y + invFocal * p->bty, r.z + p->wtx);
            }

            Form form(const Vector3 &f) const { return {f.x * invFocal, f.y * invFocal, f.z}; }
        };

        struct Bounds
        {
            const View &view;
            float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f, farthest = 0.0f;

            void add(const Vector3 &q)
            {
                const float k = view.focal * fastReciprocal(q.z);
                const float x = view.p->centerX + q.x * k, y = view.p->centerY + q.y * k;
                x0 = minf(x0, x);
                x1 = maxf(x1, x);
                y0 = minf(y0, y);
                y1 = maxf(y1, y);
                farthest = maxf(farthest, q.z);
            }

            void point(const Vector3 &q)
            {
                if (q.z >= view.zNear)
                    add(q);
            }

            void edge(const Vector3 &a, const Vector3 &b)
            {
                const float na = a.z - view.zNear, nb = b.z - view.zNear;
                if ((na < 0.0f) != (nb < 0.0f))
                {
                    Vector3 cut = a + (b - a) * (na * fastReciprocal(na - nb));
                    cut.z = view.zNear;
                    add(cut);
                }
            }
        };

        PIP3D_FORCE_INLINE float awayFromZero(float x, float eps)
        {
            return absf(x) >= eps ? x : (x < 0.0f ? -eps : eps);
        }

        Vector3 unit(const Vector3 &v) { return v * fastInvSqrt(v.dot(v) + 1e-20f); }

        void setSlab(Beam &b, int i, const Form &form, float low, float high)
        {
            low = awayFromZero(low, 1e-3f);
            high = awayFromZero(high, 1e-3f);
            const float kl = fastReciprocal(low), kh = fastReciprocal(high);
            b.plane[i] = {form.a * kl, form.b * kl, form.c * kl};
            b.plane[i + 1] = {form.a * kh, form.b * kh, form.c * kh};
            b.entries = static_cast<uint8_t>(b.entries | (low > 0.0f ? 1u << i : 0u) | (high < 0.0f ? 2u << i : 0u));
        }

        bool makeCone(const View &view, const Shaft &sh, Beam &b, Bounds &box, float &radius, float &depth)
        {
            const Vector3 n = unit(view.vec(sh.direction));
            Vector3 apex = view.point(sh.position);
            if (apex.dot(apex) < 1e-3f)
                apex -= n * 0.04f;

            float sine, cosine;
            fastSinCos(clamp(sh.angle, 1.0f, 85.0f) * kDegToRad, sine, cosine);
            const float c2 = cosine * cosine;
            const float h = apex.dot(n), a2 = apex.dot(apex);
            const float p = awayFromZero(h * h - c2 * a2, 1e-4f * (c2 * a2 + h * h) + 1e-7f);
            const float invP = fastReciprocal(p);

            b.mid = view.form((n * h - apex * c2) * invP);
            b.num = view.form(n.cross(apex) * fastReciprocal(sine));
            b.cx = view.form(Vector3(0.0f, -apex.z, apex.y));
            b.cy = view.form(Vector3(apex.z, 0.0f, -apex.x));
            b.cz = view.form(Vector3(-apex.y, apex.x, 0.0f));
            b.halfK = cosine * sine * absf(invP);
            b.cap = view.form(n);
            b.axis = b.cap;
            b.prism = false;
            b.entries = 0;
            setSlab(b, 4, b.cap, h, h + sh.range);
            b.invLength = fastReciprocal(sh.range);
            b.start = h * b.invLength;
            b.inside = p > 0.0f;
            b.backward = h > 0.0f;
            const float off = (a2 - h * h) * c2;
            const float on = h * h * sine * sine;
            b.soften = b.inside ? 1.0f : (on > 1e-6f ? clamp(2.0f - off * fastReciprocal(on), 0.0f, 1.0f) : 0.0f);

            if (apex.z > view.zNear)
            {
                const float k = view.focal * fastReciprocal(apex.z);
                const float x = view.p->centerX + apex.x * k, y = view.p->centerY + apex.y * k;
                if (x > -16.0f && x < SURFACE_WIDTH + 16.0f && y > -16.0f && y < SCREEN_HEIGHT + 16.0f)
                {
                    const int cx = static_cast<int>(x), cy = static_cast<int>(y);
                    b.tipX0 = static_cast<int16_t>(std::max(cx - 8, 0) & ~31);
                    b.tipX1 = static_cast<int16_t>((cx + 8) | 31);
                    b.tipY0 = static_cast<int16_t>(cy - 12);
                    b.tipY1 = static_cast<int16_t>(cy + 12);
                }
            }

            const float reach = sh.range * sine * fastReciprocal(cosine);
            radius = 0.5f * reach;
            depth = apex.z + n.z * sh.range * 0.5f;

            const Vector3 up = absf(n.y) < 0.9f ? Vector3(0.0f, 1.0f, 0.0f) : Vector3(1.0f, 0.0f, 0.0f);
            const Vector3 e1 = unit(n.cross(up));
            const Vector3 e2 = n.cross(e1);
            const Vector3 centre = apex + n * sh.range;
            Vector3 ring[kSides];
            for (int i = 0; i < kSides; ++i)
            {
                float s, c;
                fastSinCos(static_cast<float>(i) * (kTwoPi / kSides), s, c);
                ring[i] = centre + (e1 * c + e2 * s) * (reach * kRing);
            }
            box.point(apex);
            for (int i = 0; i < kSides; ++i)
            {
                box.point(ring[i]);
                box.edge(apex, ring[i]);
                box.edge(ring[i], ring[(i + 1) % kSides]);
            }
            return true;
        }

        bool makeWindow(const View &view, const Shaft &sh, Beam &b, Bounds &box, float &radius, float &depth)
        {
            Vector3 corner = view.point(sh.position);
            Vector3 a = view.vec(sh.sideA), c = view.vec(sh.sideB);
            const float edge = clamp(sh.soft, 0.05f, 0.5f);
            const float grow = edge * fastReciprocal(2.0f - edge);
            corner -= (a + c) * (0.5f * grow);
            a = a * (1.0f + grow);
            c = c * (1.0f + grow);
            const Vector3 n = unit(view.vec(sh.direction));
            const Vector3 along = n * sh.range;
            const Vector3 ca = c.cross(along);
            const float det = a.dot(ca);
            if (absf(det) < 1e-5f)
                return false;
            const float invDet = fastReciprocal(det);
            const Vector3 r0 = ca * invDet, r1 = along.cross(a) * invDet, r2 = a.cross(c) * invDet;
            const float k0 = r0.dot(corner), k1 = r1.dot(corner), k2 = r2.dot(corner);

            const float wa = a.dot(a), wc = c.dot(c);
            const float shorter = minf(wa, wc);
            const float width = shorter * fastInvSqrt(shorter + 1e-12f);
            const float lead = minf(0.5f * width, kWindowLead) * fastReciprocal(sh.range);

            const Vector3 u = r0 * 2.0f, w = r1 * 2.0f;
            const float p0 = -(2.0f * k0 + 1.0f), p1 = -(2.0f * k1 + 1.0f);

            b.mid = {0.0f, 0.0f, 0.0f};
            b.num = view.form(w * p0 - u * p1);
            const float steep = 8.0f * fastInvSqrt(b.num.a * b.num.a + b.num.b * b.num.b + 1e-20f);
            b.inwardU = b.num.a * steep;
            b.inwardV = b.num.b * steep;
            b.cx = view.form(u);
            b.cy = view.form(w);
            b.cz = {0.0f, 0.0f, 0.0f};
            b.halfK = 0.0f;
            b.cap = view.form(r2);
            b.axis = view.form(n);
            b.prism = true;
            b.entries = 0;
            setSlab(b, 0, b.cx, -1.0f - p0, 1.0f - p0);
            setSlab(b, 2, b.cy, -1.0f - p1, 1.0f - p1);
            setSlab(b, 4, b.cap, k2 - lead, k2 + 1.0f);
            b.invLength = 1.0f;
            b.start = k2;
            b.inside = b.entries == 0;
            b.backward = false;
            const float off = maxf(maxf(absf(p0), absf(p1)),
                                   absf(2.0f * k2 + 1.0f - lead) * fastReciprocal(1.0f + lead));
            b.soften = clamp(2.0f - off, 0.0f, 1.0f);

            radius = 0.5f * width;
            const Vector3 centre = corner + (a + c) * 0.5f;
            depth = centre.z + along.z * 0.5f;

            Vector3 corners[8];
            for (int i = 0; i < 8; ++i)
                corners[i] = corner + (i & 1 ? a : Vector3(0.0f, 0.0f, 0.0f)) + (i & 2 ? c : Vector3(0.0f, 0.0f, 0.0f)) +
                             (i & 4 ? along : along * -lead);
            for (int i = 0; i < 8; ++i)
            {
                box.point(corners[i]);
                for (int bit = 1; bit < 8; bit <<= 1)
                    if (!(i & bit))
                        box.edge(corners[i], corners[i | bit]);
            }
            return true;
        }

        bool makeBeam(const View &view, const Shaft &sh, float density, float glare, Beam &b)
        {
            if (!(sh.intensity > 0.0f && sh.range > 0.05f && density > 0.0f && sh.direction.dot(sh.direction) > 1e-10f))
                return false;

            b.tipX0 = 1;
            b.tipX1 = 0;
            Bounds box{view};
            float radius = 0.0f, depth = 0.0f;
            const bool made = sh.angle > 0.0f ? makeCone(view, sh, b, box, radius, depth)
                                              : makeWindow(view, sh, b, box, radius, depth);
            if (!made || box.x1 < -2.0f || box.y1 < -2.0f || box.x0 > SURFACE_WIDTH + 2.0f ||
                box.y0 > SCREEN_HEIGHT + 2.0f)
                return false;

            b.x0 = static_cast<int16_t>(maxf(box.x0 - 2.0f, 0.0f));
            b.x1 = static_cast<int16_t>(minf(box.x1 + 2.0f, SURFACE_WIDTH - 1.0f));
            b.y0 = static_cast<int16_t>(maxf(box.y0 - 2.0f, 0.0f));
            b.y1 = static_cast<int16_t>(minf(box.y1 + 2.0f, SCREEN_HEIGHT - 1.0f));
            if (b.x1 - b.x0 < 96 && b.y1 - b.y0 < 96)
                b.tipX1 = static_cast<int16_t>(b.tipX0 - 1);

            b.gain = 0.5f * kGain * sh.intensity * density;
            b.glare = 0.9f * glare;
            b.qMax = fastReciprocal(maxf(view.zNear, kNearest));
            b.qMin = fastReciprocal(maxf(box.farthest, 1.0f));

            const float pixels = radius * view.focal * fastReciprocal(maxf(depth, view.zNear));
            const float soft = maxf(clamp(sh.soft, 0.05f, 1.0f), minf(2.0f * fastReciprocal(maxf(pixels, 2.0f)), 1.0f));
            b.soft = static_cast<uint16_t>(256.0f * fastReciprocal(soft) + 0.5f);
            b.red = sh.color.r5();
            b.green = sh.color.g6();
            b.blue = sh.color.b5();
            return true;
        }
    }

    int makeBeams(const ShaftFrame &f, Beam *out)
    {
        const ScreenProjector &p = *f.view;
        const float g = fastReciprocal(p.bx * p.bx + p.by * p.by + p.bz * p.bz);
        const float focal = fastInvSqrt(g);
        const View view = {f.view, g * focal, focal, f.zNear};

        int n = 0;
        for (int i = 0; i < f.shaftCount && n < Shafts::kMax; ++i)
            if (makeBeam(view, f.shafts[i], f.density, f.glare, out[n]))
                ++n;
        for (int i = 0; i < f.lampCount && n < Shafts::kMax; ++i)
        {
            const Lamp &l = f.lamps[i];
            const bool window = isWindow(l);
            if (!(l.beam > 0.0f && l.intensity > 0.0f && (window || l.angle > 0.5f)))
                continue;
            const float power = l.beam * lampPower(l, f.clock, i);
            Shaft s = window ? windowShaft(l.position, l.sideA, l.sideB, l.direction, l.color, l.range, power)
                             : spotShaft(l.position, l.direction, l.color, l.range, l.angle, power);
            s.soft = clamp(window ? l.soft : l.soft + 0.4f, 0.05f, 1.0f);
            if (makeBeam(view, s, f.density, f.glare, out[n]))
                ++n;
        }
        return n;
    }
}
