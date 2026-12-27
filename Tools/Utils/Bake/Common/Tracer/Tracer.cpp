#include "Common/Tracer/Tracer.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <stdexcept>

#include "Common/Tracer/Gpu.hpp"
#include "Common/Tracer/TraceSpv.hpp"
#include "Common/Console.hpp"
#include "Common/Image.hpp"
#include "Common/Tracer/Denoise.hpp"
namespace pip3D
{
    namespace Bake
    {
        namespace
        {
            constexpr uint32_t kChunk = 65536;
            constexpr uint32_t kShare = 32;
            constexpr uint32_t kGroup = 64;
            constexpr uint32_t kAllLamps = 256;

            enum : uint32_t
            {
                kSurface,
                kDirect,
                kIndirect,
                kBlocked,
                kView,
                kShade,
                kGlossy,
                kProbe
            };

            struct Push
            {
                uint32_t mode, first, count, sampleAt, samples, lampCount, bounces, seed;
                float limit, exposure, knee, spare;
                float skyTop[4], skyHorizon[4], skyGround[4];
                float eye[4], ambient[4];
            };
            static_assert(sizeof(Push) == 128);

            float word(uint32_t v)
            {
                float f;
                std::memcpy(&f, &v, 4);
                return f;
            }
        }

        TraceMap TraceScene::image(const uint32_t *rgba, uint32_t width, uint32_t height)
        {
            const TraceMap map{static_cast<uint32_t>(images.size()), width, height};
            images.insert(images.end(), rgba, rgba + static_cast<size_t>(width) * height);
            return map;
        }

        TraceMap TraceScene::solid(float r, float g, float b)
        {
            const auto byte = [](float v) { return static_cast<uint32_t>(std::max(0.0f, std::min(1.0f, v)) * 255.0f + 0.5f); };
            const uint32_t texel = byte(r) | byte(g) << 8 | byte(b) << 16 | 0xFF000000u;
            return image(&texel, 1, 1);
        }

        uint32_t TraceScene::material(const TraceMap &color, uint32_t flags, uint32_t tint, const TraceMap &emit, const TraceMap &bump,
                                      float depth, float metal, float rough)
        {
            materials.push_back({{color.at, color.width, color.height}, flags, {bump.at, bump.width, bump.height}, depth, {emit.at, emit.width, emit.height}, tint, metal, rough, {}});
            return static_cast<uint32_t>(materials.size() - 1);
        }

        Tracer::Tracer(const TraceScene &scene) : scene_(scene), gpu_(std::make_shared<Gpu::Device>())
        {
            if (scene.tris.empty())
                throw std::runtime_error("the scene has no triangles");
            const BakeBVH bvh(scene.tris);
            order_ = bvh.order();
            place_.resize(order_.size());
            tris_.assign(order_.size() * 20, 0.0f);
            for (size_t i = 0; i < order_.size(); ++i)
            {
                const BakeTri &t = scene.tris[order_[i]];
                place_[order_[i]] = static_cast<uint32_t>(i);
                const float row[20] = {t.v0.x, t.v0.y, t.v0.z, word(t.material), t.e1.x, t.e1.y, t.e1.z, word(packNormal(t.normal[0])),
                                       t.e2.x, t.e2.y, t.e2.z, word(packNormal(t.normal[1])), t.uv[0], t.uv[1], t.uv[2], t.uv[3],
                                       t.uv[4], t.uv[5], word(packNormal(t.normal[2])), 0.0f};
                std::memcpy(&tris_[i * 20], row, sizeof(row));
            }
            for (const BakeBVH::Node &n : bvh.nodes())
            {
                const float row[8] = {n.lo.x - 1e-4f, n.lo.y - 1e-4f, n.lo.z - 1e-4f, word(n.count ? n.first : n.left),
                                      n.hi.x + 1e-4f, n.hi.y + 1e-4f, n.hi.z + 1e-4f, word(n.count ? n.count : 0x80000000u | n.right)};
                nodes_.insert(nodes_.end(), row, row + 8);
            }
        }

        const std::string &Tracer::device() const { return gpu_->name(); }

        std::vector<float> Tracer::run(const std::vector<float> &items, uint32_t count, const Pass &pass)
        {
            static const float kNone[20] = {};
            const size_t resultBytes = static_cast<size_t>(count) * pass.stride * 16;
            const std::vector<Gpu::Data> buffers = {
                {nodes_.data(), nodes_.size() * 4},
                {tris_.data(), tris_.size() * 4},
                {scene_.materials.data(), scene_.materials.size() * sizeof(TraceMaterial)},
                {scene_.images.data(), scene_.images.size() * 4},
                {scene_.lamps.empty() ? static_cast<const void *>(kNone) : scene_.lamps.data(),
                 std::max<size_t>(1, scene_.lamps.size()) * sizeof(TraceLamp)},
                {items.data(), items.size() * 4},
                {nullptr, resultBytes}};
            gpu_->load(Gpu::kVulkanSpv, Gpu::kVulkanSpvSize, sizeof(Push), buffers);

            Push push{};
            push.mode = pass.mode;
            push.count = count;
            push.lampCount = static_cast<uint32_t>(scene_.lamps.size());
            push.bounces = pass.bounces;
            push.seed = 0x5EEDu + pass.mode;
            push.limit = pass.limit;
            push.exposure = pass.exposure;
            push.knee = pass.knee;
            push.eye[0] = pass.eye.x;
            push.eye[1] = pass.eye.y;
            push.eye[2] = pass.eye.z;
            push.ambient[0] = pass.ambient.x;
            push.ambient[1] = pass.ambient.y;
            push.ambient[2] = pass.ambient.z;
            const Vector3 *sky[3] = {&scene_.sky.top, &scene_.sky.horizon, &scene_.sky.ground};
            float *to[3] = {push.skyTop, push.skyHorizon, push.skyGround};
            for (int i = 0; i < 3; ++i)
            {
                to[i][0] = sky[i]->x;
                to[i][1] = sky[i]->y;
                to[i][2] = sky[i]->z;
                to[i][3] = scene_.sky.level;
            }

            const bool every = (pass.mode == kDirect || pass.mode == kGlossy) && push.lampCount <= kAllLamps;
            const uint32_t chunk = kChunk * kShare / std::max(kShare, every ? push.lampCount : 0u) / kGroup * kGroup;
            const auto start = std::chrono::steady_clock::now();
            auto shown = start;
            const uint64_t total = static_cast<uint64_t>(pass.samples) * count;
            uint64_t done = 0;
            for (uint32_t at = 0; at < pass.samples; at += pass.perDispatch)
            {
                push.sampleAt = at;
                push.samples = std::min(pass.perDispatch, pass.samples - at);
                for (uint32_t first = 0; first < count; first += chunk)
                {
                    push.first = first;
                    push.count = std::min(count, first + chunk);
                    gpu_->dispatch((push.count - first + kGroup - 1) / kGroup, &push);
                    done += static_cast<uint64_t>(push.count - first) * push.samples;
                    const auto now = std::chrono::steady_clock::now();
                    if (pass.label && now - shown > std::chrono::seconds(5))
                    {
                        shown = now;
                        say("%s: %u%%", pass.label, static_cast<unsigned>(done * 100 / total));
                    }
                }
            }
            std::vector<float> result(static_cast<size_t>(count) * pass.stride * 4);
            gpu_->read(6, result.data(), resultBytes);
            if (pass.label)
                say("%s: %.1f s", pass.label, std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
            return result;
        }

        std::vector<float> Tracer::place(const std::vector<TracePoint> &points, const std::vector<TraceLayout> &layouts) const
        {
            std::vector<float> items(points.size() * 8);
            for (size_t i = 0; i < points.size(); ++i)
            {
                const TracePoint &p = points[i];
                const float near = p.layout < layouts.size() ? std::max(layouts[p.layout].texelMeters * 12.0f, 0.3f) : 0.0f;
                const float row[8] = {p.b1, p.b2, word(place_[p.tri]), near, p.step[0], p.step[1], p.step[2], p.step[3]};
                std::memcpy(&items[i * 8], row, sizeof(row));
            }
            return items;
        }

        std::vector<float> Tracer::rays(const std::vector<Vector3> &from, const std::vector<Vector3> &to, float width)
        {
            std::vector<float> items(to.size() * 8, 0.0f);
            for (size_t i = 0; i < to.size(); ++i)
            {
                const Vector3 &a = from[from.size() == 1 ? 0 : i];
                const float row[7] = {a.x, a.y, a.z, width, to[i].x, to[i].y, to[i].z};
                std::memcpy(&items[i * 8], row, sizeof(row));
            }
            return items;
        }

        std::vector<Vector3> Tracer::mean(const std::vector<float> &sums)
        {
            std::vector<Vector3> out(sums.size() / 4);
            for (size_t i = 0; i < out.size(); ++i)
                out[i] = Vector3(sums[i * 4], sums[i * 4 + 1], sums[i * 4 + 2]) * (1.0f / std::max(sums[i * 4 + 3], 1.0f));
            return out;
        }

        TraceResult Tracer::bake(const std::vector<TracePoint> &points, const std::vector<TraceLayout> &layouts, const TraceSettings &settings)
        {
            const uint32_t n = static_cast<uint32_t>(points.size());
            TraceResult out;
            if (!n)
                return out;
            const std::vector<float> items = place(points, layouts);

            const std::vector<float> s = run(items, n, {kSurface, settings.surfaceSamples, 4, 3, 0, 0.0f, "surfaces"});
            const float ks = 1.0f / static_cast<float>(settings.surfaceSamples);
            out.albedo.resize(n);
            out.emit.resize(n);
            out.normal.resize(n);
            out.alpha.resize(n);
            out.buried.assign(n, 0);
            for (uint32_t i = 0; i < n; ++i)
            {
                const float *a = &s[static_cast<size_t>(i) * 12];
                out.albedo[i] = Vector3(a[0], a[1], a[2]) * ks;
                out.alpha[i] = a[3] * ks;
                out.emit[i] = Vector3(a[4], a[5], a[6]) * ks;
                Vector3 nrm(a[8], a[9], a[10]);
                nrm.normalize();
                out.normal[i] = nrm;
            }

            const auto gather = [&](const Pass &pass, std::vector<Vector3> &mean, std::vector<float> &variance) {
                const std::vector<float> sum = run(items, n, pass);
                mean.resize(n);
                variance.resize(n);
                const float k = 1.0f / static_cast<float>(pass.samples);
                for (uint32_t i = 0; i < n; ++i)
                {
                    const float *a = &sum[static_cast<size_t>(i) * 8];
                    mean[i] = Vector3(a[0], a[1], a[2]) * k;
                    const float light = luma(mean[i]);
                    variance[i] = std::max(a[4] * k - light * light, 0.0f) * k;
                    if (pass.mode == kIndirect)
                        out.buried[i] = a[5] * k > 0.5f;
                }
            };
            std::vector<float> varDirect, varIndirect;
            const uint32_t direct = scene_.lamps.size() > kAllLamps ? settings.directSamples * 4 : settings.directSamples;
            gather({kDirect, direct, 1, 2, 0, 0.0f, "direct light"}, out.direct, varDirect);
            gather({kIndirect, settings.bounceSamples, 4, 2, settings.bounces, settings.clampIndirect, "bounced light"}, out.indirect, varIndirect);

            if (settings.denoisePasses)
            {
                std::vector<uint32_t> first(layouts.size() + 1, 0);
                for (const TracePoint &p : points)
                    ++first[p.layout + 1];
                for (size_t k = 1; k < first.size(); ++k)
                    first[k] += first[k - 1];
                std::vector<uint32_t> list(n), at = first;
                for (uint32_t i = 0; i < n; ++i)
                    list[at[points[i].layout]++] = i;
                const auto smooth = [&](std::vector<Vector3> &values, const std::vector<float> &variance) {
                    for (size_t k = 0; k < layouts.size(); ++k)
                    {
                        const uint32_t w = layouts[k].width, h = layouts[k].height;
                        const size_t cells = static_cast<size_t>(w) * h;
                        DenoiseGuide guide;
                        guide.position.resize(cells);
                        guide.normal.resize(cells);
                        guide.cover.assign(cells, 0);
                        guide.variance.assign(cells, 0.0f);
                        std::vector<Vector3> image(cells);
                        for (uint32_t j = first[k]; j < first[k + 1]; ++j)
                        {
                            const uint32_t i = list[j];
                            const TracePoint &p = points[i];
                            const size_t cell = static_cast<size_t>(p.y) * w + p.x;
                            const BakeTri &t = scene_.tris[p.tri];
                            guide.position[cell] = t.v0 + t.e1 * p.b1 + t.e2 * p.b2;
                            guide.normal[cell] = t.normal[0] * (1.0f - p.b1 - p.b2) + t.normal[1] * p.b1 + t.normal[2] * p.b2;
                            guide.normal[cell].normalize();
                            image[cell] = values[i];
                            guide.variance[cell] = variance[i];
                            guide.cover[cell] = !out.buried[i];
                        }
                        denoise(image, guide, w, h, settings.denoisePasses, layouts[k].texelMeters);
                        for (uint32_t j = first[k]; j < first[k + 1]; ++j)
                            values[list[j]] = image[static_cast<size_t>(points[list[j]].y) * w + points[list[j]].x];
                    }
                };
                smooth(out.direct, varDirect);
                smooth(out.indirect, varIndirect);
            }
            out.light.resize(n);
            for (uint32_t i = 0; i < n; ++i)
                out.light[i] = out.direct[i] + out.indirect[i];
            return out;
        }

        std::vector<Vector3> Tracer::view(const std::vector<Vector3> &origins, const std::vector<Vector3> &directions,
                                          const TraceSettings &settings)
        {
            return mean(run(rays(origins, directions), static_cast<uint32_t>(directions.size()),
                            {kView, settings.bounceSamples, 1, 1, settings.bounces, settings.clampIndirect, "view"}));
        }

        std::vector<Vector3> Tracer::shade(const Vector3 &origin, const std::vector<Vector3> &directions, float pixel, uint32_t samples,
                                           float exposure, float knee, const Vector3 &ambient)
        {
            Pass pass{kShade, samples, 2, 1, 4, 6.0f, "cube"};
            pass.exposure = exposure;
            pass.knee = knee;
            pass.ambient = ambient;
            return mean(run(rays({origin}, directions, pixel), static_cast<uint32_t>(directions.size()), pass));
        }

        std::vector<Vector3> Tracer::glossy(const std::vector<TracePoint> &points, const Vector3 &eye, const TraceSettings &settings)
        {
            Pass pass{kGlossy, settings.bounceSamples, 1, 1, settings.bounces, settings.clampIndirect, "glossy"};
            pass.eye = eye;
            return mean(run(place(points, {}), static_cast<uint32_t>(points.size()), pass));
        }

        std::vector<TraceProbe> Tracer::probes(const std::vector<Vector3> &at, float cell, uint32_t samples, const TraceSettings &settings)
        {
            const std::vector<float> sums = run(rays(at, at, cell), static_cast<uint32_t>(at.size()),
                                                {kProbe, samples, 2, 3, settings.bounces, settings.clampIndirect, "probes"});
            std::vector<TraceProbe> out(at.size());
            const float k = 1.0f / static_cast<float>(samples);
            for (size_t i = 0; i < out.size(); ++i)
            {
                const float *a = &sums[i * 12];
                const Vector3 around = Vector3(a[0], a[1], a[2]) * k;
                const float light = luma(around), aimed = Vector3(a[4], a[5], a[6]).length() * k;
                out[i].color = around * (light > 1e-6f ? 1.0f + 0.5f * std::min(aimed / light, 1.0f) : 1.0f);
                out[i].sun = std::clamp(a[7] * k, 0.0f, 1.0f);
                out[i].sky = a[9] > 0.0f ? a[8] / a[9] : 0.0f;
                out[i].buried = a[10] * k > 0.25f;
            }
            return out;
        }

        std::vector<uint8_t> Tracer::blocked(const std::vector<Vector3> &from, const std::vector<Vector3> &to)
        {
            constexpr size_t kBatch = 1u << 21;
            std::vector<uint8_t> out;
            for (size_t at = 0; at < from.size(); at += kBatch)
            {
                const size_t end = std::min(at + kBatch, from.size());
                const std::vector<Vector3> a(from.begin() + static_cast<long>(at), from.begin() + static_cast<long>(end));
                const std::vector<Vector3> b(to.begin() + static_cast<long>(at), to.begin() + static_cast<long>(end));
                const std::vector<float> r = run(rays(a, b), static_cast<uint32_t>(a.size()), {kBlocked, 1, 1, 1});
                for (size_t i = 0; i < a.size(); ++i)
                    out.push_back(r[i * 4] > 0.5f);
            }
            return out;
        }
    }
}
