#include <cfloat>

#include "Physics/Shared.hpp"

namespace pip3D::detail
{
    using namespace narrow;
    namespace
    {
        PIP3D_FORCE_INLINE Vector3 vmin(const Vector3 &a, const Vector3 &b)
        {
            return Vector3(a.x < b.x ? a.x : b.x, a.y < b.y ? a.y : b.y, a.z < b.z ? a.z : b.z);
        }
        PIP3D_FORCE_INLINE Vector3 vmax(const Vector3 &a, const Vector3 &b)
        {
            return Vector3(a.x > b.x ? a.x : b.x, a.y > b.y ? a.y : b.y, a.z > b.z ? a.z : b.z);
        }

        PIP3D_FORCE_INLINE Vector3 toLocal(const ShapeRef &s, const Vector3 &p)
        {
            return s.q.conjugate().rotate(p - s.c);
        }

        PIP3D_FORCE_INLINE void segment(const ShapeRef &s, Vector3 &p0, Vector3 &p1)
        {
            float hl = s.half.y - s.r;
            hl = hl > 0.0f ? hl : 0.0f;
            const Vector3 ax = s.q.rotate(Vector3(0.0f, hl, 0.0f));
            p0 = s.c - ax;
            p1 = s.c + ax;
        }

        Vector3 anyPerp(const Vector3 &n)
        {
            Vector3 t = absf(n.x) < 0.57f ? Vector3(0.0f, -n.z, n.y) : Vector3(-n.y, n.x, 0.0f);
            t.normalize();
            return t;
        }

        Vector3 closestOnSegment(const Vector3 &p, const Vector3 &a, const Vector3 &b)
        {
            const Vector3 ab = b - a;
            const float l = ab.dot(ab);
            if (l < 1e-12f)
                return a;
            float t = (p - a).dot(ab) * fastReciprocal(l);
            t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
            return a + ab * t;
        }

        struct SV
        {
            Vector3 w, a, b;
        };

        bool closestTri(SV *s, int &n, float *l, Vector3 &v)
        {
            const Vector3 a = s[0].w, b = s[1].w, c = s[2].w;
            const Vector3 ab = b - a, ac = c - a;
            const float d1 = ab.dot(-a), d2 = ac.dot(-a);
            if (d1 <= 0.0f && d2 <= 0.0f)
            {
                n = 1;
                l[0] = 1.0f;
                v = a;
                return true;
            }
            const float d3 = ab.dot(-b), d4 = ac.dot(-b);
            if (d3 >= 0.0f && d4 <= d3)
            {
                s[0] = s[1];
                n = 1;
                l[0] = 1.0f;
                v = b;
                return true;
            }
            const float vc = d1 * d4 - d3 * d2;
            if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f)
            {
                const float t = d1 / (d1 - d3);
                n = 2;
                l[0] = 1.0f - t;
                l[1] = t;
                v = a + ab * t;
                return true;
            }
            const float d5 = ab.dot(-c), d6 = ac.dot(-c);
            if (d6 >= 0.0f && d5 <= d6)
            {
                s[0] = s[2];
                n = 1;
                l[0] = 1.0f;
                v = c;
                return true;
            }
            const float vb = d5 * d2 - d1 * d6;
            if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f)
            {
                const float t = d2 / (d2 - d6);
                s[1] = s[2];
                n = 2;
                l[0] = 1.0f - t;
                l[1] = t;
                v = a + ac * t;
                return true;
            }
            const float va = d3 * d6 - d5 * d4;
            if (va <= 0.0f && (d4 - d3) >= 0.0f && (d5 - d6) >= 0.0f)
            {
                const float t = (d4 - d3) / ((d4 - d3) + (d5 - d6));
                s[0] = s[1];
                s[1] = s[2];
                n = 2;
                l[0] = 1.0f - t;
                l[1] = t;
                v = b + (c - b) * t;
                return true;
            }
            const float den = va + vb + vc;
            if (den <= 1e-20f)
                return false;
            const float inv = 1.0f / den, wv = vb * inv, ww = vc * inv;
            l[0] = 1.0f - wv - ww;
            l[1] = wv;
            l[2] = ww;
            n = 3;
            v = a + ab * wv + ac * ww;
            return true;
        }

        void closest(SV *s, int &n, float *l, Vector3 &v)
        {
            if (n == 1)
            {
                l[0] = 1.0f;
                v = s[0].w;
                return;
            }
            if (n == 2)
            {
                const Vector3 a = s[0].w, ab = s[1].w - a;
                const float len = ab.dot(ab);
                float t = len > 1e-20f ? -a.dot(ab) / len : 0.0f;
                if (t <= 0.0f)
                {
                    n = 1;
                    l[0] = 1.0f;
                    v = a;
                }
                else if (t >= 1.0f)
                {
                    s[0] = s[1];
                    n = 1;
                    l[0] = 1.0f;
                    v = s[0].w;
                }
                else
                {
                    l[0] = 1.0f - t;
                    l[1] = t;
                    v = a + ab * t;
                }
                return;
            }
            if (n == 3)
            {
                if (!closestTri(s, n, l, v))
                {
                    n = 2;
                    closest(s, n, l, v);
                }
                return;
            }
            static const int faces[4][4] = {{0, 1, 2, 3}, {0, 2, 3, 1}, {0, 3, 1, 2}, {1, 3, 2, 0}};
            float best = FLT_MAX;
            SV bs[3];
            float bl[3] = {};
            int bn = 0;
            bool outside = false;
            for (const auto &f : faces)
            {
                const Vector3 a = s[f[0]].w, b = s[f[1]].w, c = s[f[2]].w, d = s[f[3]].w;
                const Vector3 nn = (b - a).cross(c - a);
                const float so = nn.dot(-a), sd = nn.dot(d - a);
                if (so * sd > 0.0f && absf(sd) > 1e-12f)
                    continue;
                outside = true;
                SV t[3] = {s[f[0]], s[f[1]], s[f[2]]};
                int tn = 3;
                float tl[3];
                Vector3 tv;
                if (!closestTri(t, tn, tl, tv))
                    continue;
                const float dd = tv.dot(tv);
                if (dd < best)
                {
                    best = dd;
                    bn = tn;
                    for (int i = 0; i < tn; ++i)
                        bs[i] = t[i], bl[i] = tl[i];
                    v = tv;
                }
            }
            if (!outside)
            {
                v = Vector3();
                return;
            }
            n = bn;
            for (int i = 0; i < bn; ++i)
                s[i] = bs[i], l[i] = bl[i];
        }

        float gjk(const Vector3 *A, int na, const Vector3 *B, int nb, Vector3 &pa, Vector3 &pb)
        {
            SV s[4];
            float l[4] = {1.0f, 0.0f, 0.0f, 0.0f};
            int n = 1;
            s[0] = {A[0] - B[0], A[0], B[0]};
            Vector3 v = s[0].w;
            for (int it = 0; it < 32; ++it)
            {
                closest(s, n, l, v);
                const float vv = v.dot(v);
                if (n == 4 || vv < 1e-12f)
                {
                    pa = pb = Vector3();
                    for (int i = 0; i < n; ++i)
                        pa += s[i].a * l[i], pb += s[i].b * l[i];
                    return 0.0f;
                }
                const int ia = support(A, na, -v), ib = support(B, nb, v);
                const Vector3 w = A[ia] - B[ib];
                if (vv - v.dot(w) <= 1e-5f * vv + 1e-10f)
                    break;
                bool dup = false;
                for (int i = 0; i < n; ++i)
                    dup |= (s[i].w - w).lengthSquared() < 1e-14f;
                if (dup)
                    break;
                s[n++] = {w, A[ia], B[ib]};
            }
            pa = pb = Vector3();
            for (int i = 0; i < n; ++i)
                pa += s[i].a * l[i], pb += s[i].b * l[i];
            return v.length();
        }

        bool sphereSphere(const Vector3 &ca, float ra, const Vector3 &cb, float rb, float margin, Contact &out)
        {
            const Vector3 d = cb - ca;
            const float dd = d.dot(d), rr = ra + rb + margin;
            if (dd > rr * rr)
                return false;
            const bool apart = dd > 1e-12f;
            const float invDist = apart ? fastInvSqrt(dd) : 0.0f;
            const float dist = dd * invDist;
            const Vector3 n = apart ? d * invDist : Vector3(0.0f, 1.0f, 0.0f);
            const float sep = dist - ra - rb;
            out.n = n;
            out.count = 0;
            addPoint(out, ca + n * (ra + sep * 0.5f), sep, 0);
            return true;
        }

        bool sphereCapsule(const ShapeRef &s, const ShapeRef &c, float margin, Contact &out)
        {
            Vector3 p0, p1;
            segment(c, p0, p1);
            return sphereSphere(s.c, s.r, closestOnSegment(s.c, p0, p1), c.r, margin, out);
        }

        bool capsuleCapsule(const ShapeRef &a, const ShapeRef &b, float margin, Contact &out)
        {
            Vector3 p0, p1, q0, q1, cp, cq;
            segment(a, p0, p1);
            segment(b, q0, q1);
            closestSegments(p0, p1, q0, q1, cp, cq);
            const Vector3 d = cq - cp;
            const float dd = d.dot(d), rr = a.r + b.r + margin;
            if (dd > rr * rr)
                return false;
            const Vector3 ua = p1 - p0, ub = q1 - q0;
            const bool apart = dd > 1e-12f;
            const float invDist = apart ? fastInvSqrt(dd) : 0.0f;
            const float dist = dd * invDist;
            Vector3 n;
            if (apart)
                n = d * invDist;
            else
            {
                n = ua.cross(ub);
                if (n.lengthSquared() < 1e-12f)
                    n = anyPerp(ua.lengthSquared() > 1e-12f ? ua : Vector3(0.0f, 1.0f, 0.0f));
                n.normalize();
            }
            out.n = n;
            out.count = 0;
            const float la = ua.length(), lb = ub.length();
            if (la > 1e-5f && lb > 1e-5f && absf(ua.dot(ub)) > 0.995f * la * lb)
            {
                const Vector3 u = ua * (1.0f / la);
                float t0 = (q0 - p0).dot(u), t1 = (q1 - p0).dot(u);
                if (t0 > t1)
                {
                    const float t = t0;
                    t0 = t1;
                    t1 = t;
                }
                t0 = t0 < 0.0f ? 0.0f : t0;
                t1 = t1 > la ? la : t1;
                if (t1 - t0 > 1e-3f)
                {
                    for (int k = 0; k < 2; ++k)
                    {
                        const Vector3 pa = p0 + u * (k ? t1 : t0);
                        const Vector3 pb = closestOnSegment(pa, q0, q1);
                        const float sep = (pb - pa).dot(n) - a.r - b.r;
                        addPoint(out, pa + n * (a.r + sep * 0.5f), sep, static_cast<uint32_t>(k));
                    }
                    return true;
                }
            }
            const float sep = dist - a.r - b.r;
            addPoint(out, cp + n * (a.r + sep * 0.5f), sep, 2);
            return true;
        }

        bool clipSegment(const Poly &p, int fi, Vector3 &s0, Vector3 &s1)
        {
            const Hull::Face &f = p.f[fi];
            float lo = 0.0f, hi = 1.0f;
            const Vector3 d = s1 - s0;
            for (int k = 0; k < f.count; ++k)
            {
                const Vector3 &a = p.v[p.idx[f.first + k]];
                const Vector3 &b = p.v[p.idx[f.first + (k + 1) % f.count]];
                const Vector3 side = (b - a).cross(f.n);
                const float c0 = side.dot(s0 - a), cd = side.dot(d);
                if (absf(cd) < 1e-12f)
                {
                    if (c0 > 0.0f)
                        return false;
                    continue;
                }
                const float t = -c0 / cd;
                if (cd > 0.0f)
                    hi = t < hi ? t : hi;
                else
                    lo = t > lo ? t : lo;
                if (lo > hi)
                    return false;
            }
            const Vector3 a = s0;
            s0 = a + d * lo;
            s1 = a + d * hi;
            return true;
        }

        bool faceSegment(const Poly &p, int fi, const Vector3 &s0, const Vector3 &s1, float r, float margin, Contact &out)
        {
            Vector3 a = s0, b = s1;
            if (!clipSegment(p, fi, a, b))
                return false;
            const Hull::Face &f = p.f[fi];
            out.count = 0;
            for (int k = 0; k < 2; ++k)
            {
                const Vector3 &e = k ? b : a;
                const float s = f.n.dot(e) - f.d;
                if (s - r <= margin)
                    addPoint(out, e - f.n * ((s + r) * 0.5f), s - r, static_cast<uint32_t>(0x100 | (fi << 1) | k));
            }
            out.n = f.n;
            return out.count > 0;
        }

        bool cylinderSphere(const ShapeRef &P, const ShapeRef &S, float margin, Contact &out)
        {
            const Vector3 c = toLocal(P, S.c);
            const float R = P.r, H = P.half.y, r = S.r;
            const float rr = c.x * c.x + c.z * c.z;
            const bool off = rr > 1e-12f;
            const float invRad = off ? fastInvSqrt(rr) : 0.0f;
            const float rad = rr * invRad;
            const float dr = rad - R, dy = absf(c.y) - H;
            const float sy = c.y < 0.0f ? -1.0f : 1.0f;
            Vector3 n, q;
            float dist;
            const Vector3 radial = off ? Vector3(c.x * invRad, 0.0f, c.z * invRad) : Vector3(1.0f, 0.0f, 0.0f);
            if (dr <= 0.0f && dy <= 0.0f)
            {
                if (dr > dy)
                {
                    n = radial;
                    dist = dr;
                }
                else
                {
                    n = Vector3(0.0f, sy, 0.0f);
                    dist = dy;
                }
                q = c - n * dist;
            }
            else
            {
                q = Vector3(dr > 0.0f ? radial.x * R : c.x, dy > 0.0f ? sy * H : c.y, dr > 0.0f ? radial.z * R : c.z);
                const Vector3 d = c - q;
                dist = d.length();
                n = dist > 1e-6f ? d * (1.0f / dist) : (dr > dy ? radial : Vector3(0.0f, sy, 0.0f));
            }
            if (dist - r > margin)
                return false;
            out.n = n;
            out.count = 0;
            addPoint(out, (q + c - n * r) * 0.5f, dist - r, 0);
            toWorld(P, out);
            return true;
        }

        bool polySphere(const ShapeRef &P, const ShapeRef &S, float margin, Contact &out)
        {
            if (P.type == Shape::Cylinder)
                return cylinderSphere(P, S, margin, out);
            Poly p;
            Phys::poly(P, p);
            const Vector3 c = toLocal(P, S.c);
            const float r = S.r;
            float best = -FLT_MAX;
            int bf = 0;
            for (int i = 0; i < p.nf; ++i)
            {
                const float s = p.f[i].n.dot(c) - p.f[i].d;
                if (s > best)
                    best = s, bf = i;
            }
            if (best > r + margin)
                return false;
            Vector3 n, q;
            float dist;
            if (best <= 0.0f)
            {
                n = p.f[bf].n;
                q = c - n * best;
                dist = best;
            }
            else
            {
                if (P.type == Shape::Box)
                {
                    const Vector3 &h = P.half;
                    q = vmax(vmin(c, h), -h);
                }
                else
                {
                    Vector3 qb;
                    gjk(p.v, p.nv, &c, 1, q, qb);
                }
                const Vector3 d = c - q;
                dist = d.length();
                if (dist > r + margin)
                    return false;
                n = dist > 1e-6f ? d * (1.0f / dist) : p.f[bf].n;
            }
            const float sep = dist - r;
            out.n = n;
            out.count = 0;
            addPoint(out, (q + c - n * r) * 0.5f, sep, 0);
            toWorld(P, out);
            return true;
        }

        bool polyCapsule(const ShapeRef &P, const ShapeRef &C, float margin, Contact &out)
        {
            Poly p;
            Phys::poly(P, p);
            Vector3 seg[2];
            segment(C, seg[0], seg[1]);
            seg[0] = toLocal(P, seg[0]);
            seg[1] = toLocal(P, seg[1]);
            const float r = C.r;
            Vector3 u = seg[1] - seg[0];
            const float ul = u.length();
            u = ul > 1e-6f ? u * (1.0f / ul) : Vector3(0.0f, 1.0f, 0.0f);
            Vector3 pp, ps;
            const float d = gjk(p.v, p.nv, seg, 2, pp, ps);
            if (d > r + margin)
                return false;
            out.count = 0;
            if (d > 1e-5f)
            {
                const Vector3 n = (ps - pp) * (1.0f / d);
                int bf = 0;
                float bd = -2.0f;
                for (int i = 0; i < p.nf; ++i)
                {
                    const float x = p.f[i].n.dot(n);
                    if (x > bd)
                        bd = x, bf = i;
                }
                if (bd > 0.94f && absf(u.dot(p.f[bf].n)) < 0.25f && faceSegment(p, bf, seg[0], seg[1], r, margin, out))
                {
                    toWorld(P, out);
                    return true;
                }
                out.count = 0;
                out.n = n;
                addPoint(out, (pp + ps - n * r) * 0.5f, d - r, 0);
                toWorld(P, out);
                return true;
            }
            float bestF = -FLT_MAX;
            int bf = 0;
            for (int i = 0; i < p.nf; ++i)
            {
                const Hull::Face &f = p.f[i];
                const float a = f.n.dot(seg[0]), b = f.n.dot(seg[1]);
                const float s = (a < b ? a : b) - f.d;
                if (s > bestF)
                    bestF = s, bf = i;
            }
            float bestE = -FLT_MAX;
            int be = -1;
            Vector3 axisE;
            for (int i = 0; i < p.ne; ++i)
            {
                const Vector3 &v0 = p.v[p.e[i].v0], &v1 = p.v[p.e[i].v1];
                Vector3 ax = u.cross(v1 - v0);
                const float l2 = ax.lengthSquared();
                if (l2 < 1e-10f)
                    continue;
                ax *= fastInvSqrt(l2);
                if (ax.dot(v0) < 0.0f)
                    ax = -ax;
                const float a = ax.dot(seg[0]), b = ax.dot(seg[1]);
                const float s = (a < b ? a : b) - p.v[support(p.v, p.nv, ax)].dot(ax);
                if (s > bestE)
                    bestE = s, be = i, axisE = ax;
            }
            if (be >= 0 && bestE > bestF + 0.001f)
            {
                Vector3 ce, cs;
                closestSegments(p.v[p.e[be].v0], p.v[p.e[be].v1], seg[0], seg[1], ce, cs);
                out.n = axisE;
                addPoint(out, (ce + cs - axisE * r) * 0.5f, bestE - r, 0x200 | be);
                toWorld(P, out);
                return true;
            }
            if (!faceSegment(p, bf, seg[0], seg[1], r, 1e30f, out))
            {
                const Hull::Face &f = p.f[bf];
                const Vector3 &e = f.n.dot(seg[0]) < f.n.dot(seg[1]) ? seg[0] : seg[1];
                out.count = 0;
                out.n = f.n;
                addPoint(out, e, bestF - r, 0x300);
            }
            toWorld(P, out);
            return true;
        }

        PIP3D_FORCE_INLINE int rank(Shape s) { return s == Shape::Sphere ? 0 : (s == Shape::Capsule ? 1 : 2); }

        void flip(Contact &c) { c.n = -c.n; }
    }

    namespace narrow
    {
        void closestSegments(const Vector3 &p0, const Vector3 &p1, const Vector3 &q0, const Vector3 &q1, Vector3 &cp, Vector3 &cq)
        {
            const Vector3 d1 = p1 - p0, d2 = q1 - q0, r = p0 - q0;
            const float a = d1.dot(d1), e = d2.dot(d2), f = d2.dot(r);
            float s, t;
            if (a <= 1e-12f && e <= 1e-12f)
            {
                cp = p0;
                cq = q0;
                return;
            }
            if (a <= 1e-12f)
            {
                s = 0.0f;
                t = f / e;
                t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
            }
            else
            {
                const float c = d1.dot(r);
                if (e <= 1e-12f)
                {
                    t = 0.0f;
                    s = -c / a;
                    s = s < 0.0f ? 0.0f : (s > 1.0f ? 1.0f : s);
                }
                else
                {
                    const float b = d1.dot(d2), den = a * e - b * b;
                    s = den > 1e-12f ? (b * f - c * e) / den : 0.0f;
                    s = s < 0.0f ? 0.0f : (s > 1.0f ? 1.0f : s);
                    t = (b * s + f) / e;
                    if (t < 0.0f)
                    {
                        t = 0.0f;
                        s = -c / a;
                        s = s < 0.0f ? 0.0f : (s > 1.0f ? 1.0f : s);
                    }
                    else if (t > 1.0f)
                    {
                        t = 1.0f;
                        s = (b - c) / a;
                        s = s < 0.0f ? 0.0f : (s > 1.0f ? 1.0f : s);
                    }
                }
            }
            cp = p0 + d1 * s;
            cq = q0 + d2 * t;
        }
    }

    bool collide(const ShapeRef &a, const ShapeRef &b, float margin, Contact &out, Cache *cache)
    {
        out.count = 0;
        const int ra = rank(a.type), rb = rank(b.type);
        bool hit = false;
        switch (ra * 3 + rb)
        {
        case 0:
            hit = sphereSphere(a.c, a.r, b.c, b.r, margin, out);
            break;
        case 1:
            hit = sphereCapsule(a, b, margin, out);
            break;
        case 3:
            if ((hit = sphereCapsule(b, a, margin, out)))
                flip(out);
            break;
        case 4:
            hit = capsuleCapsule(a, b, margin, out);
            break;
        case 6:
            hit = polySphere(a, b, margin, out);
            break;
        case 2:
            if ((hit = polySphere(b, a, margin, out)))
                flip(out);
            break;
        case 7:
            hit = polyCapsule(a, b, margin, out);
            break;
        case 5:
            if ((hit = polyCapsule(b, a, margin, out)))
                flip(out);
            break;
        default:
            hit = polyPoly(a, b, margin, out, cache);
            break;
        }
        return hit && out.count > 0;
    }

    AABB shapeBounds(const ShapeRef &s)
    {
        if (s.type == Shape::Sphere)
            return AABB(s.c - s.half, s.c + s.half);
        if (s.type == Shape::Capsule)
        {
            Vector3 p0, p1;
            segment(s, p0, p1);
            const Vector3 r(s.r, s.r, s.r);
            return AABB(vmin(p0, p1) - r, vmax(p0, p1) + r);
        }
        Vector3 x, y, z;
        basis(s.q, x, y, z);
        Vector3 c = s.c;
        if (s.hull)
        {
            Vector3 bc, bh;
            Phys::hullBox(*s.hull, bc, bh);
            c += x * bc.x + y * bc.y + z * bc.z;
        }
        const Vector3 &h = s.half;
        const Vector3 e(absf(x.x) * h.x + absf(y.x) * h.y + absf(z.x) * h.z,
                        absf(x.y) * h.x + absf(y.y) * h.y + absf(z.y) * h.z,
                        absf(x.z) * h.x + absf(y.z) * h.y + absf(z.z) * h.z);
        return AABB(c - e, c + e);
    }
}
