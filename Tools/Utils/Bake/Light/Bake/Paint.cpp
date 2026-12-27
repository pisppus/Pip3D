#include "Light/Bake/Paint.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "Common/Image.hpp"
#include "Common/Tracer/Denoise.hpp"
namespace pip3D
{
    namespace Bake
    {
        namespace
        {
            constexpr uint32_t kSeamPasses = 24;

            struct Corners
            {
                size_t at[4];
                float weight[4];
                float square = 0.0f;

                Corners(float x, float y, uint32_t width, uint32_t height)
                {
                    x = std::clamp(x - 0.5f, 0.0f, static_cast<float>(width - 1));
                    y = std::clamp(y - 0.5f, 0.0f, static_cast<float>(height - 1));
                    const uint32_t x0 = static_cast<uint32_t>(x), y0 = static_cast<uint32_t>(y);
                    const float fx = x - static_cast<float>(x0), fy = y - static_cast<float>(y0);
                    for (uint32_t k = 0; k < 4; ++k)
                    {
                        at[k] = static_cast<size_t>(std::min(y0 + (k >> 1), height - 1)) * width + std::min(x0 + (k & 1), width - 1);
                        weight[k] = (k & 1 ? fx : 1.0f - fx) * (k >> 1 ? fy : 1.0f - fy);
                        square += weight[k] * weight[k];
                    }
                }

                Vector3 read(const std::vector<Vector3> &image) const
                {
                    Vector3 sum;
                    for (int k = 0; k < 4; ++k)
                        sum += image[at[k]] * weight[k];
                    return sum;
                }

                void push(std::vector<Vector3> &image, const Vector3 &by) const
                {
                    for (int k = 0; k < 4; ++k)
                        image[at[k]] += by * weight[k];
                }
            };

            void closeSeams(std::vector<Vector3> &image, const Unwrap &map)
            {
                std::vector<std::pair<Corners, Corners>> pairs;
                for (const Seam &s : map.seams)
                {
                    const float length = std::max(std::hypot(s.a1[0] - s.a0[0], s.a1[1] - s.a0[1]), std::hypot(s.b1[0] - s.b0[0], s.b1[1] - s.b0[1]));
                    const int steps = static_cast<int>(std::ceil(length * 2.0f)) + 1;
                    for (int i = 0; i <= steps; ++i)
                    {
                        const float t = static_cast<float>(i) / static_cast<float>(steps);
                        const auto on = [&](const float *from, const float *to) {
                            return Corners(from[0] + (to[0] - from[0]) * t, from[1] + (to[1] - from[1]) * t, map.width, map.height);
                        };
                        pairs.emplace_back(on(s.a0, s.a1), on(s.b0, s.b1));
                    }
                }
                for (uint32_t pass = 0; pass < kSeamPasses; ++pass)
                    for (const auto &[a, b] : pairs)
                    {
                        const Vector3 gap = (a.read(image) - b.read(image)) * (0.8f / (a.square + b.square));
                        a.push(image, gap * -1.0f);
                        b.push(image, gap);
                    }
            }
        }

        void paintObjects(LightScene &scene, Tracer &tracer, const BakeConfig &cfg)
        {
            std::vector<TracePoint> points;
            std::vector<TraceLayout> layouts;
            for (size_t i = 0; i < scene.objects.size(); ++i)
            {
                const BakeObject &object = scene.base.objects[i];
                const Unwrap &map = scene.mapOf(object);
                layouts.push_back({map.width, map.height, object.mesh->scale / map.texels});
                for (uint32_t cell = 0; cell < map.cells.size(); ++cell)
                {
                    const Texel &t = map.cells[cell];
                    if (t.face == kNoFace || object.faceTri[t.face] == kNoFace)
                        continue;
                    const Vector3 &across = map.across[t.face], &down = map.down[t.face];
                    points.push_back({object.faceTri[t.face], t.b1, t.b2, {across.x, across.y, down.x, down.y}, static_cast<uint16_t>(cell % map.width), static_cast<uint16_t>(cell / map.width), static_cast<uint32_t>(i)});
                }
            }
            if (points.empty())
                throw std::runtime_error("no texel of the scene lies on a face");
            say("tracing %zu texels, %zu triangles, %zu lights on %s", points.size(), scene.base.trace.tris.size(), scene.base.trace.lamps.size(),
                tracer.device().c_str());

            TraceSettings settings;
            settings.directSamples = cfg.directSamples;
            settings.bounceSamples = cfg.bounceSamples;
            settings.bounces = cfg.bounces;
            settings.denoisePasses = cfg.denoisePasses;
            settings.clampIndirect = cfg.clampIndirect;
            const TraceResult traced = tracer.bake(points, layouts, settings);

            for (size_t i = 0, at = 0; i < scene.objects.size(); ++i)
            {
                const BakeObject &object = scene.base.objects[i];
                LightObject &result = scene.objects[i];
                const Unwrap &map = scene.mapOf(object);
                std::vector<uint8_t> cover(map.cells.size(), 0);
                std::vector<Vector3> paint(cfg.textures ? map.cells.size() : 0);
                result.color.assign(map.cells.size(), Vector3());
                result.hole.assign(map.cells.size(), 0);
                const size_t from = at;
                while (at < points.size() && points[at].layout == i)
                    ++at;
                const bool open = std::any_of(traced.buried.begin() + static_cast<long>(from), traced.buried.begin() + static_cast<long>(at), [](uint8_t b) { return !b; });
                for (size_t k = from; k < at; ++k)
                {
                    const size_t cell = static_cast<size_t>(points[k].y) * map.width + points[k].x;
                    if (cfg.textures)
                    {
                        const Vector3 &a = traced.albedo[k];
                        paint[cell] = Vector3(toSrgb(a.x), toSrgb(a.y), toSrgb(a.z));
                        result.hole[cell] = traced.alpha[k] < 0.5f;
                    }
                    if (open && traced.buried[k])
                        continue;
                    result.color[cell] = scene.base.tone(traced.light[k]);
                    cover[cell] = 1;
                }
                dilate(result.color, cover, map.width, map.height, 32);
                closeSeams(result.color, map);
                if (!cfg.textures)
                    continue;
                for (size_t k = from; k < at; ++k)
                    cover[static_cast<size_t>(points[k].y) * map.width + points[k].x] = 2;
                for (uint8_t &c : cover)
                    c = c == 2;
                dilate(paint, cover, map.width, map.height, 32);
                for (size_t cell = 0; cell < paint.size(); ++cell)
                {
                    Vector3 &c = result.color[cell];
                    c = Vector3(c.x * paint[cell].x, c.y * paint[cell].y, c.z * paint[cell].z);
                }
            }
        }
    }
}
