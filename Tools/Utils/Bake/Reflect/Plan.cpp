#include "Reflect/Plan.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace pip3D
{
    namespace Reflect
    {
        using Bake::BakeBVH;
        using Bake::BakeHit;
        using Bake::BakeTri;

        namespace
        {
            constexpr float kFar = 100.0f;

            bool visible(const BakeBVH &bvh, const Vector3 &from, const Vector3 &to, float shrink)
            {
                const Vector3 d = to - from;
                const float dist = d.length();
                if (dist <= shrink + 0.02f)
                    return true;
                return !bvh.occluded(from, d * (1.0f / dist), dist - shrink);
            }

            float freeDistance(const BakeBVH &bvh, const Vector3 &from, const Vector3 &dir)
            {
                BakeHit h;
                return bvh.trace(from, dir, kFar, h) ? h.distance : kFar;
            }

            uint32_t recommendedSize(const Receiver &r)
            {
                const float ext = std::fmax(r.mx.x - r.mn.x, std::fmax(r.mx.y - r.mn.y, r.mx.z - r.mn.z));
                if (r.planar && r.amount >= 0.85f && ext >= 0.8f)
                    return 128;
                if (r.amount >= 0.4f)
                    return 64;
                return 32;
            }

            bool findBox(const BakeBVH &bvh, const Vector3 &pos, float box[9])
            {
                constexpr int kRays = 512;
                std::vector<float> side[3][2];
                int openRays[3][2] = {{0, 0}, {0, 0}, {0, 0}};
                for (int i = 0; i < kRays; ++i)
                {
                    const float y = 1.0f - 2.0f * (static_cast<float>(i) + 0.5f) / kRays;
                    const float rr = std::sqrt(std::fmax(0.0f, 1.0f - y * y));
                    const float a = 2.399963f * static_cast<float>(i);
                    const Vector3 d(rr * std::cos(a), y, rr * std::sin(a));
                    BakeHit h;
                    const bool hit = bvh.trace(pos, d, kFar, h);
                    const float comp[3] = {d.x, d.y, d.z};
                    for (int ax = 0; ax < 3; ++ax)
                    {
                        for (int s = 0; s < 2; ++s)
                        {
                            const float sgn = s == 0 ? 1.0f : -1.0f;
                            if (comp[ax] * sgn < 0.75f)
                                continue;
                            if (!hit)
                            {
                                ++openRays[ax][s];
                                continue;
                            }
                            side[ax][s].push_back(h.distance * comp[ax] * sgn);
                        }
                    }
                }

                float ext[3][2];
                int closed = 0;
                for (int ax = 0; ax < 3; ++ax)
                {
                    for (int s = 0; s < 2; ++s)
                    {
                        std::vector<float> &v = side[ax][s];
                        if (v.size() < 3 || static_cast<int>(v.size()) < openRays[ax][s])
                        {
                            ext[ax][s] = kFar;
                            continue;
                        }
                        std::sort(v.begin(), v.end());
                        float best = v[v.size() - 1];
                        size_t bestCount = 0;
                        size_t lo = 0;
                        for (size_t hi = 0; hi < v.size(); ++hi)
                        {
                            while (v[hi] - v[lo] > 0.15f)
                                ++lo;
                            const size_t count = hi - lo + 1;
                            if (count >= bestCount)
                            {
                                bestCount = count;
                                best = v[hi];
                            }
                        }
                        ext[ax][s] = best;
                        ++closed;
                    }
                }
                if (closed < 4)
                    return false;
                const float p[3] = {pos.x, pos.y, pos.z};
                for (int ax = 0; ax < 3; ++ax)
                {
                    const float lo = -ext[ax][1], hi = ext[ax][0];
                    box[ax] = p[ax] + 0.5f * (hi + lo);
                    box[3 + ax] = 0.5f * (hi - lo);
                    box[6 + ax] = p[ax];
                }
                return true;
            }
        }

        void collectWorldTris(const std::vector<MeshInstance *> &instances, std::vector<BakeTri> &out)
        {
            for (MeshInstance *inst : instances)
            {
                if (!inst || !inst->isVisible())
                    continue;
                Mesh *mesh = inst->mesh();
                if (!mesh)
                    continue;
                std::vector<Vector3> pos;
                pos.reserve(mesh->numVertices());
                const AffineMatrix &wt = inst->transform();
                mesh->forEachPosition([&](const Vector3 &p) { pos.push_back(wt.transformPoint(p)); });
                mesh->forEachFace([&](uint32_t, uint32_t p0, uint32_t p1, uint32_t p2, uint32_t, uint32_t, uint32_t) {
                    BakeTri t;
                    if (t.set(pos[p0], pos[p1], pos[p2]))
                        out.push_back(t); });
            }
        }

        std::vector<Receiver> findReceivers(const std::vector<MeshInstance *> &instances, const BakeBVH &bvh)
        {
            std::vector<Receiver> list;
            for (uint32_t index = 0; index < instances.size(); ++index)
            {
                MeshInstance *inst = instances[index];
                if (!inst || !inst->isVisible() || !(inst->reflect() > 0.0f) || !inst->mesh())
                    continue;

                Receiver r;
                r.inst = inst;
                r.index = index;
                r.amount = inst->reflect();

                Mesh *mesh = inst->mesh();
                std::vector<Vector3> pos;
                const AffineMatrix &wt = inst->transform();
                mesh->forEachPosition([&](const Vector3 &p) { pos.push_back(wt.transformPoint(p)); });

                r.mn = Vector3(1e30f, 1e30f, 1e30f);
                r.mx = Vector3(-1e30f, -1e30f, -1e30f);
                for (const Vector3 &p : pos)
                {
                    r.mn = Vector3(std::fmin(r.mn.x, p.x), std::fmin(r.mn.y, p.y), std::fmin(r.mn.z, p.z));
                    r.mx = Vector3(std::fmax(r.mx.x, p.x), std::fmax(r.mx.y, p.y), std::fmax(r.mx.z, p.z));
                }
                r.center = (r.mn + r.mx) * 0.5f;
                r.radius = 0.5f * (r.mx - r.mn).length();

                struct Bucket
                {
                    Vector3 sum = Vector3(0.0f, 0.0f, 0.0f);
                    float area = 0.0f;
                };
                Bucket buckets[27];
                float total = 0.0f;
                mesh->forEachFace([&](uint32_t, uint32_t p0, uint32_t p1, uint32_t p2, uint32_t, uint32_t, uint32_t) {
                    const Vector3 gn = (pos[p1] - pos[p0]).cross(pos[p2] - pos[p0]);
                    const float a2 = gn.length();
                    if (a2 < 1e-12f)
                        return;
                    const Vector3 n = gn * (1.0f / a2);
                    auto q = [](float v) { return v > 0.35f ? 2 : (v < -0.35f ? 0 : 1); };
                    Bucket &b = buckets[q(n.x) + 3 * q(n.y) + 9 * q(n.z)];
                    b.sum = b.sum + gn * 0.5f;
                    b.area += a2 * 0.5f;
                    total += a2 * 0.5f; });
                int best = 0;
                for (int i = 1; i < 27; ++i)
                    if (buckets[i].area > buckets[best].area)
                        best = i;
                if (total > 0.0f && buckets[best].area >= 0.3f * total)
                {
                    Vector3 n = buckets[best].sum;
                    n.normalize();
                    float lo = 1e30f, hi = -1e30f;
                    for (const Vector3 &p : pos)
                    {
                        const float d = p.dot(n);
                        lo = std::fmin(lo, d);
                        hi = std::fmax(hi, d);
                    }
                    const float thick = hi - lo;
                    r.planar = thick < 0.3f * std::sqrt(buckets[best].area);
                    r.normal = n;
                    if (r.planar)
                    {
                        const float half = 0.5f * thick;
                        float enclosure[2], freeNormal[2];
                        for (int s = 0; s < 2; ++s)
                        {
                            const float sgn = s == 0 ? 1.0f : -1.0f;
                            const Vector3 o = r.center + n * (sgn * (half + 0.03f));
                            freeNormal[s] = freeDistance(bvh, o, n * sgn);
                            Vector3 t1, t2;
                            Bake::tangentBasis(n * sgn, t1, t2);
                            float sum = 0.0f;
                            constexpr int kRays = 24;
                            for (int i = 0; i < kRays; ++i)
                            {
                                const float cz = (static_cast<float>(i) + 0.5f) / kRays;
                                const float sz = std::sqrt(1.0f - cz * cz);
                                const float ang = 2.399963f * static_cast<float>(i);
                                const Vector3 d = n * (sgn * cz) + t1 * (sz * std::cos(ang)) + t2 * (sz * std::sin(ang));
                                BakeHit h;
                                if (bvh.trace(o, d, kFar, h))
                                    sum += std::fmin(h.distance, 20.0f);
                            }
                            enclosure[s] = sum;
                        }
                        const int side = enclosure[0] >= enclosure[1] ? 0 : 1;
                        const float sgn = side == 0 ? 1.0f : -1.0f;
                        const float freeD = freeNormal[side];
                        r.normal = n * sgn;
                        const bool horizontal = std::fabs(r.normal.y) > 0.85f;
                        const float off = horizontal ? std::fmin(1.45f, 0.5f * freeD) : std::fmin(0.35f, 0.3f * freeD);
                        r.wanted = r.center + r.normal * (half + std::fmax(off, 0.08f));
                    }
                }
                if (!r.planar)
                    r.wanted = r.center;
                r.size = recommendedSize(r);
                list.push_back(r);
            }
            return list;
        }

        std::vector<ProbePlan> planProbes(std::vector<Receiver> &receivers, const Config &cfg, const BakeBVH &bvh)
        {
            std::vector<ProbePlan> plans;
            for (const Probe &p : cfg.probes)
            {
                ProbePlan pl;
                pl.name = p.name ? p.name : "probe";
                pl.pos = p.pos;
                pl.size = p.size;
                pl.fixedPos = true;
                pl.wantBox = p.box;
                plans.push_back(pl);
            }

            std::vector<uint32_t> order(receivers.size());
            for (uint32_t i = 0; i < order.size(); ++i)
                order[i] = i;
            std::sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) { return receivers[a].radius > receivers[b].radius; });

            for (uint32_t ri : order)
            {
                const Receiver &r = receivers[ri];
                const float shrink = r.planar ? 0.0f : r.radius * 1.05f;
                int bestPlan = -1;
                float bestDist = cfg.mergeDist;
                for (size_t k = 0; k < plans.size(); ++k)
                {
                    const float d = (plans[k].pos - r.wanted).length();
                    if (d > bestDist || !visible(bvh, plans[k].pos, r.planar ? r.wanted : r.center, shrink))
                        continue;
                    bestDist = d;
                    bestPlan = static_cast<int>(k);
                }
                if (bestPlan < 0)
                {
                    ProbePlan pl;
                    pl.pos = r.wanted;
                    plans.push_back(pl);
                    bestPlan = static_cast<int>(plans.size() - 1);
                }
                plans[static_cast<size_t>(bestPlan)].receivers.push_back(ri);
            }

            std::vector<ProbePlan> used;
            for (size_t k = 0; k < plans.size(); ++k)
                if (!plans[k].receivers.empty() || plans[k].fixedPos)
                    used.push_back(plans[k]);

            int serial = 0;
            for (ProbePlan &pl : used)
            {
                if (!pl.fixedPos)
                {
                    Vector3 avg(0.0f, 0.0f, 0.0f);
                    for (uint32_t ri : pl.receivers)
                        avg = avg + receivers[ri].wanted;
                    avg = avg * (1.0f / static_cast<float>(pl.receivers.size()));
                    bool ok = true;
                    for (uint32_t ri : pl.receivers)
                    {
                        const Receiver &r = receivers[ri];
                        if (!visible(bvh, avg, r.planar ? r.wanted : r.center, r.planar ? 0.0f : r.radius * 1.05f))
                            ok = false;
                    }
                    pl.pos = ok ? avg : receivers[pl.receivers.front()].wanted;
                }
                if (pl.name.empty())
                {
                    char buf[24];
                    std::snprintf(buf, sizeof(buf), "probe%d", serial);
                    pl.name = buf;
                }
                ++serial;

                uint32_t size = 0;
                for (uint32_t ri : pl.receivers)
                    size = std::max(size, receivers[ri].size);
                if (cfg.size > 0)
                    size = cfg.size;
                else if (pl.size > 0)
                    size = pl.size;
                pl.size = std::min(std::max(size, 32u), cfg.maxSize);

                const bool wantBox = cfg.box && pl.wantBox;
                float box[9] = {0, 0, 0, 0, 0, 0, 0, 0, 0};
                pl.hasBox = wantBox && findBox(bvh, pl.pos, box);
                for (int i = 0; i < 9; ++i)
                    pl.box[i] = pl.hasBox ? box[i] : 0.0f;
            }
            return used;
        }
    }
}
