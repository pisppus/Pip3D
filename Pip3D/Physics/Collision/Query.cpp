#include <cfloat>

#include "Physics/Shared.hpp"
#include "Physics/Collision/StaticBoxes.hpp"

namespace pip3D
{
    namespace detail
    {
        using namespace narrow;
        bool raycastShape(const ShapeRef &s, const Ray &ray, float maxT, float &tHit, Vector3 &nHit)
        {
            const Quaternion qi = s.q.conjugate();
            const Vector3 o = qi.rotate(ray.origin - s.c);
            const Vector3 d = qi.rotate(ray.direction);
            float t = -1.0f;
            Vector3 n;
            auto sphere = [&](const Vector3 &c, float r, float &ts, Vector3 &ns) -> bool {
                const Vector3 m = o - c;
                const float b = m.dot(d), cc = m.dot(m) - r * r;
                if (cc > 0.0f && b > 0.0f)
                    return false;
                const float disc = b * b - cc;
                if (disc < 0.0f || cc <= 0.0f)
                    return false;
                ts = -b - sqrtf(disc);
                ns = (o + d * ts - c) * (1.0f / r);
                return true;
            };
            switch (s.type)
            {
            case Shape::Sphere:
                if (!sphere(Vector3(), s.r, t, n))
                    return false;
                break;
            case Shape::Capsule: {
                float hl = s.half.y - s.r;
                hl = hl > 0.0f ? hl : 0.0f;
                const float r = s.r;
                if (o.x * o.x + o.z * o.z <= r * r && absf(o.y) <= hl)
                    return false;
                float best = FLT_MAX;
                const float a = d.x * d.x + d.z * d.z;
                if (a > 1e-12f)
                {
                    const float b = o.x * d.x + o.z * d.z, c = o.x * o.x + o.z * o.z - r * r;
                    const float disc = b * b - a * c;
                    if (disc >= 0.0f)
                    {
                        const float tc = (-b - sqrtf(disc)) / a;
                        const float y = o.y + d.y * tc;
                        if (tc >= 0.0f && absf(y) <= hl)
                        {
                            best = tc;
                            n = Vector3(o.x + d.x * tc, 0.0f, o.z + d.z * tc) * (1.0f / r);
                        }
                    }
                }
                for (int k = 0; k < 2; ++k)
                {
                    float ts;
                    Vector3 ns;
                    if (sphere(Vector3(0.0f, k ? hl : -hl, 0.0f), r, ts, ns) && ts >= 0.0f && ts < best)
                        best = ts, n = ns;
                }
                if (best == FLT_MAX)
                    return false;
                t = best;
                break;
            }
            case Shape::Box: {
                float lo = 0.0f, hi = maxT;
                int ax = -1;
                const float oo[3] = {o.x, o.y, o.z}, dd[3] = {d.x, d.y, d.z}, hh[3] = {s.half.x, s.half.y, s.half.z};
                float sg = 1.0f;
                for (int i = 0; i < 3; ++i)
                {
                    if (absf(dd[i]) < 1e-12f)
                    {
                        if (oo[i] < -hh[i] || oo[i] > hh[i])
                            return false;
                        continue;
                    }
                    const float inv = 1.0f / dd[i];
                    float t0 = (-hh[i] - oo[i]) * inv, t1 = (hh[i] - oo[i]) * inv;
                    float sgn = -1.0f;
                    if (t0 > t1)
                    {
                        const float tmp = t0;
                        t0 = t1;
                        t1 = tmp;
                        sgn = 1.0f;
                    }
                    if (t0 > lo)
                        lo = t0, ax = i, sg = sgn;
                    hi = t1 < hi ? t1 : hi;
                    if (lo > hi)
                        return false;
                }
                if (ax < 0)
                    return false;
                t = lo;
                n = Vector3(ax == 0 ? sg : 0.0f, ax == 1 ? sg : 0.0f, ax == 2 ? sg : 0.0f);
                break;
            }
            default: {
                Poly p;
                Phys::poly(s, p);
                float lo = 0.0f, hi = maxT;
                int bf = -1;
                for (int i = 0; i < p.nf; ++i)
                {
                    const float num = p.f[i].d - p.f[i].n.dot(o), den = p.f[i].n.dot(d);
                    if (absf(den) < 1e-12f)
                    {
                        if (num < 0.0f)
                            return false;
                        continue;
                    }
                    const float tt = num / den;
                    if (den < 0.0f)
                    {
                        if (tt > lo)
                            lo = tt, bf = i;
                    }
                    else
                        hi = tt < hi ? tt : hi;
                    if (lo > hi)
                        return false;
                }
                if (bf < 0)
                    return false;
                t = lo;
                n = p.f[bf].n;
                break;
            }
            }
            if (t < 0.0f || t > maxT)
                return false;
            tHit = t;
            nHit = s.q.rotate(n);
            return true;
        }
    }

    using namespace detail;
    namespace
    {
        PIP3D_FORCE_INLINE bool overlaps(const AABB &a, const AABB &b)
        {
            return a.min.x <= b.max.x && a.max.x >= b.min.x && a.min.y <= b.max.y && a.max.y >= b.min.y && a.min.z <= b.max.z && a.max.z >= b.min.z;
        }

        PIP3D_FORCE_INLINE bool slab(const Vector3 &o, const Vector3 &inv, const AABB &b, float maxT)
        {
            float x0 = (b.min.x - o.x) * inv.x, x1 = (b.max.x - o.x) * inv.x;
            float y0 = (b.min.y - o.y) * inv.y, y1 = (b.max.y - o.y) * inv.y;
            float z0 = (b.min.z - o.z) * inv.z, z1 = (b.max.z - o.z) * inv.z;
            const float lo = (x0 < x1 ? x0 : x1) > (y0 < y1 ? y0 : y1) ? (x0 < x1 ? x0 : x1) : (y0 < y1 ? y0 : y1);
            const float hi = (x0 > x1 ? x0 : x1) < (y0 > y1 ? y0 : y1) ? (x0 > x1 ? x0 : x1) : (y0 > y1 ? y0 : y1);
            const float lo2 = lo > (z0 < z1 ? z0 : z1) ? lo : (z0 < z1 ? z0 : z1);
            const float hi2 = hi < (z0 > z1 ? z0 : z1) ? hi : (z0 > z1 ? z0 : z1);
            return lo2 <= hi2 && hi2 >= 0.0f && lo2 <= maxT;
        }
    }

    bool PhysicsWorld::raycast(const Ray &ray, RaycastHit &hit, float maxDistance, uint32_t mask) const
    {
        hit = RaycastHit();
        Vector3 d = ray.direction;
        const float l = d.length();
        if (l < 1e-9f)
            return false;
        d *= 1.0f / l;
        const Ray r(ray.origin, d);
        const Vector3 inv(fabsf(d.x) > 1e-12f ? 1.0f / d.x : (d.x < 0.0f ? -1e30f : 1e30f), fabsf(d.y) > 1e-12f ? 1.0f / d.y : (d.y < 0.0f ? -1e30f : 1e30f),
                          fabsf(d.z) > 1e-12f ? 1.0f / d.z : (d.z < 0.0f ? -1e30f : 1e30f));
        float best = maxDistance;
        if (boxes_ && (mask & 1u))
        {
            RaycastHit bh;
            if (boxes_->raycast(r, bh, best) && bh.distance < best)
            {
                best = bh.distance;
                hit = bh;
            }
        }
        for (int i = 0; i < sapCount_; ++i)
        {
            Body *b = slots_[sap_[i]];
            if (!(mask & (1u << b->layer_)) || (b->flags_ & Body::kTrigger))
                continue;
            if (!slab(ray.origin, inv, b->box_, best))
                continue;
            float t;
            Vector3 n;
            ShapeRef s;
            s.set(*b);
            if (raycastShape(s, r, best, t, n) && t < best)
            {
                best = t;
                hit.hit = true;
                hit.distance = t;
                hit.point = r.at(t);
                hit.normal = n;
                hit.body = b;
            }
        }
        return hit.hit;
    }

    int PhysicsWorld::overlap(const Vector3 &center, float radius, Body **out, int max, uint32_t mask) const
    {
        ShapeRef probe;
        probe.sphere(center, radius);
        const AABB q(center - Vector3(radius, radius, radius), center + Vector3(radius, radius, radius));
        int n = 0;
        for (int i = 0; i < sapCount_ && n < max; ++i)
        {
            Body *b = slots_[sap_[i]];
            if (!(mask & (1u << b->layer_)) || !overlaps(q, b->box_))
                continue;
            ShapeRef s;
            s.set(*b);
            Contact c;
            if (collide(probe, s, 0.0f, c, nullptr) && c.sep[0] < 0.0f)
                out[n++] = b;
        }
        return n;
    }

    Vector3 PhysicsWorld::pushOut(const Vector3 &center, float radius, uint32_t mask) const
    {
        ShapeRef probe;
        probe.sphere(center, radius);
        return push(probe, mask);
    }

    Vector3 PhysicsWorld::pushOut(const Vector3 &bottom, float radius, float height, uint32_t mask) const
    {
        const float hh = height * 0.5f > radius ? height * 0.5f : radius;
        ShapeRef probe;
        probe.capsule(bottom + Vector3(0.0f, hh, 0.0f), hh, radius);
        return push(probe, mask);
    }

    Vector3 PhysicsWorld::push(ShapeRef &probe, uint32_t mask) const
    {
        const Vector3 start = probe.c;
        const auto resolve = [&probe](const ShapeRef &s) {
            Contact c;
            if (!collide(probe, s, 0.0f, c, nullptr))
                return;
            float d = c.sep[0];
            for (int k = 1; k < c.count; ++k)
                d = c.sep[k] < d ? c.sep[k] : d;
            if (d < 0.0f)
                probe.c += c.n * d;
        };
        for (int pass = 0; pass < 3; ++pass)
        {
            const AABB q(probe.c - probe.half, probe.c + probe.half);
            const Vector3 before = probe.c;
            for (int i = 0; i < sapCount_; ++i)
            {
                const Body *b = slots_[sap_[i]];
                if (!(mask & (1u << b->layer_)) || (b->flags_ & Body::kTrigger) || !overlaps(q, b->box_))
                    continue;
                ShapeRef s;
                s.set(*b);
                resolve(s);
            }
            if (boxes_ && (mask & 1u))
                boxes_->query(q, [&](int bi) {
                    const AABB bx = boxes_->box(bi);
                    ShapeRef s;
                    s.box((bx.min + bx.max) * 0.5f, (bx.max - bx.min) * 0.5f);
                    resolve(s); });
            if ((probe.c - before).lengthSquared() < 1e-8f)
                break;
        }
        return probe.c - start;
    }
}
