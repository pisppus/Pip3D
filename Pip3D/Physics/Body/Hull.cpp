#include <new>
#include <algorithm>
#include <vector>

#include "Physics/Shared.hpp"
#include "Core/Mem.hpp"

namespace pip3D
{
    namespace detail
    {
        void Phys::hullBox(const Hull &h, Vector3 &c, Vector3 &half)
        {
            c = h.boxC_;
            half = h.boxH_;
        }

        struct Cube
        {
            Hull::Face f[6];
            Hull::Edge e[12];
            uint8_t idx[24];
            Cube()
            {
                static const uint8_t loops[24] = {1, 3, 7, 5, 0, 4, 6, 2, 2, 6, 7, 3, 0, 1, 5, 4, 4, 5, 7, 6, 0, 2, 3, 1};
                static const float n[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
                for (int i = 0; i < 24; ++i)
                    idx[i] = loops[i];
                int ne = 0;
                for (int fi = 0; fi < 6; ++fi)
                {
                    f[fi].n = Vector3(n[fi][0], n[fi][1], n[fi][2]);
                    f[fi].d = 0.0f;
                    f[fi].first = static_cast<uint16_t>(fi * 4);
                    f[fi].count = 4;
                    for (int k = 0; k < 4; ++k)
                    {
                        const uint8_t a = idx[fi * 4 + k], b = idx[fi * 4 + (k + 1) % 4];
                        if (a < b)
                            e[ne++] = {a, b, static_cast<uint8_t>(fi), 0};
                    }
                }
                for (int i = 0; i < 12; ++i)
                    for (int fi = 0; fi < 6; ++fi)
                        for (int k = 0; k < 4; ++k)
                            if (idx[fi * 4 + k] == e[i].v1 && idx[fi * 4 + (k + 1) % 4] == e[i].v0)
                                e[i].f1 = static_cast<uint8_t>(fi);
            }
        };

        void Phys::poly(const ShapeRef &s, Poly &p)
        {
            if (s.hull)
            {
                const Hull &h = *s.hull;
                p.v = h.v_;
                p.f = h.f_;
                p.idx = h.idx_;
                p.e = h.e_;
                p.nv = h.nv_;
                p.nf = h.nf_;
                p.ne = h.ne_;
                return;
            }
            static const Cube cube;
            const Vector3 &hh = s.half;
            for (int i = 0; i < 8; ++i)
                p.vb[i] = Vector3((i & 1) ? hh.x : -hh.x, (i & 2) ? hh.y : -hh.y, (i & 4) ? hh.z : -hh.z);
            const float d[6] = {hh.x, hh.x, hh.y, hh.y, hh.z, hh.z};
            for (int i = 0; i < 6; ++i)
            {
                p.fb[i] = cube.f[i];
                p.fb[i].d = d[i];
            }
            p.v = p.vb;
            p.f = p.fb;
            p.idx = cube.idx;
            p.e = cube.e;
            p.nv = 8;
            p.nf = 6;
            p.ne = 12;
        }

        struct HullTri
        {
            int a, b, c;
            Vector3 n;
            float d;
            bool alive;
        };

        static bool makeTri(const Vector3 *p, int a, int b, int c, HullTri &t)
        {
            Vector3 n = (p[b] - p[a]).cross(p[c] - p[a]);
            const float l = n.length();
            if (l < 1e-12f)
                return false;
            n *= 1.0f / l;
            t = {a, b, c, n, n.dot(p[a]), true};
            return true;
        }

        static int quickHull(const Vector3 *p, int n, float eps, std::vector<HullTri> &tris)
        {
            int i0 = 0;
            for (int i = 1; i < n; ++i)
                if (p[i].x < p[i0].x)
                    i0 = i;
            int i1 = -1;
            float best = eps * eps;
            for (int i = 0; i < n; ++i)
            {
                const float d = (p[i] - p[i0]).lengthSquared();
                if (d > best)
                    best = d, i1 = i;
            }
            if (i1 < 0)
                return 0;
            int i2 = -1;
            best = eps;
            const Vector3 u = p[i1] - p[i0];
            const float ul = u.length();
            for (int i = 0; i < n; ++i)
            {
                const float d = (p[i] - p[i0]).cross(u).length() / ul;
                if (d > best)
                    best = d, i2 = i;
            }
            if (i2 < 0)
                return 0;
            HullTri base;
            if (!makeTri(p, i0, i1, i2, base))
                return 0;
            int i3 = -1;
            best = eps;
            for (int i = 0; i < n; ++i)
            {
                const float d = fabsf(base.n.dot(p[i]) - base.d);
                if (d > best)
                    best = d, i3 = i;
            }
            if (i3 < 0)
                return 0;
            const Vector3 inner = (p[i0] + p[i1] + p[i2] + p[i3]) * 0.25f;
            const int quad[4][3] = {{i0, i1, i2}, {i0, i1, i3}, {i0, i2, i3}, {i1, i2, i3}};
            tris.clear();
            for (const auto &q : quad)
            {
                HullTri t;
                makeTri(p, q[0], q[1], q[2], t);
                if (t.n.dot(inner) - t.d > 0.0f)
                    makeTri(p, q[0], q[2], q[1], t);
                tris.push_back(t);
            }
            std::vector<int> horizon;
            for (int i = 0; i < n; ++i)
            {
                if (i == i0 || i == i1 || i == i2 || i == i3)
                    continue;
                bool any = false;
                for (HullTri &t : tris)
                    if (t.alive && t.n.dot(p[i]) - t.d > eps)
                        any = true;
                if (!any)
                    continue;
                horizon.clear();
                const size_t count = tris.size();
                for (size_t k = 0; k < count; ++k)
                {
                    HullTri &t = tris[k];
                    if (!t.alive || t.n.dot(p[i]) - t.d <= eps)
                        continue;
                    const int e[3][2] = {{t.a, t.b}, {t.b, t.c}, {t.c, t.a}};
                    for (const auto &ed : e)
                    {
                        bool shared = false;
                        for (size_t m = 0; m < count && !shared; ++m)
                        {
                            const HullTri &o = tris[m];
                            if (m == k || !o.alive || o.n.dot(p[i]) - o.d <= eps)
                                continue;
                            shared = (o.a == ed[1] && o.b == ed[0]) || (o.b == ed[1] && o.c == ed[0]) || (o.c == ed[1] && o.a == ed[0]);
                        }
                        if (!shared)
                        {
                            horizon.push_back(ed[0]);
                            horizon.push_back(ed[1]);
                        }
                    }
                }
                for (size_t k = 0; k < count; ++k)
                    if (tris[k].alive && tris[k].n.dot(p[i]) - tris[k].d > eps)
                        tris[k].alive = false;
                for (size_t k = 0; k < horizon.size(); k += 2)
                {
                    HullTri t;
                    if (makeTri(p, horizon[k], horizon[k + 1], i, t))
                        tris.push_back(t);
                }
                size_t w = 0;
                for (size_t k = 0; k < tris.size(); ++k)
                    if (tris[k].alive)
                        tris[w++] = tris[k];
                tris.resize(w);
            }
            return static_cast<int>(tris.size());
        }
    }

    using namespace detail;

    Vector3 *Hull::scratch(int count)
    {
        static Vector3 *buf = nullptr;
        memFree(buf);
        buf = count > 0 ? static_cast<Vector3 *>(memAlloc(sizeof(Vector3) * count, 4)) : nullptr;
        return buf;
    }

    Hull::Hull(const Vector3 *points, int count, int maxVerts) { build(points, count, maxVerts); }

    Hull::~Hull() { memFree(v_); }

    void Hull::build(const Vector3 *points, int count, int maxVerts)
    {
        if (!points || count < 4)
            return;
        if (maxVerts > cfg::kHullVerts)
            maxVerts = cfg::kHullVerts;
        if (maxVerts < 4)
            maxVerts = 4;
        Vector3 mn = points[0], mx = points[0];
        for (int i = 1; i < count; ++i)
        {
            const Vector3 &q = points[i];
            mn = Vector3(q.x < mn.x ? q.x : mn.x, q.y < mn.y ? q.y : mn.y, q.z < mn.z ? q.z : mn.z);
            mx = Vector3(q.x > mx.x ? q.x : mx.x, q.y > mx.y ? q.y : mx.y, q.z > mx.z ? q.z : mx.z);
        }
        const Vector3 ext = mx - mn;
        const float size = ext.x > ext.y ? (ext.x > ext.z ? ext.x : ext.z) : (ext.y > ext.z ? ext.y : ext.z);
        const float eps = size * 1e-4f + 1e-7f;

        std::vector<HullTri> tris;
        std::vector<Vector3> pts(points, points + count);
        if (quickHull(pts.data(), count, eps, tris) == 0)
            return;

        std::vector<int> used;
        for (const HullTri &t : tris)
            for (int k : {t.a, t.b, t.c})
                if (std::find(used.begin(), used.end(), k) == used.end())
                    used.push_back(k);
        if (static_cast<int>(used.size()) > maxVerts)
        {
            std::vector<Vector3> cand;
            for (int k : used)
                cand.push_back(pts[k]);
            const Vector3 mid = (mn + mx) * 0.5f;
            std::vector<Vector3> pick;
            for (int dirs = maxVerts * 2; dirs >= 4; dirs -= 2)
            {
                pick.clear();
                for (int k = 0; k < dirs; ++k)
                {
                    const float y = 1.0f - 2.0f * (k + 0.5f) / dirs;
                    const float rr = sqrtf(1.0f - y * y);
                    const float a = k * 2.39996323f;
                    const Vector3 d(cosf(a) * rr, y, sinf(a) * rr);
                    int bi = 0;
                    float bd = -1e30f;
                    for (int m = 0; m < static_cast<int>(cand.size()); ++m)
                    {
                        const float dd = d.dot(cand[m] - mid);
                        if (dd > bd)
                            bd = dd, bi = m;
                    }
                    bool dup = false;
                    for (const Vector3 &q : pick)
                        dup |= (q - cand[bi]).lengthSquared() < 1e-12f;
                    if (!dup)
                        pick.push_back(cand[bi]);
                }
                if (static_cast<int>(pick.size()) <= maxVerts)
                    break;
            }
            pts = pick;
            if (quickHull(pts.data(), static_cast<int>(pts.size()), eps, tris) == 0)
                return;
        }

        struct Group
        {
            Vector3 n;
            std::vector<int> tri;
        };
        std::vector<Group> groups;
        for (int i = 0; i < static_cast<int>(tris.size()); ++i)
        {
            bool placed = false;
            for (Group &g : groups)
                if (g.n.dot(tris[i].n) > 0.9999f)
                {
                    g.tri.push_back(i);
                    placed = true;
                    break;
                }
            if (!placed)
                groups.push_back({tris[i].n, {i}});
        }

        std::vector<std::vector<int>> loops;
        for (const Group &g : groups)
        {
            std::vector<std::pair<int, int>> edges;
            for (int ti : g.tri)
            {
                const HullTri &t = tris[ti];
                const int e[3][2] = {{t.a, t.b}, {t.b, t.c}, {t.c, t.a}};
                for (const auto &ed : e)
                    edges.push_back({ed[0], ed[1]});
            }
            std::vector<std::pair<int, int>> rim;
            for (const auto &e : edges)
                if (std::find(edges.begin(), edges.end(), std::make_pair(e.second, e.first)) == edges.end())
                    rim.push_back(e);
            if (rim.size() < 3)
                continue;
            std::vector<int> loop{rim[0].first};
            int cur = rim[0].second;
            while (cur != loop[0] && loop.size() <= rim.size())
            {
                loop.push_back(cur);
                int next = -1;
                for (const auto &e : rim)
                    if (e.first == cur)
                        next = e.second;
                if (next < 0)
                    break;
                cur = next;
            }
            loops.push_back(loop);
        }

        for (bool changed = true; changed;)
        {
            changed = false;
            for (auto &loop : loops)
                for (size_t k = 0; k < loop.size() && loop.size() > 3; ++k)
                {
                    const Vector3 &a = pts[loop[(k + loop.size() - 1) % loop.size()]];
                    const Vector3 &b = pts[loop[k]];
                    const Vector3 &c = pts[loop[(k + 1) % loop.size()]];
                    const Vector3 u = b - a, v = c - b;
                    if (u.cross(v).length() <= 1e-5f * u.length() * v.length() + eps * eps)
                    {
                        const int gone = loop[k];
                        for (auto &other : loops)
                            other.erase(std::remove(other.begin(), other.end(), gone), other.end());
                        changed = true;
                        break;
                    }
                }
        }

        std::vector<int> map(pts.size(), -1);
        std::vector<Vector3> verts;
        int ni = 0;
        for (const auto &loop : loops)
        {
            ni += static_cast<int>(loop.size());
            for (int k : loop)
                if (map[k] < 0)
                {
                    map[k] = static_cast<int>(verts.size());
                    verts.push_back(pts[k]);
                }
        }
        const int nv = static_cast<int>(verts.size());
        const int nf = static_cast<int>(loops.size());
        const int ne = ni / 2;
        if (nf > 64 && maxVerts > 8)
        {
            build(points, count, maxVerts - 4);
            return;
        }
        if (nv < 4 || nf < 4 || nv > 64 || nf > 64)
            return;

        float vol = 0.0f;
        Vector3 cen;
        float xx = 0, yy = 0, zz = 0, xy = 0, xz = 0, yz = 0;
        for (const auto &loop : loops)
            for (size_t k = 1; k + 1 < loop.size(); ++k)
            {
                const Vector3 &a = verts[map[loop[0]]], &b = verts[map[loop[k]]], &c = verts[map[loop[k + 1]]];
                const float v6 = a.dot(b.cross(c));
                const float v = v6 / 6.0f;
                vol += v;
                cen += (a + b + c) * (v * 0.25f);
                const float f = v / 20.0f;
                const Vector3 s = a + b + c;
                xx += f * (a.x * a.x + b.x * b.x + c.x * c.x + s.x * s.x);
                yy += f * (a.y * a.y + b.y * b.y + c.y * c.y + s.y * s.y);
                zz += f * (a.z * a.z + b.z * b.z + c.z * c.z + s.z * s.z);
                xy += f * (a.x * a.y + b.x * b.y + c.x * c.y + s.x * s.y);
                xz += f * (a.x * a.z + b.x * b.z + c.x * c.z + s.x * s.z);
                yz += f * (a.y * a.z + b.y * b.z + c.y * c.z + s.y * s.z);
            }
        if (vol <= 1e-12f)
            return;
        cen *= 1.0f / vol;
        xx -= vol * cen.x * cen.x;
        yy -= vol * cen.y * cen.y;
        zz -= vol * cen.z * cen.z;
        xy -= vol * cen.x * cen.y;
        xz -= vol * cen.x * cen.z;
        yz -= vol * cen.y * cen.z;

        const size_t bytes = sizeof(Vector3) * nv + sizeof(Face) * nf + sizeof(Edge) * ne + ni;
        uint8_t *mem = static_cast<uint8_t *>(memAlloc(bytes, 4));
        if (!mem)
            return;
        v_ = reinterpret_cast<Vector3 *>(mem);
        f_ = reinterpret_cast<Face *>(mem + sizeof(Vector3) * nv);
        e_ = reinterpret_cast<Edge *>(mem + sizeof(Vector3) * nv + sizeof(Face) * nf);
        idx_ = mem + sizeof(Vector3) * nv + sizeof(Face) * nf + sizeof(Edge) * ne;

        center_ = cen;
        radius_ = 0.0f;
        Vector3 bmn(1e30f, 1e30f, 1e30f), bmx(-1e30f, -1e30f, -1e30f);
        for (int i = 0; i < nv; ++i)
        {
            v_[i] = verts[i] - cen;
            const Vector3 &q = v_[i];
            const float r = q.length();
            radius_ = r > radius_ ? r : radius_;
            bmn = Vector3(q.x < bmn.x ? q.x : bmn.x, q.y < bmn.y ? q.y : bmn.y, q.z < bmn.z ? q.z : bmn.z);
            bmx = Vector3(q.x > bmx.x ? q.x : bmx.x, q.y > bmx.y ? q.y : bmx.y, q.z > bmx.z ? q.z : bmx.z);
        }
        boxC_ = (bmn + bmx) * 0.5f;
        boxH_ = (bmx - bmn) * 0.5f;

        int at = 0;
        for (int fi = 0; fi < nf; ++fi)
        {
            const auto &loop = loops[fi];
            Vector3 nn;
            for (size_t k = 0; k < loop.size(); ++k)
            {
                const Vector3 &a = v_[map[loop[k]]], &b = v_[map[loop[(k + 1) % loop.size()]]];
                nn += Vector3((a.y - b.y) * (a.z + b.z), (a.z - b.z) * (a.x + b.x), (a.x - b.x) * (a.y + b.y));
            }
            nn.normalize();
            float d = 0.0f;
            for (int k : loop)
                d = maxf(d, nn.dot(v_[map[k]]));
            f_[fi].n = nn;
            f_[fi].d = d;
            f_[fi].first = static_cast<uint16_t>(at);
            f_[fi].count = static_cast<uint8_t>(loop.size());
            for (int k : loop)
                idx_[at++] = static_cast<uint8_t>(map[k]);
        }
        int ec = 0;
        for (int fi = 0; fi < nf; ++fi)
            for (int k = 0; k < f_[fi].count; ++k)
            {
                const uint8_t a = idx_[f_[fi].first + k], b = idx_[f_[fi].first + (k + 1) % f_[fi].count];
                if (a > b)
                    continue;
                Edge e{a, b, static_cast<uint8_t>(fi), static_cast<uint8_t>(fi)};
                for (int fj = 0; fj < nf; ++fj)
                    for (int m = 0; m < f_[fj].count; ++m)
                        if (idx_[f_[fj].first + m] == b && idx_[f_[fj].first + (m + 1) % f_[fj].count] == a)
                            e.f1 = static_cast<uint8_t>(fj);
                if (ec < ne)
                    e_[ec++] = e;
            }
        nv_ = static_cast<uint8_t>(nv);
        nf_ = static_cast<uint8_t>(nf);
        ne_ = static_cast<uint8_t>(ec);
        ni_ = static_cast<uint16_t>(ni);
        volume_ = vol;
        inertia_[0] = yy + zz;
        inertia_[1] = xx + zz;
        inertia_[2] = xx + yy;
        inertia_[3] = -xy;
        inertia_[4] = -xz;
        inertia_[5] = -yz;
    }

    const Hull *cylinderHull(float radius, float height, int sides)
    {
        struct Entry
        {
            float r, h;
            int sides;
            Hull *hull;
            Entry *next;
        };
        static Entry *list = nullptr;
        if (sides < 6)
            sides = 6;
        if (sides > 24)
            sides = 24;
        for (Entry *e = list; e; e = e->next)
            if (e->r == radius && e->h == height && e->sides == sides)
                return e->hull;
        Vector3 pts[64];
        for (int i = 0; i < sides; ++i)
        {
            const float a = 6.2831853f * (i + 0.5f) / sides;
            const float x = cosf(a) * radius, z = sinf(a) * radius;
            pts[i * 2] = Vector3(x, height * 0.5f, z);
            pts[i * 2 + 1] = Vector3(x, -height * 0.5f, z);
        }
        void *hm = memAlloc(sizeof(Hull), 8), *em = memAlloc(sizeof(Entry), 4);
        if (!hm || !em)
        {
            memFree(hm);
            memFree(em);
            return nullptr;
        }
        Hull *h = new (hm) Hull(pts, sides * 2, 64);
        Entry *e = new (em) Entry{radius, height, sides, h, list};
        list = e;
        return h;
    }
}
