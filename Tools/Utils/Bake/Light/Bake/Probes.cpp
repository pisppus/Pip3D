#include "Light/Bake/Paint.hpp"
#include <algorithm>
#include <cmath>

#include "Common/Image.hpp"
#include "Rendering/Mesh/Job.hpp"

namespace pip3D
{
    namespace Bake
    {
        namespace
        {
            uint32_t nearest(const Vector3 &color, const Vector3 *tints, uint32_t count)
            {
                uint32_t best = 0;
                for (uint32_t k = 1; k < count; ++k)
                    if ((tints[k] - color).lengthSquared() < (tints[best] - color).lengthSquared())
                        best = k;
                return best;
            }

            void chooseTints(const std::vector<TraceProbe> &probes, Vector3 (&tints)[4])
            {
                std::vector<Vector3> hues;
                for (const TraceProbe &p : probes)
                    if (const float l = luma(p.color); l > 1e-3f)
                        hues.push_back(p.color * (1.0f / l));
                for (Vector3 &t : tints)
                    t = Vector3(1.0f, 1.0f, 1.0f);
                if (hues.empty())
                    return;
                tints[0] = Vector3();
                for (const Vector3 &h : hues)
                    tints[0] += h * (1.0f / static_cast<float>(hues.size()));
                for (uint32_t n = 1; n < 4; ++n)
                {
                    float farthest = -1.0f;
                    for (const Vector3 &h : hues)
                        if (const float d = (tints[nearest(h, tints, n)] - h).lengthSquared(); d > farthest)
                        {
                            farthest = d;
                            tints[n] = h;
                        }
                }
                for (int pass = 0; pass < 8; ++pass)
                {
                    Vector3 sum[4];
                    float count[4] = {};
                    for (const Vector3 &h : hues)
                    {
                        const uint32_t k = nearest(h, tints, 4);
                        sum[k] += h;
                        count[k] += 1.0f;
                    }
                    for (int k = 0; k < 4; ++k)
                        if (count[k] > 0.0f)
                            tints[k] = sum[k] * (1.0f / count[k]);
                }
            }

            Vector3 drawn(const std::vector<Light> &lights, float sun, float base)
            {
                std::vector<Light> dimmed = lights;
                for (Light &l : dimmed)
                {
                    if (l.type == LIGHT_DIRECTIONAL)
                        l.intensity *= sun;
                    l.prepare();
                }
                Vector3 sum;
                for (int k = 0; k < 6; ++k)
                {
                    const float side = k & 1 ? 1.0f : -1.0f;
                    float r, g, b;
                    lightLambert(Vector3(k / 2 == 0 ? side : 0.0f, k / 2 == 1 ? side : 0.0f, k / 2 == 2 ? side : 0.0f), dimmed.data(), static_cast<int>(dimmed.size()), base, base,
                                 base, r, g, b);
                    sum += Vector3(r, g, b) * (1.0f / 6.0f);
                }
                return sum;
            }

            Vector3 untoned(const ToneParams &tone, float level)
            {
                float lo = 0.0f, hi = 16.0f;
                for (int k = 0; k < 24; ++k)
                {
                    const float mid = (lo + hi) * 0.5f;
                    (luma(tone(Vector3(mid, mid, mid))) < level ? lo : hi) = mid;
                }
                return Vector3(lo, lo, lo);
            }

            void fillBuried(std::vector<TraceProbe> &probes, uint32_t dx, uint32_t dy, uint32_t dz)
            {
                for (bool grew = true; grew;)
                {
                    grew = false;
                    const std::vector<TraceProbe> from = probes;
                    for (uint32_t i = 0; i < probes.size(); ++i)
                    {
                        if (!from[i].buried)
                            continue;
                        const int x = static_cast<int>(i % dx), y = static_cast<int>(i / dx % dy), z = static_cast<int>(i / dx / dy);
                        TraceProbe sum;
                        float count = 0.0f;
                        for (int k = 0; k < 6; ++k)
                        {
                            const int step = k & 1 ? 1 : -1, nx = x + (k / 2 == 0 ? step : 0), ny = y + (k / 2 == 1 ? step : 0), nz = z + (k / 2 == 2 ? step : 0);
                            if (nx < 0 || ny < 0 || nz < 0 || nx >= static_cast<int>(dx) || ny >= static_cast<int>(dy) || nz >= static_cast<int>(dz))
                                continue;
                            const TraceProbe &p = from[(static_cast<size_t>(nz) * dy + static_cast<uint32_t>(ny)) * dx + static_cast<uint32_t>(nx)];
                            if (p.buried)
                                continue;
                            sum.color += p.color;
                            sum.sun += p.sun;
                            sum.sky += p.sky;
                            count += 1.0f;
                        }
                        if (count == 0.0f)
                            continue;
                        probes[i] = {sum.color * (1.0f / count), sum.sun / count, sum.sky / count, false};
                        grew = true;
                    }
                }
            }
        }

        ProbeBake bakeProbes(const LightScene &scene, Tracer &tracer, const BakeConfig &cfg)
        {
            ProbeBake out;
            Vector3 lo(1e30f, 1e30f, 1e30f), hi(-1e30f, -1e30f, -1e30f);
            for (const BakeTri &t : scene.base.trace.tris)
                for (const Vector3 &p : {t.v0, t.v0 + t.e1, t.v0 + t.e2})
                {
                    lo = Vector3(std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z));
                    hi = Vector3(std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z));
                }
            if (const AABB &area = cfg.probeArea; area.max.x > area.min.x && area.max.y > area.min.y && area.max.z > area.min.z)
            {
                lo = area.min;
                hi = area.max;
            }
            const float cell = cfg.probeCell;
            const auto along = [cell](float from, float to, uint32_t most) { return std::clamp(static_cast<uint32_t>((to - from) / cell) + 2u, 2u, most); };
            out.cell = cell;
            out.dx = along(lo.x, hi.x, 64);
            out.dy = along(lo.y, hi.y, 32);
            out.dz = along(lo.z, hi.z, 64);
            out.origin = (lo + hi) * 0.5f - Vector3(static_cast<float>(out.dx - 1), static_cast<float>(out.dy - 1), static_cast<float>(out.dz - 1)) * (cell * 0.5f);

            std::vector<Vector3> at;
            for (uint32_t z = 0; z < out.dz; ++z)
                for (uint32_t y = 0; y < out.dy; ++y)
                    for (uint32_t x = 0; x < out.dx; ++x)
                        at.push_back(out.origin + Vector3(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)) * cell);
            TraceSettings settings;
            settings.bounces = cfg.bounces;
            settings.clampIndirect = cfg.clampIndirect;
            std::vector<TraceProbe> probes = tracer.probes(at, cell, cfg.probeSamples, settings);
            fillBuried(probes, out.dx, out.dy, out.dz);

            float brightest = 1.0f / 16.0f;
            for (TraceProbe &p : probes)
            {
                const Vector3 fill = drawn(scene.base.lights, detail::mesh::sunMod(p.sun), detail::mesh::skyFaceMod(p.sky));
                const Vector3 due = drawn(scene.base.lights, p.sun, 1.0f) - drawn(scene.base.lights, 0.0f, 1.0f) + drawn(scene.base.lights, 0.0f, p.sky);
                const float sum = luma(scene.base.tone(p.color + untoned(scene.base.tone, luma(due))));
                p.color = scene.base.tone(p.color);
                p.color = p.color * (std::max(sum - luma(fill), 0.0f) / std::max(luma(p.color), 1e-4f));
                brightest = std::max(brightest, luma(p.color));
            }
            chooseTints(probes, out.tint);
            for (const TraceProbe &p : probes)
            {
                const float l = luma(p.color);
                const auto level = [](float v, float top) { return static_cast<uint32_t>(std::clamp(v, 0.0f, 1.0f) * top + 0.5f); };
                const uint32_t tint = l > 1e-3f ? nearest(p.color * (1.0f / l), out.tint, 4) : 0u;
                out.probes.push_back(static_cast<uint16_t>(level(p.sun, 31.0f) << 11 | level(p.sky, 31.0f) << 6 | level(l / brightest, 15.0f) << 2 | tint));
            }
            for (Vector3 &t : out.tint)
                t = t * brightest;
            return out;
        }
    }
}
