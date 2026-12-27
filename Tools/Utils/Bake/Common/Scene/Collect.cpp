#include "Common/Scene/Collect.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "Common/Image.hpp"
namespace pip3D
{
    namespace Bake
    {
        namespace
        {
            using detail::MeshAccess;

            constexpr float kSkyShare = 0.55f;
            constexpr float kSmoothest = 0.5f;

            Vector3 toned(const Color &c, float k = 1.0f)
            {
                float r, g, b;
                c.toFloat(r, g, b);
                return Vector3(r * k, g * k, b * k);
            }

            Vector3 product(const Vector3 &a, const Vector3 &b) { return Vector3(a.x * b.x, a.y * b.y, a.z * b.z); }

            void set(float (&to)[3], const Vector3 &v)
            {
                to[0] = v.x;
                to[1] = v.y;
                to[2] = v.z;
            }

            uint32_t packTint(const Vector3 &c)
            {
                const auto byte = [](float v) { return static_cast<uint32_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
                return byte(c.x) | byte(c.y) << 8 | byte(c.z) << 16 | 0xFF000000u;
            }

            class Collector
            {
            public:
                Collector(BakeScene &scene, const CollectOptions &options, bool visibleEmitters)
                    : scene_(scene), options_(options), visibleEmitters_(visibleEmitters), white_(scene.trace.solid(1.0f, 1.0f, 1.0f)) {}

                void add(MeshInstance &inst, size_t index)
                {
                    BakeObject object;
                    object.inst = &inst;
                    object.index = index;
                    BakeMesh &mesh = meshOf(*inst.mesh());
                    const Vector3 scale = inst.scale();
                    mesh.scale = std::max({mesh.scale, std::fabs(scale.x), std::fabs(scale.y), std::fabs(scale.z)});
                    object.mesh = &mesh;
                    faces(inst, object);
                    if (!inst.isEmissive())
                        scene_.objects.push_back(std::move(object));
                }

                void lights(Renderer &r)
                {
                    for (int i = 0; i < r.getLightCount(); ++i)
                        light(r.getLights()[i]);
                    for (int i = 0; i < r.getLampCount(); ++i)
                        lamp(*r.getLamp(i));
                    TraceSky &sky = scene_.trace.sky;
                    sky.top = toned(r.sky().getTop());
                    sky.horizon = toned(r.sky().getHorizon());
                    sky.ground = toned(r.sky().getGround());
                    sky.level = kSkyShare * r.getAmbientScale();
                    scene_.tone.exposure = getShading().exposureCoeff * r.getExposureScale();
                    scene_.tone.knee = getShading().toneKnee;
                    scene_.lights.assign(r.getLights(), r.getLights() + r.getLightCount());
                }

            private:
                BakeMesh &meshOf(const Mesh &mesh)
                {
                    const auto [found, fresh] = scene_.meshes.try_emplace(&mesh);
                    BakeMesh &m = found->second;
                    if (!fresh)
                        return m;
                    m.key = static_cast<uint32_t>(scene_.meshes.size() - 1);
                    m.positions.reserve(mesh.numVertices());
                    mesh.forEachPosition([&](const Vector3 &p) { m.positions.push_back(p); });
                    const uint32_t size = MeshAccess::attrRecordSize(mesh);
                    for (uint32_t c = 0; c < MeshAccess::numChunks(mesh); ++c)
                    {
                        const detail::MeshChunk &chunk = MeshAccess::getChunk(mesh, c);
                        const uint8_t *record = MeshAccess::chunkAttrs(mesh, chunk);
                        for (uint32_t a = 0; a < chunk.attrCount; ++a, record += size)
                        {
                            m.normals.push_back(size && mesh.hasNormals() ? MeshAccess::attrNormal(mesh, record) : Vector3());
                            float u = 0.0f, v = 0.0f;
                            if (size && mesh.hasUV())
                                MeshAccess::attrUV(mesh, record, u, v);
                            m.uv.insert(m.uv.end(), {u, v});
                        }
                    }
                    mesh.forEachFace([&](uint32_t, uint32_t p0, uint32_t p1, uint32_t p2, uint32_t a0, uint32_t a1, uint32_t a2) {
                        m.corners.insert(m.corners.end(), {p0, p1, p2});
                        m.attributes.insert(m.attributes.end(), {a0, a1, a2});
                    });
                    return m;
                }

                std::pair<TraceMap, uint32_t> mapOf(const Texture *texture)
                {
                    if (!texture)
                        return {white_, 0u};
                    const auto [found, fresh] = maps_.try_emplace(texture);
                    if (!fresh)
                        return found->second;
                    const uint32_t w = texture->width(), h = texture->height();
                    std::vector<uint32_t> rgba;
                    rgba.reserve(static_cast<size_t>(w) * h);
                    uint32_t flags = 0;
                    for (uint32_t y = 0; y < h; ++y)
                        for (uint32_t x = 0; x < w; ++x)
                        {
                            const uint32_t c = texture->data[texture->tiled ? tiledTexel(x, y, texture->shiftU) : (y << texture->shiftU) | x];
                            const bool hole = texture->cutout && c == kHole;
                            flags |= hole ? kMatAlpha : 0u;
                            rgba.push_back((c >> 11) * 255u / 31u | (c >> 5 & 63u) * 255u / 63u << 8 | (c & 31u) * 255u / 31u << 16 | (hole ? 0u : 0xFF000000u));
                        }
                    return found->second = {scene_.trace.image(rgba.data(), w, h), flags};
                }

                uint32_t materialOf(const Texture *texture, uint32_t tint)
                {
                    const auto [found, fresh] = materials_.try_emplace({texture, tint});
                    if (fresh)
                    {
                        const auto [map, flags] = mapOf(texture);
                        found->second = scene_.trace.material(map, flags | kMatTopDown, tint);
                    }
                    return found->second;
                }

                void faces(const MeshInstance &inst, BakeObject &object)
                {
                    const Mesh &mesh = *inst.mesh();
                    const BakeMesh &m = *object.mesh;
                    const AffineMatrix &world = inst.transform();
                    const NormalMatrix turn(world);
                    const Vector3 paint = toned(inst.color());
                    const uint32_t parts = MeshAccess::hasSubMeshes(mesh) ? MeshAccess::numSubMeshes(mesh) : 0;
                    const Texture *whole = MeshAccess::isTextured(mesh) ? mesh.getTexture() : nullptr;
                    const uint32_t count = static_cast<uint32_t>(m.corners.size() / 3);
                    const uint32_t source = visibleEmitters_ && inst.isEmissive()
                                                ? scene_.trace.material(white_, kMatSource, packTint(toned(inst.emissiveColor())), {}, {}, inst.emissiveIntensity())
                                                : 0;
                    object.faceTri.assign(count, kNoFace);
                    for (uint32_t f = 0, part = 0; f < count; ++f)
                    {
                        BakeTri t;
                        const auto corner = [&](uint32_t k) { return world.transformPoint(m.positions[m.corners[f * 3 + k]]); };
                        if (!t.set(corner(0), corner(1), corner(2)))
                            continue;
                        if (inst.isEmissive())
                        {
                            if (detail::InstanceAccess::lamp(inst))
                                glow(inst, t);
                            if (!visibleEmitters_)
                                continue;
                            t.material = source;
                            scene_.trace.tris.push_back(t);
                            continue;
                        }
                        while (part + 1 < parts && f >= MeshAccess::subMeshFaceEnd(mesh, part))
                            ++part;
                        const Texture *texture = parts && MeshAccess::multiTextured(mesh) ? MeshAccess::subMeshTexture(mesh, part) : whole;
                        t.material = materialOf(texture && texture->data ? texture : nullptr,
                                                packTint(parts ? product(paint, toned(MeshAccess::subMeshColor(mesh, part))) : paint));
                        for (uint32_t k = 0; k < 3; ++k)
                        {
                            const uint32_t a = m.attributes[f * 3 + k];
                            t.uv[k * 2] = m.uv[a * 2];
                            t.uv[k * 2 + 1] = m.uv[a * 2 + 1];
                            if (m.normals[a].lengthSquared() < 0.25f)
                                continue;
                            const Vector3 n = turn.transform(m.normals[a]);
                            if (n.dot(t.flat) > kSmoothest)
                                t.normal[k] = n;
                        }
                        object.faceTri[f] = static_cast<uint32_t>(scene_.trace.tris.size());
                        scene_.trace.tris.push_back(t);
                    }
                }

                void glow(const MeshInstance &inst, const BakeTri &t)
                {
                    TraceLamp l;
                    l.kind = static_cast<float>(kLampFace);
                    set(l.pos, t.v0);
                    set(l.u, t.e1);
                    set(l.v, t.e2);
                    set(l.dir, t.flat);
                    set(l.power, toned(inst.emissiveColor(), inst.emissiveIntensity()));
                    l.size = t.e1.cross(t.e2).length() * 0.5f;
                    scene_.trace.lamps.push_back(l);
                }

                void light(const Light &l)
                {
                    if (l.intensity <= 0.0f || l.color.rgb565 == 0)
                        return;
                    TraceLamp t;
                    if (l.type == LIGHT_DIRECTIONAL)
                    {
                        Vector3 toward = l.direction * -1.0f;
                        if (toward.lengthSquared() < 1e-12f)
                            return;
                        toward.normalize();
                        t.kind = static_cast<float>(kLampSun);
                        set(t.dir, toward);
                        set(t.power, toned(l.color, l.intensity * kPi));
                        t.size = options_.sunAngularRadius;
                    }
                    else
                    {
                        if (l.range <= 0.0f)
                            return;
                        t.kind = static_cast<float>(kLampPoint);
                        set(t.pos, l.position);
                        set(t.power, toned(l.color, l.intensity));
                        t.size = options_.lampRadius;
                        t.range = l.range;
                    }
                    scene_.trace.lamps.push_back(t);
                }

                void lamp(const Lamp &l)
                {
                    if (l.intensity <= 0.0f)
                        return;
                    TraceLamp t;
                    Vector3 toward = l.direction;
                    if (toward.lengthSquared() > 1e-12f)
                        toward.normalize();
                    set(t.dir, toward);
                    t.range = l.range;
                    if (detail::isWindow(l))
                    {
                        t.kind = static_cast<float>(kLampRect);
                        set(t.pos, l.position + (l.sideA + l.sideB) * 0.5f);
                        set(t.u, l.sideA * 0.5f);
                        set(t.v, l.sideB * 0.5f);
                        set(t.power, toned(l.color, l.intensity * kPi * l.sideA.cross(l.sideB).length()));
                        t.angle = kPi * 0.25f;
                    }
                    else
                    {
                        t.kind = static_cast<float>(l.angle > 0.5f ? kLampSpot : kLampPoint);
                        set(t.pos, l.position);
                        set(t.power, toned(l.color, l.intensity));
                        t.size = options_.lampRadius;
                        t.angle = std::min(l.angle, 89.0f) * kDegToRad;
                        t.soft = std::clamp(l.soft, 0.02f, 1.0f);
                    }
                    scene_.trace.lamps.push_back(t);
                }

                BakeScene &scene_;
                CollectOptions options_;
                bool visibleEmitters_;
                TraceMap white_;
                std::map<const Texture *, std::pair<TraceMap, uint32_t>> maps_;
                std::map<std::pair<const Texture *, uint32_t>, uint32_t> materials_;
            };
        }

        Vector3 ToneParams::operator()(const Vector3 &light) const
        {
            const float bright = luma(light);
            if (bright <= 1e-6f)
                return Vector3();
            const float k = exposure / (knee + bright);
            return Vector3(std::min(light.x * k, 1.0f), std::min(light.y * k, 1.0f), std::min(light.z * k, 1.0f));
        }

        BakeScene collectScene(Renderer &r, const std::vector<MeshInstance *> &instances, const CollectOptions &options, bool visibleEmitters)
        {
            BakeScene scene;
            Collector collector(scene, options, visibleEmitters);
            for (size_t i = 0; i < instances.size(); ++i)
                if (instances[i] && instances[i]->isVisible() && instances[i]->mesh())
                    collector.add(*instances[i], i);
            collector.lights(r);
            return scene;
        }
    }
}
