#include <atomic>
#include <cstring>

#include "Rendering/Environment/Water/Shared.hpp"
#include "Core/Mem.hpp"
#include "Rendering/Renderer.hpp"
#include "Math/Shapes.hpp"
#include "Rendering/Mesh/Instance.hpp"

namespace pip3D
{
    using namespace detail::water;
    void Water::setStyle(WaterStyle style) noexcept
    {
        struct Preset
        {
            Color deep, shallow;
            float clarity, sky, waves, length, speed, foam, sight;
        };
        static const Preset kPresets[] = {
            {rgb(26, 70, 70), rgb(92, 138, 112), 2.5f, 0.72f, 0.45f, 3.0f, 1.0f, 0.5f, 12.0f},
            {rgb(6, 38, 92), rgb(30, 140, 170), 6.0f, 0.9f, 0.7f, 8.0f, 1.0f, 0.7f, 20.0f},
            {rgb(28, 62, 62), rgb(80, 120, 96), 1.5f, 0.75f, 0.35f, 1.6f, 2.5f, 0.45f, 6.0f},
            {rgb(20, 110, 170), rgb(110, 210, 225), 12.0f, 0.6f, 0.12f, 1.2f, 0.6f, 0.0f, 30.0f},
            {rgb(34, 42, 18), rgb(78, 84, 34), 0.35f, 0.5f, 0.06f, 1.5f, 0.3f, 0.12f, 2.5f},
        };
        const Preset &p = kPresets[static_cast<int>(style) < 5 ? static_cast<int>(style) : 0];
        deep_ = p.deep;
        shallow_ = p.shallow;
        clarity_ = p.clarity;
        sky_ = p.sky;
        waves_ = p.waves;
        length_ = p.length;
        speed_ = p.speed;
        foam_ = p.foam;
        sight_ = p.sight;
    }

    float Water::height(float x, float z) const noexcept
    {
        float h = level_;
        for (int i = 0; i < kSwell; ++i)
            h += amp_[i] * fastSin(kTwoPi * (cycles_[i] * (dirX_[i] * x + dirZ_[i] * z) + phase_[i]));
        return h;
    }

    Vector3 Water::normal(float x, float z) const noexcept
    {
        float sx = 0.0f, sz = 0.0f;
        for (int i = 0; i < kSwell; ++i)
        {
            const float k = kTwoPi * cycles_[i];
            const float c = amp_[i] * k *
                            fastSin(kTwoPi * (cycles_[i] * (dirX_[i] * x + dirZ_[i] * z) + phase_[i] + 0.25f));
            sx += c * dirX_[i];
            sz += c * dirZ_[i];
        }
        Vector3 n(-sx, 1.0f, -sz);
        n.normalize();
        return n;
    }

    void Water::bob(MeshInstance *object, float yawDeg, float sink) const noexcept
    {
        if (!object)
            return;
        const Vector3 p = object->position();
        const Vector3 n = normal(p.x, p.z);
        const float tilt = acosf(n.y > 1.0f ? 1.0f : n.y);
        object->setPosition(p.x, height(p.x, p.z) - sink, p.z);
        object->setRotation(fromAxisAngle(Vector3(n.z, 0.0f, -n.x), tilt) *
                            fromEuler(0.0f, yawDeg * kDegToRad, 0.0f));
    }

    void Water::note(const MeshInstance *instance, uint16_t faces, float level, float minX, float maxX, float minZ,
                     float maxZ) noexcept
    {
        for (int i = 0; i < nextCount_; ++i)
        {
            Body &b = next_[i];
            if (b.instance != instance)
                continue;
            b.level = level;
            b.minX = minX;
            b.maxX = maxX;
            b.minZ = minZ;
            b.maxZ = maxZ;
            if (b.faces != faces)
                b.twoSided = -1;
            b.faces = faces;
            return;
        }
        if (nextCount_ >= kMaxBodies)
            return;
        int8_t two = -1;
        for (int i = 0; i < bodyCount_; ++i)
        {
            if (body_[i].instance == instance && body_[i].faces == faces)
                two = body_[i].twoSided;
        }
        next_[nextCount_++] = Body{instance, level, minX, maxX, minZ, maxZ, faces, two};
    }

    Water::Body *Water::find(const MeshInstance *instance) noexcept
    {
        for (int i = 0; i < nextCount_; ++i)
        {
            if (next_[i].instance == instance)
                return &next_[i];
        }
        return nullptr;
    }

    void Water::beginFrame(Renderer &r, float dt) noexcept
    {
        for (int i = 0; i < kWaves; ++i)
        {
            const float length = length_ * kWaveDefs[i].length;
            float s, c;
            fastSinCos((flow_ + kWaveDefs[i].angle) * kDegToRad, s, c);
            dirX_[i] = c;
            dirZ_[i] = s;
            cycles_[i] = 1.0f / length;
            amp_[i] = waves_ * kSteep * kWaveDefs[i].steep * length * (1.0f / kTwoPi);
            const float rate = sqrtf(kGravity / (kTwoPi * length));
            phase_[i] -= (rate < kMaxRate ? rate : kMaxRate) * speed_ * dt;
            phase_[i] -= static_cast<float>(static_cast<int>(phase_[i]));
        }

        clock_ += dt;
        ++frame_;
        int alive = 0;
        for (int i = 0; i < rippleCount_; ++i)
        {
            Ripple rp = ripples_[i];
            rp.age += dt;
            if (rp.age < rippleLife(rp.power))
                ripples_[alive++] = rp;
        }
        rippleCount_ = alive;

        std::memcpy(body_, next_, sizeof(Body) * static_cast<size_t>(nextCount_));
        bodyCount_ = nextCount_;
        nextCount_ = 0;
        level_ = bodyCount_ ? body_[0].level : level_;

        const float sun = r.sunEnabled_ ? clamp(r.sunIntensity_, 0.0f, 1.0f) : 0.0f;
        light_ = clamp(r.ambientScale_ * (0.3f + 0.7f * sun), 0.1f, 1.0f);

        const Vector3 &eye = r.camera_.eye;
        bool inside = false;
        float surf = level_;
        if (underwaterOn_)
        {
            for (int i = 0; i < bodyCount_ && !inside; ++i)
            {
                const Body &bd = body_[i];
                if (eye.x > bd.minX && eye.x < bd.maxX && eye.z > bd.minZ && eye.z < bd.maxZ)
                {
                    inside = true;
                    surf = bd.level;
                }
            }
        }
        surf_ = surf;
        submerged_ = inside && eye.y < surf + (submerged_ ? 0.03f : -0.01f);
        straddle_ = false;
        if (inside && !submerged_)
        {
            const float fy = r.camera_.forward().y;
            const float tanH = tanf(r.camera_.fovY * kDegToRad * 0.5f);
            const float rest = 1.0f - fy * fy;
            const float cosP = rest > 0.0f ? rest * fastInvSqrt(rest) : 0.0f;
            straddle_ = eye.y - surf < r.camera_.zNear * (absf(fy) + cosP * tanH * 1.15f) + 0.03f;
        }
        depthNow_ = surf - eye.y > 0.0f ? surf - eye.y : 0.0f;
        if (submerged_ || straddle_)
        {
            const float depth = depthNow_;
            const float dim = light_ * (0.35f + 0.65f / (1.0f + depth * 0.12f));
            const Rgb deep = scale(rgbOf(deep_.rgb565), dim);
            const Rgb shallow = scale(rgbOf(shallow_.rgb565), dim);
            const Rgb fog = mix(deep, shallow, 0.45f);
            const Rgb top = mix(shallow, Rgb{255.0f, 255.0f, 255.0f}, 0.3f);
            const auto pack = [](const Rgb &c) { return rgb(static_cast<uint8_t>(c.r), static_cast<uint8_t>(c.g), static_cast<uint8_t>(c.b)); };
            fog_ = pack(fog);
            skyTop_ = pack(top);
            const float dk = depth > 25.0f ? 1.0f : depth * 0.04f;
            tintBottom_ = pack(scale(deep, 0.62f));
            tintA0_ = static_cast<uint8_t>(26.0f + 36.0f * dk);
            tintA1_ = static_cast<uint8_t>(72.0f + 60.0f * dk);
        }
    }

    Water::~Water()
    {
        memFree(waterFog_);
        for (TriCache &c : tris_)
        {
            memFree(c.tri);
            memFree(c.verts);
        }
    }

    Water::TriCache *Water::cacheFor(const MeshInstance *instance) noexcept
    {
        TriCache *spare = nullptr;
        for (TriCache &c : tris_)
        {
            if (c.inst == instance)
                return &c;
            if (!c.inst)
                spare = spare ? spare : &c;
        }
        if (!spare)
        {
            spare = &tris_[0];
            for (TriCache &c : tris_)
                spare = c.frame < spare->frame ? &c : spare;
        }
        if (!spare->tri)
            spare->tri = static_cast<Rasterizer::WaterTri *>(memAlloc(sizeof(Rasterizer::WaterTri) * kTris, 4));
        if (!spare->tri)
            return nullptr;
        spare->inst = instance;
        spare->frame = ~0u;
        spare->vertFrame = ~0u;
        spare->n = 0;
        spare->live = false;
        spare->complete = false;
        return spare;
    }

    void Renderer::drawWater(MeshInstance *instance, int detail)
    {
        if (!instance || !instance->isVisible())
            return;
        Water::TriCache *tc = water_.cacheFor(instance);
        if (!tc)
            return;
        const bool first = tc->frame != water_.frame_;
        if (first)
        {
            tc->frame = water_.frame_;
            tc->n = 0;
            tc->live = false;
            tc->complete = true;
        }
        else if (!tc->live)
            return;

        Mesh *mesh = instance->mesh();
        const AffineMatrix &xf = instance->transform();
        const Vector3 &center = instance->center();
        const float level = center.y;
        const Vector3 &eye = camera_.eye;
        const float nearW = camera_.zNear;
        const ScreenProjector &P = projector_;
        const bool above = eye.y > level;
        const float viewW = static_cast<float>(viewport_.width);
        Vector3 *worldVerts = nullptr;
        Vector3 *screenVerts = nullptr;
        int8_t two = 0;

        const auto setup = [&]() -> bool {
            if (!mesh || mesh->numFaces() == 0)
                return false;
            const uint32_t vertexCount = mesh->numVertices();
            if (vertexCount == 0 || vertexCount > 0xFFFFu)
                return false;
            if (first)
            {
                const AABB &box = mesh->box();
                const Vector3 he = (box.max - box.min) * 0.5f;
                const Vector3 bc = xf.transformPoint((box.min + box.max) * 0.5f);
                const float *m = xf.m;
                const float hx = fabsf(m[0]) * he.x + fabsf(m[3]) * he.y + fabsf(m[6]) * he.z;
                const float hz = fabsf(m[2]) * he.x + fabsf(m[5]) * he.y + fabsf(m[8]) * he.z;
                water_.note(instance, static_cast<uint16_t>(mesh->numFaces()), level, bc.x - hx, bc.x + hx, bc.z - hz,
                            bc.z + hz);
                if (!frustum_.testSphere(center, instance->radius()))
                    return false;
            }
            if (tc->capacity < vertexCount)
            {
                memFree(tc->verts);
                tc->verts = static_cast<Vector3 *>(memAlloc(sizeof(Vector3) * 2u * vertexCount, 4));
                tc->capacity = tc->verts ? static_cast<uint16_t>(vertexCount) : 0;
                tc->vertFrame = ~0u;
                if (!tc->verts)
                    return false;
            }
            worldVerts = tc->verts;
            screenVerts = tc->verts + tc->capacity;
            if (tc->vertFrame != water_.frame_)
            {
                tc->vertFrame = water_.frame_;
                uint32_t vi = 0;
                mesh->forEachPosition([&](const Vector3 &local) {
                    const Vector3 world = xf.transformPoint(local);
                    worldVerts[vi] = world;
                    screenVerts[vi] = projector_.project(world);
                    ++vi; });
            }

            Water::Body *body = water_.find(instance);
            two = body ? body->twoSided : 0;
            if (two < 0)
            {
                uint32_t up = 0, down = 0;
                mesh->forEachFace([&](uint32_t, uint32_t i0, uint32_t i1, uint32_t i2, uint32_t, uint32_t, uint32_t) {
                    const Vector3 &a = worldVerts[i0];
                    const Vector3 &b = worldVerts[i1];
                    const Vector3 &c = worldVerts[i2];
                    const float ny = (b.z - a.z) * (c.x - a.x) - (b.x - a.x) * (c.z - a.z);
                    (ny > 0.0f ? up : down) += 1; });
                two = (up && down) ? 1 : 0;
                body->twoSided = two;
            }
            return true;
        };

        const int16_t bandTop = g_bandOffsetY;
        const int16_t bandRows = g_bandHeight;
        const float bandTopF = static_cast<float>(bandTop);
        const float bandBottomF = static_cast<float>(bandTop + bandRows);

        const auto forTris = [&](bool bandOnly, auto &&emit) {
            mesh->forEachFace([&](uint32_t, uint32_t i0, uint32_t i1, uint32_t i2, uint32_t, uint32_t, uint32_t) {
                const Vector3 &w0 = worldVerts[i0];
                const Vector3 &w1 = worldVerts[i1];
                const Vector3 &w2 = worldVerts[i2];
                if (two)
                {
                    const float ny = (w1.z - w0.z) * (w2.x - w0.x) - (w1.x - w0.x) * (w2.z - w0.z);
                    if ((ny > 0.0f) != above)
                        return;
                }
                const float d0 = P.wx * w0.x + P.wy * w0.y + P.wz * w0.z + P.wtx;
                const float d1 = P.wx * w1.x + P.wy * w1.y + P.wz * w1.z + P.wtx;
                const float d2 = P.wx * w2.x + P.wy * w2.y + P.wz * w2.z + P.wtx;
                const int inFront = (d0 >= nearW) + (d1 >= nearW) + (d2 >= nearW);
                if (inFront == 0)
                    return;
                if (inFront == 3)
                {
                    const Vector3 &s0 = screenVerts[i0];
                    const Vector3 &s1 = screenVerts[i1];
                    const Vector3 &s2 = screenVerts[i2];
                    const float lowY = s0.y < s1.y ? (s0.y < s2.y ? s0.y : s2.y) : (s1.y < s2.y ? s1.y : s2.y);
                    const float highY = s0.y > s1.y ? (s0.y > s2.y ? s0.y : s2.y) : (s1.y > s2.y ? s1.y : s2.y);
                    if (bandOnly ? (highY < bandTopF || lowY >= bandBottomF) : (highY < 0.0f))
                        return;
                    const float lowX = s0.x < s1.x ? (s0.x < s2.x ? s0.x : s2.x) : (s1.x < s2.x ? s1.x : s2.x);
                    const float highX = s0.x > s1.x ? (s0.x > s2.x ? s0.x : s2.x) : (s1.x > s2.x ? s1.x : s2.x);
                    if (highX < 0.0f || lowX >= viewW)
                        return;
                    emit(s0, s1, s2);
                    return;
                }
                const Vector3 *wp[3] = {&w0, &w1, &w2};
                const float dd[3] = {d0, d1, d2};
                Vector3 poly[4];
                int n = 0;
                for (int k = 0; k < 3; ++k)
                {
                    const int j = (k + 1) % 3;
                    if (dd[k] >= nearW)
                        poly[n++] = P.project(*wp[k]);
                    if ((dd[k] >= nearW) != (dd[j] >= nearW))
                    {
                        const float t = (nearW - dd[k]) / (dd[j] - dd[k]);
                        poly[n++] = P.project(Vector3(wp[k]->x + (wp[j]->x - wp[k]->x) * t,
                                                      wp[k]->y + (wp[j]->y - wp[k]->y) * t,
                                                      wp[k]->z + (wp[j]->z - wp[k]->z) * t));
                    }
                }
                if (n >= 3)
                    emit(poly[0], poly[1], poly[2]);
                if (n == 4)
                    emit(poly[0], poly[2], poly[3]); });
        };

        if (first)
        {
            if (!setup())
                return;
            tc->live = true;
            forTris(false, [&](const Vector3 &a, const Vector3 &b, const Vector3 &c) { Rasterizer::prepareWater(a, b, c, [&](const Rasterizer::WaterTri &t) {
                        if (tc->n < Water::kTris)
                            tc->tri[tc->n++] = t;
                        else
                            tc->complete = false; }); });
        }

        float rowLow = bandBottomF, rowHigh = bandTopF;
        if (tc->complete)
        {
            for (int i = 0; i < tc->n; ++i)
            {
                const Rasterizer::WaterTri &t = tc->tri[i];
                if (t.cy < bandTopF || t.ay >= bandBottomF)
                    continue;
                rowLow = t.ay < rowLow ? t.ay : rowLow;
                rowHigh = t.cy > rowHigh ? t.cy : rowHigh;
            }
        }
        else
        {
            if (!first && !setup())
                return;
            forTris(true, [&](const Vector3 &a, const Vector3 &b, const Vector3 &c) {
                const float lo = a.y < b.y ? (a.y < c.y ? a.y : c.y) : (b.y < c.y ? b.y : c.y);
                const float hi = a.y > b.y ? (a.y > c.y ? a.y : c.y) : (b.y > c.y ? b.y : c.y);
                rowLow = lo < rowLow ? lo : rowLow;
                rowHigh = hi > rowHigh ? hi : rowHigh; });
        }
        if (rowHigh < rowLow)
            return;
        int firstRow = static_cast<int>(rowLow) - 1;
        int lastRow = static_cast<int>(rowHigh) + 1;
        firstRow = firstRow < bandTop ? bandTop : firstRow;
        lastRow = lastRow >= bandTop + bandRows ? bandTop + bandRows - 1 : lastRow;
        if (firstRow > lastRow)
            return;

        zBuffer_.markShadowEntries();
        Water::Shade shade;
        water_.shade(*this, level, detail < 0 ? 0 : (detail > 2 ? 2 : detail), shade);

        const int chunks = (lastRow - firstRow + Water::kChunkRows) / Water::kChunkRows;
        std::atomic<int> nextChunk{0};
        const DisplayConfig &cfg = frameBuffer_.getConfig();
        const bool cached = tc->complete;
        auto work = [&](int) {
            alignas(16) Simd::WaterRow rows[Water::kChunkRows];
            for (;;)
            {
                const int c = nextChunk.fetch_add(1, std::memory_order_relaxed);
                if (c >= chunks)
                    break;
                const int top = firstRow + c * Water::kChunkRows;
                const int bottom = top + Water::kChunkRows - 1 < lastRow ? top + Water::kChunkRows - 1 : lastRow;
                water_.buildRows(shade, top, bottom, rows);
                const Rasterizer::WaterTarget tg{frameBuffer_.getBuffer(), zBuffer_.data(),
                                                 static_cast<int32_t>(cfg.width),
                                                 static_cast<int16_t>(top - bandTop),
                                                 static_cast<int16_t>(bottom - bandTop), 0,
                                                 static_cast<int16_t>(cfg.width), rows};
                if (cached)
                {
                    const float topF = static_cast<float>(top), bottomF = static_cast<float>(bottom + 1);
                    for (int i = 0; i < tc->n; ++i)
                    {
                        const Rasterizer::WaterTri &t = tc->tri[i];
                        if (t.cy < topF || t.ay > bottomF)
                            continue;
                        Rasterizer::fillWaterTri(tg, t, bandTopF);
                    }
                }
                else
                {
                    forTris(true, [&](const Vector3 &a, const Vector3 &b, const Vector3 &c3) { Rasterizer::prepareWater(a, b, c3, [&](const Rasterizer::WaterTri &t) { Rasterizer::fillWaterTri(tg, t, bandTopF); }); });
                }
                water_.drawRipples(shade, top, bottom, rows);
            }
        };
        using Work = decltype(work);
        if (chunks > 1)
            detail::JobSystem::runTwo([](void *user, int part) { (*static_cast<Work *>(user))(part); },
                                      &work);
        else
        {
            work(0);
        }
    }
}
