#include <algorithm>
#include <cmath>

#include "Core/Display.hpp"
#include "Rendering/Effects/FX/Glow/Shared.hpp"

#include "Rendering/Renderer.hpp"
#include "Rendering/Mesh/Instance.hpp"

namespace pip3D
{
    using namespace detail::glow;
    Shape detail::glow::shapeOf(MeshInstance &inst, const Mesh &mesh) noexcept
    {
        const AABB &box = mesh.box();
        const Vector3 half = (box.max - box.min) * 0.5f;
        const AffineMatrix &w = inst.transform();
        const Vector3 axis[3] = {Vector3(w.m[0], w.m[1], w.m[2]) * half.x, Vector3(w.m[3], w.m[4], w.m[5]) * half.y,
                                 Vector3(w.m[6], w.m[7], w.m[8]) * half.z};
        const float len[3] = {axis[0].length(), axis[1].length(), axis[2].length()};
        int a = 0, b = 1, c = 2;
        if (len[b] > len[a])
            std::swap(a, b);
        if (len[c] > len[a])
            std::swap(a, c);
        if (len[c] > len[b])
            std::swap(b, c);
        Shape sh;
        sh.a = len[a];
        sh.b = len[b];
        sh.c = len[c];
        sh.flat = false;
        if (len[c] < 0.4f * len[b])
        {
            sh.normal = axis[a].cross(axis[b]);
            const float n2 = sh.normal.lengthSquared();
            if (n2 > 1e-12f)
            {
                sh.normal = sh.normal * fastInvSqrt(n2);
                sh.flat = true;
            }
        }
        return sh;
    }

    Colour detail::glow::textureMean(const Texture &t) noexcept
    {
        const int su = t.shiftU, sv = t.vShift();
        int level = t.mipData ? t.mipCount : 0;
        const uint16_t *p = t.data;
        if (level > 0)
        {
            uint32_t offset = 0;
            for (int k = 1; k < level; ++k)
                offset += (1u << (su > k ? su - k : 0)) * (1u << (sv > k ? sv - k : 0));
            p = t.mipData + offset;
        }
        const int lu = su > level ? su - level : 0, lv = sv > level ? sv - level : 0;
        const uint32_t w = 1u << lu, h = 1u << lv;
        Colour sum = {0.0f, 0.0f, 0.0f};
        for (uint32_t j = 0; j < 4; ++j)
            for (uint32_t i = 0; i < 4; ++i)
            {
                const uint32_t tu = (w * (2 * i + 1)) >> 3, tv = (h * (2 * j + 1)) >> 3;
                const Colour c = unpack(p[t.tiled ? tiledTexel(tu, tv, static_cast<uint32_t>(lu)) : (tv << lu) + tu]);
                sum.r += c.r;
                sum.g += c.g;
                sum.b += c.b;
            }
        return {sum.r * (1.0f / 16.0f), sum.g * (1.0f / 16.0f), sum.b * (1.0f / 16.0f)};
    }

    bool Glow::lampOf(Renderer &r, MeshInstance &inst, Lamp &lamp, float &score) const
    {
        const Mesh *mesh = inst.mesh();
        const float strength = inst.emissiveIntensity() * lampStrength_;
        if (strength <= 0.03f || detail::MeshAccess::numChunks(*mesh) == 0)
            return false;

        const Shape sh = shapeOf(inst, *mesh);
        const float size = sqrtf(sh.a * sh.b);
        float range = 3.5f * size * lampRange_;
        if (range < 0.5f)
            return false;

        const Colour tint = unpack(inst.emissiveColor().rgb565);
        Colour c = tint;
        const Texture *tex = detail::MeshAccess::isTextured(*mesh) && mesh->hasUV() ? mesh->getTexture() : nullptr;
        if (tex && tex->data)
        {
            const Colour m = textureMean(*tex);
            c = {m.r * tint.r * (1.0f / 255.0f), m.g * tint.g * (1.0f / 255.0f), m.b * tint.b * (1.0f / 255.0f)};
        }
        lamp.color = rgb(byteOf(c.r), byteOf(c.g), byteOf(c.b));
        lamp.intensity = 0.45f * minf(strength, 1.5f);

        const Vector3 center = inst.center();
        const Vector3 toEye = r.cullView_.pos - center;
        if (sh.flat)
        {
            Vector3 normal = sh.normal;
            if (normal.dot(toEye) < 0.0f)
                normal = normal * -1.0f;
            lamp.direction = normal;
            lamp.position = center - normal * (0.3f * size);
            lamp.angle = 78.0f;
            lamp.soft = 0.8f;
            range += 0.3f * size;
        }
        else
        {
            lamp.position = center;
            lamp.angle = 0.0f;
        }
        lamp.range = range;
        score = lamp.intensity * range * range / (toEye.lengthSquared() + range * range);
        return true;
    }

    void Glow::collectLamps(Renderer &r)
    {
        if (lampFrame_ == g_frameStamp)
            return;
        lampFrame_ = g_frameStamp;
        lampCount_ = 0;
        if (!lampsOn_ || lampStrength_ <= 0.0f)
            return;

        float scores[kMaxLamps];
        for (MeshInstance *inst : r.opaqueQueue_)
        {
            if (!inst->isEmissive() || !detail::InstanceAccess::lamp(*inst))
                continue;
            Lamp lamp;
            float score;
            if (!lampOf(r, *inst, lamp, score))
                continue;
            int at = lampCount_;
            if (lampCount_ < maxLamps_)
                ++lampCount_;
            else if (lampCount_ > 0 && score > scores[lampCount_ - 1])
                at = lampCount_ - 1;
            else
                continue;
            for (; at > 0 && scores[at - 1] < score; --at)
            {
                lamps_[at] = lamps_[at - 1];
                scores[at] = scores[at - 1];
            }
            lamps_[at] = lamp;
            scores[at] = score;
        }
    }
}
