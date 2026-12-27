#include "Physics/Debris/Debris.hpp"

#include "Physics/Shared.hpp"
#include "Geometry/Builder.hpp"

namespace pip3D
{
    namespace
    {
        enum : uint8_t
        {
            kShard,
            kPlank,
            kChunk,
            kShapes
        };

        void face(MeshBuilder &mb, const Vector3 *v, const uint16_t *id, int a, int b, int c)
        {
            const Vector3 n = (v[b] - v[a]).cross(v[c] - v[a]);
            const Vector3 mid = (v[a] + v[b] + v[c]) * (1.0f / 3.0f);
            if (n.dot(mid) >= 0.0f)
                mb.triangle(id[a], id[b], id[c]);
            else
                mb.triangle(id[a], id[c], id[b]);
        }

        Mesh *build(int kind)
        {
            MeshBuilder mb(false, false);
            Vector3 v[8];
            uint16_t id[8];
            int n = 0;
            if (kind == kShard)
            {
                const float x[3] = {-1.0f / 3.0f, 2.0f / 3.0f, -1.0f / 3.0f}, y[3] = {-1.0f / 3.0f, -1.0f / 3.0f, 2.0f / 3.0f};
                for (int k = 0; k < 6; ++k)
                    v[n++] = Vector3(x[k % 3], y[k % 3], k < 3 ? -0.5f : 0.5f);
            }
            else
            {
                static const float pull[8] = {1.0f, 0.78f, 0.9f, 0.7f, 0.82f, 1.0f, 0.74f, 0.92f};
                for (int k = 0; k < 8; ++k)
                {
                    const Vector3 c((k & 1) ? 0.5f : -0.5f, (k & 2) ? 0.5f : -0.5f, (k & 4) ? 0.5f : -0.5f);
                    v[n++] = kind == kChunk ? c * pull[k] : c;
                }
            }
            for (int k = 0; k < n; ++k)
                id[k] = mb.vertex(v[k].x, v[k].y, v[k].z);
            if (kind == kShard)
            {
                static const uint8_t tri[8][3] = {{0, 1, 2}, {3, 4, 5}, {0, 1, 4}, {0, 4, 3}, {1, 2, 5}, {1, 5, 4}, {2, 0, 3}, {2, 3, 5}};
                for (const auto &t : tri)
                    face(mb, v, id, t[0], t[1], t[2]);
            }
            else
            {
                static const uint8_t quad[6][4] = {{0, 1, 3, 2}, {4, 5, 7, 6}, {0, 1, 5, 4}, {2, 3, 7, 6}, {0, 2, 6, 4}, {1, 3, 7, 5}};
                for (const auto &q : quad)
                {
                    face(mb, v, id, q[0], q[1], q[2]);
                    face(mb, v, id, q[0], q[2], q[3]);
                }
            }
            return mb.finish(1.0f);
        }

        Quaternion basis(const Vector3 &x, const Vector3 &y)
        {
            const Vector3 z = x.cross(y);
            AffineMatrix m;
            m.m[0] = x.x, m.m[1] = x.y, m.m[2] = x.z;
            m.m[3] = y.x, m.m[4] = y.y, m.m[5] = y.z;
            m.m[6] = z.x, m.m[7] = z.y, m.m[8] = z.z;
            Quaternion q = fromMatrix(m);
            q.normalize();
            return q;
        }
    }

    Mesh *Debris::shape(int i)
    {
        static Mesh *meshes[kShapes] = {};
        if (i < 0 || i >= kShapes)
            return nullptr;
        if (!meshes[i])
            meshes[i] = build(i);
        return meshes[i];
    }

    Debris::Debris(int capacity)
    {
        capacity = capacity < 1 ? 1 : (capacity > 1024 ? 1024 : capacity);
        pieces_ = static_cast<Piece *>(memAlloc(sizeof(Piece) * capacity, 4));
        cap_ = pieces_ ? static_cast<uint16_t>(capacity) : 0;
        for (int i = 0; i < kShapes; ++i)
            shape(i);
    }

    Debris::~Debris()
    {
        memFree(pieces_);
        memFree(targets_);
    }

    bool Debris::copy(int i, Copy &out) const
    {
        const Piece &p = pieces_[i];
        const float k = p.life < kFade ? p.life * (1.0f / kFade) : 1.0f;
        out.mesh = shape(p.shape);
        out.position = p.p;
        out.rotation = p.q;
        out.scale = p.size * k;
        out.color = p.color;
        return true;
    }

    float Debris::rnd()
    {
        seed_ = seed_ * 1664525u + 1013904223u;
        return static_cast<float>(seed_ >> 8) * (1.0f / 16777216.0f);
    }

    bool Debris::add(Body *body, Material material, const Color &color, float speed)
    {
        if (!body)
            return false;
        if (targetCount_ == targetCap_)
        {
            const int cap = targetCap_ ? targetCap_ * 2 : 4;
            if (cap > 255 || !detail::regrow(targets_, targetCount_, cap))
                return false;
            targetCap_ = static_cast<uint8_t>(cap);
        }
        targets_[targetCount_++] = {body, speed, color, material, false, Vector3(), Vector3()};
        return true;
    }

    void Debris::hit(const Hit &h)
    {
        for (int i = 0; i < targetCount_; ++i)
        {
            Target &t = targets_[i];
            if (t.broken || (h.a != t.body && h.b != t.body) || h.speed < t.speed)
                continue;
            t.broken = true;
            t.at = h.point;
            t.push = (h.b == t.body ? h.normal : -h.normal) * (h.speed * 0.5f);
        }
    }

    Debris::Piece &Debris::spawn()
    {
        if (count_ < cap_)
            return pieces_[count_++];
        int old = 0;
        for (int i = 1; i < count_; ++i)
            if (pieces_[i].life < pieces_[old].life)
                old = i;
        return pieces_[old];
    }

    void Debris::piece(int shape, const Vector3 &pos, const Quaternion &q, const Vector3 &size, const Color &color, const Vector3 &v,
                       float life)
    {
        if (!cap_)
            return;
        Piece &p = spawn();
        p.p = pos;
        p.v = v;
        p.q = q;
        p.size = size;
        p.color = color;
        p.shape = static_cast<uint8_t>(shape);
        p.rest = 0;
        p.life = life * (0.8f + 0.4f * rnd());
        const float spin = shape == kShard ? 9.0f : 5.0f;
        p.w = Vector3(rnd() - 0.5f, rnd() - 0.5f, rnd() - 0.5f) * (2.0f * spin);
    }

    void Debris::shatter(Body *body, const Vector3 &at, const Vector3 &push)
    {
        if (!body)
            return;
        Color color = WHITE;
        Material material = Material::Stone;
        for (int i = 0; i < targetCount_; ++i)
            if (targets_[i].body == body)
            {
                color = targets_[i].color;
                material = targets_[i].material;
                targets_[i--] = targets_[--targetCount_];
            }
        Vector3 c;
        Quaternion q;
        body->pose(c, q);
        const Vector3 size = body->size();
        if (body->world())
            body->world()->remove(body);
        body->bind(static_cast<Mesh *>(nullptr));
        burst(c, size, q, material, color, at, push);
    }

    void Debris::burst(const Vector3 &center, const Vector3 &size, const Quaternion &rotation, Material material, const Color &color,
                       const Vector3 &at, const Vector3 &push)
    {
        const Vector3 ax[3] = {rotation.rotate(Vector3(1.0f, 0.0f, 0.0f)), rotation.rotate(Vector3(0.0f, 1.0f, 0.0f)),
                               rotation.rotate(Vector3(0.0f, 0.0f, 1.0f))};
        const float s[3] = {size.x, size.y, size.z};
        const float strength = push.length();
        const auto fly = [&](const Vector3 &pos) {
            Vector3 d = pos - at;
            const float l = d.length();
            d = l > 1e-4f ? d * (1.0f / l) : Vector3(0.0f, 1.0f, 0.0f);
            return push * 0.6f + d * ((strength * 0.4f + 1.0f) * (0.6f + 0.6f * rnd())) + Vector3(0.0f, 1.5f * rnd(), 0.0f);
        };

        if (material == Material::Glass)
        {
            int thin = 0;
            for (int k = 1; k < 3; ++k)
                if (s[k] < s[thin])
                    thin = k;
            const int u = (thin + 1) % 3, v = (thin + 2) % 3;
            const int nu = s[u] > 0.75f ? 4 : (s[u] > 0.4f ? 3 : 2), nv = s[v] > 0.75f ? 4 : (s[v] > 0.4f ? 3 : 2);
            const float du = s[u] / nu, dv = s[v] / nv;
            const Quaternion q0 = basis(ax[u], ax[v]);
            const Quaternion q1 = q0 * Quaternion(0.0f, 0.0f, 1.0f, 0.0f);
            for (int i = 0; i < nu; ++i)
                for (int j = 0; j < nv; ++j)
                {
                    const Vector3 cell = center + ax[u] * ((i + 0.5f) * du - s[u] * 0.5f) + ax[v] * ((j + 0.5f) * dv - s[v] * 0.5f);
                    const Vector3 off = ax[u] * (du / 6.0f) + ax[v] * (dv / 6.0f);
                    const Vector3 sz(du, dv, s[thin]);
                    piece(kShard, cell - off, q0, sz, color, fly(cell - off), 3.5f);
                    piece(kShard, cell + off, q1, sz, color, fly(cell + off), 3.5f);
                }
            return;
        }

        if (material == Material::Wood)
        {
            int big = 0;
            for (int k = 1; k < 3; ++k)
                if (s[k] > s[big])
                    big = k;
            for (int i = 0; i < 12; ++i)
            {
                const int a = (i & 1) ? big : (big + 1 + (i >> 2) % 2) % 3;
                const int b = (a + 1) % 3;
                const bool splinter = i >= 8;
                const float len = s[a] * (splinter ? 0.25f + 0.2f * rnd() : 0.6f + 0.4f * rnd());
                const Vector3 sz(len, 0.03f + 0.03f * rnd(), (splinter ? 0.04f : 0.1f) + 0.06f * rnd());
                const Vector3 pos = center + ax[0] * ((rnd() - 0.5f) * s[0] * 0.7f) + ax[1] * ((rnd() - 0.5f) * s[1] * 0.7f) +
                                    ax[2] * ((rnd() - 0.5f) * s[2] * 0.7f);
                piece(kPlank, pos, basis(ax[a], ax[b]), sz, color, fly(pos), 6.0f);
            }
            return;
        }

        for (int i = 0; i < 12; ++i)
        {
            const bool small = i >= 8;
            const float k = small ? 0.25f : 0.5f;
            const Vector3 cell = small ? Vector3((rnd() - 0.5f) * s[0], (rnd() - 0.5f) * s[1], (rnd() - 0.5f) * s[2]) * 0.6f
                                       : Vector3(((i & 1) ? 0.25f : -0.25f) * s[0], ((i & 2) ? 0.25f : -0.25f) * s[1], ((i & 4) ? 0.25f : -0.25f) * s[2]);
            const Vector3 pos = center + ax[0] * cell.x + ax[1] * cell.y + ax[2] * cell.z;
            const Vector3 sz(s[0] * k * (0.8f + 0.3f * rnd()), s[1] * k * (0.8f + 0.3f * rnd()), s[2] * k * (0.8f + 0.3f * rnd()));
            piece(kChunk, pos, rotation, sz, color, fly(pos), 6.0f);
        }
    }

    void Debris::update(float dt)
    {
        if (dt <= 0.0f)
            return;
        for (int i = 0; i < targetCount_; ++i)
            if (targets_[i].broken)
            {
                const Target t = targets_[i];
                shatter(t.body, t.at, t.push);
                --i;
            }

        const float drag = 1.0f - 0.3f * dt;
        for (int i = 0; i < count_; ++i)
        {
            Piece &p = pieces_[i];
            p.life -= dt;
            if (p.life <= 0.0f)
            {
                p = pieces_[--count_];
                --i;
                continue;
            }
            if (p.rest)
                continue;
            p.v.y -= 9.81f * dt;
            p.v *= drag;
            const Vector3 step = p.v * dt;
            const float len = step.length();
            const float r = 0.5f * (p.size.x < p.size.y ? (p.size.x < p.size.z ? p.size.x : p.size.z) : (p.size.y < p.size.z ? p.size.y : p.size.z));
            RaycastHit h;
            bool hit = false;
            if (len > 1e-5f)
            {
                Vector3 d = step * (1.0f / len);
                d.x = d.x == 0.0f ? 1e-5f : d.x;
                d.y = d.y == 0.0f ? 1e-5f : d.y;
                d.z = d.z == 0.0f ? 1e-5f : d.z;
                if (world_)
                    hit = world_->raycast(Ray(p.p, d), h, len + r) && h.hit;
                else if (p.p.y + step.y < r)
                {
                    hit = true;
                    h.normal = Vector3(0.0f, 1.0f, 0.0f);
                    h.point = Vector3(p.p.x, 0.0f, p.p.z);
                }
            }
            if (hit)
            {
                const Vector3 &n = h.normal;
                const float vn = p.v.dot(n);
                Vector3 vt = p.v - n * vn;
                p.v = vt * 0.6f - n * (vn * 0.3f);
                p.w *= 0.5f;
                p.p = h.point + n * r;
                if (n.y > 0.6f && p.v.lengthSquared() < 0.36f)
                {
                    p.rest = 1;
                    p.v = Vector3();
                }
                continue;
            }
            p.p += step;
            const Vector3 a = p.w * (0.5f * dt);
            const Quaternion &q = p.q;
            p.q = Quaternion(q.x + a.x * q.w + a.y * q.z - a.z * q.y, q.y + a.y * q.w + a.z * q.x - a.x * q.z,
                             q.z + a.z * q.w + a.x * q.y - a.y * q.x, q.w - a.x * q.x - a.y * q.y - a.z * q.z);
            p.q.normalize();
        }
    }
}
