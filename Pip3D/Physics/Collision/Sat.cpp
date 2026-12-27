#include <cfloat>

#include "Physics/Shared.hpp"

namespace pip3D::detail
{
    using namespace narrow;
    namespace
    {
        struct ClipV
        {
            Vector3 p;
            uint16_t id;
        };

        int clipPoly(const ClipV *in, int n, ClipV *out, const Vector3 &side, float off, int plane)
        {
            int m = 0;
            for (int i = 0; i < n && m < kClip - 1; ++i)
            {
                const ClipV &a = in[i], &b = in[(i + 1) % n];
                const float da = side.dot(a.p) - off, db = side.dot(b.p) - off;
                if (da <= 0.0f)
                    out[m++] = a;
                if ((da < 0.0f && db > 0.0f) || (da > 0.0f && db < 0.0f))
                {
                    const float t = da * fastReciprocal(da - db);
                    out[m++] = {a.p + (b.p - a.p) * t, static_cast<uint16_t>(0x8000 | ((plane & 0x7F) << 8) | (a.id & 0xFF))};
                }
            }
            return m;
        }

        void reduce(ClipV *pts, float *sep, int &n, const Vector3 &nrm)
        {
            if (n <= 4)
                return;
            int k[4];
            k[0] = 0;
            for (int i = 1; i < n; ++i)
                if (sep[i] < sep[k[0]])
                    k[0] = i;
            float best = -1.0f;
            k[1] = k[0];
            for (int i = 0; i < n; ++i)
            {
                const float d = (pts[i].p - pts[k[0]].p).lengthSquared();
                if (d > best)
                    best = d, k[1] = i;
            }
            best = 0.0f;
            k[2] = -1;
            float sign = 1.0f;
            for (int i = 0; i < n; ++i)
            {
                const float a = (pts[k[1]].p - pts[k[0]].p).cross(pts[i].p - pts[k[0]].p).dot(nrm);
                if (absf(a) > best)
                    best = absf(a), k[2] = i, sign = a < 0.0f ? -1.0f : 1.0f;
            }
            int m = k[2] < 0 ? 2 : 3;
            if (m == 3)
            {
                best = 0.0f;
                k[3] = -1;
                const int tri[3][2] = {{0, 1}, {1, 2}, {2, 0}};
                for (int i = 0; i < n; ++i)
                {
                    float worst = FLT_MAX;
                    for (const auto &e : tri)
                    {
                        const float a = sign * (pts[k[e[1]]].p - pts[k[e[0]]].p).cross(pts[i].p - pts[k[e[0]]].p).dot(nrm);
                        worst = a < worst ? a : worst;
                    }
                    if (-worst > best)
                        best = -worst, k[3] = i;
                }
                if (k[3] >= 0)
                    m = 4;
            }
            ClipV tp[4];
            float ts[4];
            for (int i = 0; i < m; ++i)
                tp[i] = pts[k[i]], ts[i] = sep[k[i]];
            for (int i = 0; i < m; ++i)
                pts[i] = tp[i], sep[i] = ts[i];
            n = m;
        }

        PIP3D_FORCE_INLINE bool minkowskiFace(const Vector3 &a, const Vector3 &b, const Vector3 &c, const Vector3 &d)
        {
            const Vector3 bxa = b.cross(a), dxc = d.cross(c);
            const float cba = c.dot(bxa), dba = d.dot(bxa), adc = a.dot(dxc), bdc = b.dot(dxc);
            return cba * dba < 0.0f && adc * bdc < 0.0f && cba * bdc > 0.0f;
        }

        bool faceContact(const Poly &pa, const Poly &pb, const Vector3 *vb, const Vector3 *nb, const float *db, bool refB, int rf,
                         int inc, float margin, Contact &out)
        {
            const Vector3 *rv = refB ? vb : pa.v;
            const Poly &rp = refB ? pb : pa;
            const Hull::Face &ref = rp.f[rf];
            const Vector3 rn = refB ? nb[rf] : ref.n;
            const float rd = refB ? db[rf] : ref.d;
            const Poly &ip = refB ? pa : pb;
            const Vector3 *iv = refB ? pa.v : vb;
            const Hull::Face &incF = ip.f[inc];
            ClipV buf[2][kClip];
            int n = incF.count < kClip ? incF.count : kClip;
            for (int i = 0; i < n; ++i)
            {
                const uint8_t vi = ip.idx[incF.first + i];
                buf[0][i] = {iv[vi], vi};
            }
            int cur = 0;
            for (int k = 0; k < ref.count && n > 0; ++k)
            {
                const Vector3 &a = rv[rp.idx[ref.first + k]];
                const Vector3 &b = rv[rp.idx[ref.first + (k + 1) % ref.count]];
                const Vector3 side = (b - a).cross(rn);
                n = clipPoly(buf[cur], n, buf[cur ^ 1], side, side.dot(a), k);
                cur ^= 1;
            }
            ClipV keep[kClip];
            float sep[kClip];
            int m = 0;
            for (int i = 0; i < n; ++i)
            {
                const float s = rn.dot(buf[cur][i].p) - rd;
                if (s <= margin)
                {
                    keep[m] = buf[cur][i];
                    keep[m].p = keep[m].p - rn * (s * 0.5f);
                    sep[m++] = s;
                }
            }
            if (m == 0)
                return false;
            reduce(keep, sep, m, rn);
            out.n = refB ? -rn : rn;
            out.count = 0;
            const uint32_t base = (refB ? 0x80000000u : 0u) | (static_cast<uint32_t>(rf & 0x7F) << 24) | (static_cast<uint32_t>(inc & 0xFF) << 16);
            for (int i = 0; i < m; ++i)
                addPoint(out, keep[i].p, sep[i], base | keep[i].id);
            return true;
        }

        int incidentFace(const Poly &p, const Vector3 *normals, const Vector3 &rn)
        {
            int bi = 0;
            float bd = FLT_MAX;
            for (int i = 0; i < p.nf; ++i)
            {
                const float d = (normals ? normals[i] : p.f[i].n).dot(rn);
                if (d < bd)
                    bd = d, bi = i;
            }
            return bi;
        }
    }

    namespace narrow
    {
        int boxBox(const ShapeRef &A, const ShapeRef &B, float margin, Contact &out, Cache *cache)
        {
            const Quaternion qi = A.q.conjugate();
            const Quaternion R = qi * B.q;
            const Vector3 t = qi.rotate(B.c - A.c);
            Vector3 c[3];
            basis(R, c[0], c[1], c[2]);
            const float ha[3] = {A.half.x, A.half.y, A.half.z}, hb[3] = {B.half.x, B.half.y, B.half.z};
            const float tt[3] = {t.x, t.y, t.z};
            float m[3][3], am[3][3];
            for (int i = 0; i < 3; ++i)
                for (int j = 0; j < 3; ++j)
                {
                    m[i][j] = i == 0 ? c[j].x : (i == 1 ? c[j].y : c[j].z);
                    am[i][j] = absf(m[i][j]) + 1e-6f;
                }
            float sA = -FLT_MAX, sB = -FLT_MAX, sE = -FLT_MAX;
            int fA = 0, fB = 0;
            for (int i = 0; i < 3; ++i)
            {
                const float s = absf(tt[i]) - ha[i] - (hb[0] * am[i][0] + hb[1] * am[i][1] + hb[2] * am[i][2]);
                if (s > margin)
                    return 0;
                if (s > sA)
                    sA = s, fA = tt[i] > 0.0f ? 2 * i : 2 * i + 1;
            }
            for (int j = 0; j < 3; ++j)
            {
                const float tb = t.dot(c[j]);
                const float s = absf(tb) - hb[j] - (ha[0] * am[0][j] + ha[1] * am[1][j] + ha[2] * am[2][j]);
                if (s > margin)
                    return 0;
                if (s > sB)
                    sB = s, fB = tb > 0.0f ? 2 * j + 1 : 2 * j;
            }
            for (int i = 0; i < 3; ++i)
            {
                const int i1 = (i + 1) % 3, i2 = (i + 2) % 3;
                for (int j = 0; j < 3; ++j)
                {
                    const float l2 = 1.0f - m[i][j] * m[i][j];
                    if (l2 < 1e-6f)
                        continue;
                    const int j1 = (j + 1) % 3, j2 = (j + 2) % 3;
                    const float ra = ha[i1] * am[i2][j] + ha[i2] * am[i1][j];
                    const float rb = hb[j1] * am[i][j2] + hb[j2] * am[i][j1];
                    const float tl = tt[i2] * m[i1][j] - tt[i1] * m[i2][j];
                    const float s = (absf(tl) - ra - rb) * fastInvSqrt(l2);
                    if (s > margin)
                        return 0;
                    sE = s > sE ? s : sE;
                }
            }
            if (sE > (sA > sB ? sA : sB) + 0.002f)
                return -1;

            Poly pa, pb;
            Phys::poly(A, pa);
            Phys::poly(B, pb);
            Vector3 vb[8], nb[6];
            float db[6];
            for (int k = 0; k < 8; ++k)
                vb[k] = c[0] * pb.v[k].x + c[1] * pb.v[k].y + c[2] * pb.v[k].z + t;
            for (int k = 0; k < 6; ++k)
            {
                nb[k] = c[k >> 1] * ((k & 1) ? -1.0f : 1.0f);
                db[k] = hb[k >> 1] + nb[k].dot(t);
            }
            const bool refB = sB > sA + 0.1f * cfg::kSlop;
            const int rf = refB ? fB : fA;
            const int inc = refB ? incidentFace(pa, nullptr, nb[fB]) : incidentFace(pb, nb, pa.f[fA].n);
            if (!faceContact(pa, pb, vb, nb, db, refB, rf, inc, margin, out))
                return 0;
            if (cache)
            {
                cache->type = 4;
                cache->i = static_cast<uint8_t>(rf);
                cache->j = static_cast<uint8_t>(inc);
                cache->k = refB ? 1 : 0;
                cache->q = R;
                cache->t = t;
            }
            toWorld(A, out);
            return 1;
        }

        bool polyPoly(const ShapeRef &A, const ShapeRef &B, float margin, Contact &out, Cache *cache)
        {
            if (A.type == Shape::Box && B.type == Shape::Box)
            {
                const int r = boxBox(A, B, margin, out, cache);
                if (r >= 0)
                    return r == 1;
            }
            Poly pa, pb;
            Phys::poly(A, pa);
            Phys::poly(B, pb);
            const Quaternion qi = A.q.conjugate();
            const Quaternion R = qi * B.q;
            const Vector3 t = qi.rotate(B.c - A.c);
            Vector3 vb[kMaxVerts], nb[kMaxFaces];
            float db[kMaxFaces];
            for (int i = 0; i < pb.nv; ++i)
                vb[i] = R.rotate(pb.v[i]) + t;
            for (int i = 0; i < pb.nf; ++i)
            {
                nb[i] = R.rotate(pb.f[i].n);
                db[i] = pb.f[i].d + nb[i].dot(t);
            }

            if (cache && cache->type == 4)
            {
                const float qd = R.x * cache->q.x + R.y * cache->q.y + R.z * cache->q.z + R.w * cache->q.w;
                if (qd * qd > 1.0f - 4e-7f && (t - cache->t).lengthSquared() < 1e-6f)
                {
                    if (faceContact(pa, pb, vb, nb, db, cache->k, cache->i, cache->j, margin, out))
                    {
                        toWorld(A, out);
                        return true;
                    }
                }
            }
            else if (cache && cache->type >= 1 && cache->type <= 3)
            {
                float s = -FLT_MAX;
                if (cache->type == 1 && cache->i < pa.nf)
                {
                    const Hull::Face &f = pa.f[cache->i];
                    s = vb[support(vb, pb.nv, -f.n)].dot(f.n) - f.d;
                }
                else if (cache->type == 2 && cache->i < pb.nf)
                    s = pa.v[support(pa.v, pa.nv, -nb[cache->i])].dot(nb[cache->i]) - db[cache->i];
                else if (cache->type == 3 && cache->i < pa.ne && cache->j < pb.ne)
                {
                    const Hull::Edge &ea = pa.e[cache->i], &eb = pb.e[cache->j];
                    Vector3 ax = (pa.v[ea.v1] - pa.v[ea.v0]).cross(vb[eb.v1] - vb[eb.v0]);
                    const float l2 = ax.lengthSquared();
                    if (l2 > 1e-12f)
                    {
                        ax *= fastInvSqrt(l2);
                        if (ax.dot(pa.v[ea.v0]) < 0.0f)
                            ax = -ax;
                        s = vb[support(vb, pb.nv, -ax)].dot(ax) - pa.v[support(pa.v, pa.nv, ax)].dot(ax);
                    }
                }
                if (s > margin)
                    return false;
            }

            float sA = -FLT_MAX, sB = -FLT_MAX, sE = -FLT_MAX;
            int fA = 0, fB = 0, eA = -1, eB = -1;
            Vector3 axE;
            for (int i = 0; i < pa.nf; ++i)
            {
                const Hull::Face &f = pa.f[i];
                float m = FLT_MAX;
                for (int k = 0; k < pb.nv; ++k)
                {
                    const float x = f.n.dot(vb[k]);
                    m = x < m ? x : m;
                }
                const float s = m - f.d;
                if (s > sA)
                    sA = s, fA = i;
                if (s > margin)
                {
                    if (cache)
                        cache->type = 1, cache->i = static_cast<uint8_t>(i);
                    return false;
                }
            }
            for (int i = 0; i < pb.nf; ++i)
            {
                float m = FLT_MAX;
                for (int k = 0; k < pa.nv; ++k)
                {
                    const float x = nb[i].dot(pa.v[k]);
                    m = x < m ? x : m;
                }
                const float s = m - db[i];
                if (s > sB)
                    sB = s, fB = i;
                if (s > margin)
                {
                    if (cache)
                        cache->type = 2, cache->i = static_cast<uint8_t>(i);
                    return false;
                }
            }
            for (int i = 0; i < pa.ne; ++i)
            {
                const Hull::Edge &ea = pa.e[i];
                const Vector3 &a0 = pa.v[ea.v0];
                const Vector3 ua = pa.v[ea.v1] - a0;
                const Vector3 &na0 = pa.f[ea.f0].n, &na1 = pa.f[ea.f1].n;
                for (int j = 0; j < pb.ne; ++j)
                {
                    const Hull::Edge &eb = pb.e[j];
                    if (!minkowskiFace(na0, na1, -nb[eb.f0], -nb[eb.f1]))
                        continue;
                    const Vector3 &b0 = vb[eb.v0];
                    const Vector3 ub = vb[eb.v1] - b0;
                    Vector3 ax = ua.cross(ub);
                    const float l2 = ax.lengthSquared();
                    if (l2 < 1e-6f * ua.lengthSquared() * ub.lengthSquared())
                        continue;
                    ax *= fastInvSqrt(l2);
                    if (ax.dot(a0) < 0.0f)
                        ax = -ax;
                    const float s = ax.dot(b0 - a0);
                    if (s > sE)
                        sE = s, eA = i, eB = j, axE = ax;
                    if (s > margin)
                    {
                        if (cache)
                            cache->type = 3, cache->i = static_cast<uint8_t>(i), cache->j = static_cast<uint8_t>(j);
                        return false;
                    }
                }
            }

            const float faceMax = sA > sB ? sA : sB;
            if (eA >= 0 && sE > faceMax + 0.002f)
            {
                const Hull::Edge &ea = pa.e[eA], &eb = pb.e[eB];
                Vector3 ca, cb;
                closestSegments(pa.v[ea.v0], pa.v[ea.v1], vb[eb.v0], vb[eb.v1], ca, cb);
                out.n = axE;
                out.count = 0;
                addPoint(out, (ca + cb) * 0.5f, sE, 0x40000000u | (static_cast<uint32_t>(eA) << 8) | static_cast<uint32_t>(eB));
                if (cache)
                    cache->type = 5;
                toWorld(A, out);
                return true;
            }
            const bool refB = sB > sA + 0.1f * cfg::kSlop;
            const int rf = refB ? fB : fA;
            const int inc = refB ? incidentFace(pa, nullptr, nb[fB]) : incidentFace(pb, nb, pa.f[fA].n);
            if (!faceContact(pa, pb, vb, nb, db, refB, rf, inc, margin, out))
                return false;
            if (cache)
            {
                cache->type = 4;
                cache->i = static_cast<uint8_t>(rf);
                cache->j = static_cast<uint8_t>(inc);
                cache->k = refB ? 1 : 0;
                cache->q = R;
                cache->t = t;
            }
            toWorld(A, out);
            return true;
        }
    }
}
