#include "Physics/Shared.hpp"
#include "Physics/Collision/StaticBoxes.hpp"
#include "Core/Mem.hpp"
#include "Rendering/Mesh/Instance.hpp"

namespace pip3D
{
    using namespace detail;
    namespace
    {
        constexpr int kIterations = 8;
        constexpr int kCandidates = 16;
        constexpr float kHeavy = 0.05f;

        Quaternion fromTo(const Vector3 &a, const Vector3 &b)
        {
            const float d = a.dot(b);
            if (d < -0.9999f)
            {
                Vector3 ax = fabsf(a.x) < 0.9f ? a.cross(Vector3(1.0f, 0.0f, 0.0f)) : a.cross(Vector3(0.0f, 1.0f, 0.0f));
                ax.normalize();
                return Quaternion(ax.x, ax.y, ax.z, 0.0f);
            }
            const Vector3 c = a.cross(b);
            Quaternion q(c.x, c.y, c.z, 1.0f + d);
            q.normalize();
            return q;
        }
    }

    Rope::Rope(const Vector3 &from, const Vector3 &to, int segments, float thickness)
    {
        const Vector3 path[2] = {from, to};
        init(path, 2, segments, thickness);
    }

    Rope::Rope(const Vector3 *path, int points, int segments, float thickness) { init(path, points, segments, thickness); }
    void Rope::init(const Vector3 *path, int points, int segments, float thickness)
    {
        segments = segments < 1 ? 1 : (segments > 254 ? 254 : segments);
        if (!path || points < 2)
            return;
        const int n = segments + 1;
        uint8_t *mem = static_cast<uint8_t *>(memAlloc((sizeof(Vector3) * 2 + sizeof(float)) * n, 4));
        if (!mem)
            return;
        x_ = reinterpret_cast<Vector3 *>(mem);
        p_ = x_ + n;
        w_ = reinterpret_cast<float *>(p_ + n);
        n_ = n;
        float len = 0.0f;
        for (int i = 0; i + 1 < points; ++i)
            len += (path[i + 1] - path[i]).length();
        seg_ = len / segments;
        seg_ = seg_ > 1e-4f ? seg_ : 1e-4f;
        len0_ = seg_;
        radius_ = thickness * 0.5f;
        int leg = 0;
        float start = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float d = seg_ * i;
            float legLen = (path[leg + 1] - path[leg]).length();
            while (leg < points - 2 && d > start + legLen)
            {
                start += legLen;
                ++leg;
                legLen = (path[leg + 1] - path[leg]).length();
            }
            const float t = legLen > 1e-6f ? (d - start) / legLen : 0.0f;
            x_[i] = p_[i] = path[leg] + (path[leg + 1] - path[leg]) * (t > 1.0f ? 1.0f : t);
            w_[i] = nodeW_;
        }
        setMass(0.1f * len);
    }

    Rope::~Rope()
    {
        if (world_)
            world_->remove(this);
        memFree(x_);
        memFree(pins_);
        memFree(look_);
    }

    void Rope::setMass(float kg)
    {
        nodeW_ = kg > 1e-6f ? static_cast<float>(n_) / kg : 1e6f;
        for (int i = 0; i < n_; ++i)
            if (w_[i] > 0.0f)
                w_[i] = nodeW_;
    }

    int Rope::pinAt(int node) const
    {
        for (int k = 0; k < pinCount_; ++k)
            if (pins_[k].node == node)
                return k;
        return -1;
    }

    void Rope::attach(int node, Body *body)
    {
        PIP3D_PHYS_SYNC();
        wake();
        node += first_;
        if (node < first_ || node >= n_)
            return;
        int k = pinAt(node);
        if (k < 0)
        {
            if (pinCount_ == pinCap_)
            {
                const int cap = pinCap_ ? pinCap_ * 2 : 2;
                Pin *n = static_cast<Pin *>(memAlloc(sizeof(Pin) * cap, 4));
                if (!n || cap > 255)
                {
                    memFree(n);
                    return;
                }
                for (int i = 0; i < pinCount_; ++i)
                    n[i] = pins_[i];
                memFree(pins_);
                pins_ = n;
                pinCap_ = static_cast<uint8_t>(cap);
            }
            k = pinCount_++;
        }
        pins_[k].node = static_cast<int16_t>(node);
        pins_[k].body = body;
        pins_[k].local = body ? body->q_.conjugate().rotate(x_[node] - body->c_) : x_[node];
        if (body)
            body->touch();
    }

    void Rope::detach(int node)
    {
        PIP3D_PHYS_SYNC();
        wake();
        const int k = pinAt(node + first_);
        if (k < 0)
            return;
        pins_[k] = pins_[--pinCount_];
    }

    void Rope::move(int node, const Vector3 &p)
    {
        PIP3D_PHYS_SYNC();
        wake();
        node += first_;
        if (node < first_ || node >= n_)
            return;
        const int k = pinAt(node);
        if (k >= 0 && !pins_[k].body)
            pins_[k].local = p;
        else if (k < 0)
            x_[node] = p_[node] = p;
    }

    Vector3 Rope::point(int i) const
    {
        PIP3D_PHYS_SYNC();
        i += first_;
        i = i < first_ ? first_ : (i >= n_ ? n_ - 1 : i);
        return x_[i];
    }

    Quaternion Rope::frame(int i) const
    {
        PIP3D_PHYS_SYNC();
        i += first_;
        i = i < first_ ? first_ : (i >= n_ - 1 ? n_ - 2 : i);
        Vector3 d = x_[i + 1] - x_[i];
        d.normalize();
        return fromTo(Vector3(0.0f, 1.0f, 0.0f), d);
    }

    float Rope::length() const { return len0_ + seg_ * static_cast<float>(n_ - first_ - 2); }
    void Rope::setLength(float meters) { reel(meters - length()); }

    void Rope::reel(float m)
    {
        PIP3D_PHYS_SYNC();
        wake();
        len0_ += m;
        while (len0_ > seg_ * 1.5f && first_ > 0)
        {
            --first_;
            x_[first_] = p_[first_] = x_[first_ + 1];
            w_[first_] = nodeW_;
            for (int k = 0; k < pinCount_; ++k)
                if (pins_[k].node == first_ + 1)
                    pins_[k].node = static_cast<int16_t>(first_);
            len0_ -= seg_;
        }
        while (len0_ < seg_ * 0.5f && n_ - first_ > 2)
        {
            ++first_;
            for (int k = 0; k < pinCount_; ++k)
                if (pins_[k].node == first_ - 1)
                {
                    pins_[k].node = static_cast<int16_t>(first_);
                    if (!pins_[k].body)
                        x_[first_] = p_[first_] = pins_[k].local;
                }
            len0_ += seg_;
        }
        if (first_ == 0 && len0_ > seg_)
            len0_ = seg_;
        len0_ = len0_ < 0.01f ? 0.01f : len0_;
    }

    void Rope::bind(Mesh *mesh, int count, const Color &color, bool chain)
    {
        PIP3D_PHYS_SYNC();
        count = mesh && count > 0 ? (count > 1024 ? 1024 : count) : 0;
        if (count != lookCount_)
        {
            memFree(look_);
            look_ = count ? static_cast<Look *>(memAlloc(sizeof(Look) * count, 4)) : nullptr;
            lookCount_ = static_cast<uint16_t>(look_ ? count : 0);
        }
        mesh_ = mesh;
        color_ = color;
        chain_ = chain;
        placed_ = false;
        place();
    }

    void Rope::place()
    {
        Look *look = look_;
        const int count = lookCount_;
        const bool chain = chain_;
        if (!look || count <= 0 || n_ - first_ < 2 || (asleep_ && placed_))
            return;
        placed_ = true;
        const float total = length();
        Quaternion frame = fromTo(Vector3(0.0f, 1.0f, 0.0f), [&] { Vector3 d = x_[first_ + 1] - x_[first_]; d.normalize(); return d; }());
        Vector3 prevDir = frame.rotate(Vector3(0.0f, 1.0f, 0.0f));
        int seg = first_;
        float segStart = 0.0f;
        for (int k = 0; k < count; ++k)
        {
            const float s = (static_cast<float>(k) + 0.5f) * total / static_cast<float>(count);
            while (seg < n_ - 2 && s > segStart + rest(seg))
            {
                segStart += rest(seg);
                ++seg;
            }
            Vector3 d = x_[seg + 1] - x_[seg];
            d.normalize();
            frame = fromTo(prevDir, d) * frame;
            frame.normalize();
            prevDir = d;
            const float t = (s - segStart) / rest(seg);
            const Vector3 pos = x_[seg] + (x_[seg + 1] - x_[seg]) * (t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t));
            Quaternion q = frame;
            if (chain && (k & 1))
                q = q * Quaternion(0.0f, 0.70710678f, 0.0f, 0.70710678f);
            look[k].position = pos;
            look[k].rotation = q;
        }
    }

    bool Phys::ropeAwake(PhysicsWorld &w, Rope &r)
    {
        if (r.n_ - r.first_ < 2)
            return false;
        if (!r.asleep_)
            return true;
        bool stir = false;
        for (int k = 0; k < r.pinCount_ && !stir; ++k)
            stir = r.pins_[k].body && moving(*r.pins_[k].body);
        for (int i = 0; i < w.sapCount_ && !stir; ++i)
        {
            const Body &b = *w.slots_[w.sap_[i]];
            const AABB &bb = b.box_;
            stir = moving(b) && !(b.flags_ & Body::kTrigger) && bb.min.x <= r.box_.max.x && bb.max.x >= r.box_.min.x && bb.min.y <= r.box_.max.y &&
                   bb.max.y >= r.box_.min.y && bb.min.z <= r.box_.max.z && bb.max.z >= r.box_.min.z;
        }
        if (stir)
            r.wake();
        return stir;
    }

    void Phys::stepRope(PhysicsWorld &w, Rope &r, float hs, bool last)
    {
        Vector3 *x = r.x_, *p = r.p_;
        float *wn = r.w_;
        const int f = r.first_, n = r.n_;
        const float rad = r.radius_;

        Vector3 mn = x[f], mx = x[f];
        for (int i = f + 1; i < n; ++i)
        {
            mn = Vector3(x[i].x < mn.x ? x[i].x : mn.x, x[i].y < mn.y ? x[i].y : mn.y, x[i].z < mn.z ? x[i].z : mn.z);
            mx = Vector3(x[i].x > mx.x ? x[i].x : mx.x, x[i].y > mx.y ? x[i].y : mx.y, x[i].z > mx.z ? x[i].z : mx.z);
        }
        const float grow = rad + r.seg_ + 0.05f;
        r.box_ = AABB(mn - Vector3(grow, grow, grow), mx + Vector3(grow, grow, grow));

        ShapeRef cand[kCandidates];
        AABB candBox[kCandidates];
        int nc = 0;
        for (int i = 0; i < w.sapCount_ && nc < kCandidates; ++i)
        {
            Body &b = *w.slots_[w.sap_[i]];
            if ((b.flags_ & Body::kTrigger) || !(r.mask_ & (1u << b.layer_)))
                continue;
            const AABB &bb = b.box_;
            if (bb.min.x > r.box_.max.x || bb.max.x < r.box_.min.x || bb.min.y > r.box_.max.y || bb.max.y < r.box_.min.y ||
                bb.min.z > r.box_.max.z || bb.max.z < r.box_.min.z)
                continue;
            bool pinned = false;
            for (int k = 0; k < r.pinCount_; ++k)
                pinned |= r.pins_[k].body == &b;
            if (pinned)
                continue;
            cand[nc].set(b);
            candBox[nc] = shapeBounds(cand[nc]);
            ++nc;
        }
        if (w.boxes_ && (r.mask_ & 1u))
            w.boxes_->query(r.box_, [&](int bi) {
                if (nc >= kCandidates)
                    return;
                const AABB bx = w.boxes_->box(bi);
                cand[nc].box((bx.min + bx.max) * 0.5f, (bx.max - bx.min) * 0.5f);
                candBox[nc++] = bx; });

        for (int i = f; i < n; ++i)
            wn[i] = r.nodeW_;

        for (int k = 0; k < r.pinCount_; ++k)
        {
            const Rope::Pin &pin = r.pins_[k];
            if (!pin.body || pin.body->type_ != BodyType::Dynamic || (pin.body->flags_ & Body::kAsleep))
                wn[pin.node] = 0.0f;
        }
        int anchor = -1;
        for (int k = 0; k < r.pinCount_ && anchor < 0; ++k)
            if (wn[r.pins_[k].node] == 0.0f && !(r.pins_[k].body && r.pins_[k].body->type_ == BodyType::Dynamic))
                anchor = r.pins_[k].node;
        const float seg = r.seg_, first = r.len0_ - r.seg_;
        const auto pathTo = [&](int i) {
            const int lo = i < anchor ? i : anchor;
            return static_cast<float>(i < anchor ? anchor - i : i - anchor) * seg + (lo == f && i != anchor ? first : 0.0f);
        };

        constexpr int kTrack = 16;
        Body *moved[kTrack];
        Vector3 c0[kTrack];
        Quaternion q0[kTrack];
        int nm = 0;
        for (int k = 0; k < r.pinCount_ && nm < kTrack; ++k)
        {
            Body *b = r.pins_[k].body;
            if (!b || wn[r.pins_[k].node] <= 0.0f)
                continue;
            bool seen = false;
            for (int m = 0; m < nm; ++m)
                seen |= moved[m] == b;
            if (seen)
                continue;
            moved[nm] = b;
            c0[nm] = b->c_;
            q0[nm++] = b->q_;
        }

        const Vector3 g = w.gravity_ * (hs * hs);
        const float keep = 1.0f / (1.0f + r.damping_ * hs * 10.0f);
        for (int i = f; i < n; ++i)
        {
            if (wn[i] <= 0.0f)
                continue;
            const Vector3 v = (x[i] - p[i]) * keep;
            p[i] = x[i];
            x[i] += v + g;
        }
        for (int k = 0; k < r.pinCount_; ++k)
        {
            const Rope::Pin &pin = r.pins_[k];
            if (wn[pin.node] > 0.0f)
                continue;
            p[pin.node] = x[pin.node];
            x[pin.node] = pin.body ? pin.body->c_ + pin.body->q_.rotate(pin.local) : pin.local;
        }
        float tension = 0.0f;
        for (int it = 0; it < kIterations; ++it)
        {
            const bool back = it & 1;

            for (int s = 0; s < n - 1 - f; ++s)
            {
                const int i = back ? n - 2 - s : f + s;
                const bool fa = wn[i] > 0.0f, fb = wn[i + 1] > 0.0f;
                if (!fa && !fb)
                    continue;
                const Vector3 d = x[i + 1] - x[i];
                const float l2 = d.dot(d);
                if (l2 < 1e-14f)
                    continue;
                const float c = 1.0f - r.rest(i) * fastInvSqrt(l2);
                const float share = (fa && fb) ? 0.5f * c : c;
                if (fa)
                    x[i] += d * share;
                if (fb)
                    x[i + 1] -= d * share;
                if (i == f && it == kIterations - 1)
                    tension = c * sqrtf(l2);
            }
            if (r.bend_ > 0.0f)
                for (int i = f + 1; i < n - 1; ++i)
                {
                    const float wsum = wn[i - 1] + wn[i + 1];
                    if (wsum <= 0.0f)
                        continue;
                    const Vector3 d = x[i + 1] - x[i - 1];
                    const float l = d.length();
                    const float want = (r.rest(i - 1) + r.rest(i)) * (0.5f + 0.5f * r.bend_);
                    if (l >= want || l < 1e-7f)
                        continue;
                    const float c = r.bend_ * 0.5f * (l - want) / (l * wsum);
                    x[i - 1] += d * (c * wn[i - 1]);
                    x[i + 1] -= d * (c * wn[i + 1]);
                }
            for (int k = 0; k < r.pinCount_; ++k)
            {
                const Rope::Pin &pin = r.pins_[k];
                Body *b = pin.body;
                if (!b || wn[pin.node] <= 0.0f)
                    continue;
                const Vector3 rr = b->q_.rotate(pin.local);
                Vector3 d = x[pin.node] - (b->c_ + rr);
                const float c2 = d.dot(d);
                if (c2 < 1e-14f)
                    continue;
                const float ic = fastInvSqrt(c2);
                const float c = c2 * ic;
                d *= ic;
                const Vector3 rn = rr.cross(d);
                const Vector3 irn = mulSym(b->invIw_, rn);
                const float wn0 = wn[pin.node];
                const float wTrue = b->invMass_ + rn.dot(irn);
                const float wb = wTrue > wn0 * kHeavy ? wTrue : wn0 * kHeavy;
                const float kc = c / ((wn0 + wb) * wTrue);
                x[pin.node] -= d * (kc * wTrue * wn0);
                const float s = kc * wb;
                b->c_ += d * (s * b->invMass_);
                const Vector3 dth = irn * (0.5f * s);
                const Quaternion &q = b->q_;
                b->q_ = Quaternion(q.x + dth.x * q.w + dth.y * q.z - dth.z * q.y, q.y + dth.y * q.w + dth.z * q.x - dth.x * q.z,
                                   q.z + dth.z * q.w + dth.x * q.y - dth.y * q.x, q.w - dth.x * q.x - dth.y * q.y - dth.z * q.z);
                if ((b->flags_ & Body::kAsleep) && c > 1e-3f)
                    b->touch();
            }
        }
        for (int k = 0; k < r.pinCount_; ++k)
            if (r.pins_[k].body && wn[r.pins_[k].node] > 0.0f)
                r.pins_[k].body->q_.normalize();
        if (anchor >= 0)
            for (int i = f; i < n; ++i)
            {
                if (wn[i] <= 0.0f)
                    continue;
                const Vector3 d = x[i] - x[anchor];
                const float l2 = d.dot(d);
                const float path = pathTo(i);
                if (l2 > path * path)
                    x[i] = x[anchor] + d * (path * fastInvSqrt(l2));
            }
        for (int i = f; i < n; ++i)
        {
            if (wn[i] <= 0.0f)
                continue;
            for (int c = 0; c < nc; ++c)
            {
                const AABB &bb = candBox[c];
                const Vector3 &q = x[i];
                if (q.x + rad < bb.min.x || q.x - rad > bb.max.x || q.y + rad < bb.min.y || q.y - rad > bb.max.y || q.z + rad < bb.min.z ||
                    q.z - rad > bb.max.z)
                    continue;
                ShapeRef node;
                node.sphere(q, rad);
                Contact ct;
                if (!collide(node, cand[c], 0.0f, ct, nullptr) || ct.sep[0] >= 0.0f)
                    continue;
                x[i] += ct.n * ct.sep[0];
                const Vector3 v = x[i] - p[i];
                const Vector3 vt = v - ct.n * v.dot(ct.n);
                p[i] += vt * r.friction_;
            }
        }

        for (int k = 0; k < r.pinCount_; ++k)
        {
            const Rope::Pin &pin = r.pins_[k];
            Body *b = pin.body;
            if (!b || b->type_ != BodyType::Dynamic || !(b->flags_ & Body::kAsleep))
                continue;
            const int e = pin.node;
            for (int j : {e - 1, e + 1})
                if (j >= f && j < n && (x[j] - x[e]).lengthSquared() > 1.0404f * r.rest(j < e ? j : e) * r.rest(j < e ? j : e))
                    b->touch();
        }

        const float inv = 1.0f / hs;
        bool held = false;
        for (int m = 0; m < nm; ++m)
        {
            Body &b = *moved[m];
            const Vector3 dc = b.c_ - c0[m];
            Quaternion dq = b.q_ * q0[m].conjugate();
            if (dq.w < 0.0f)
                dq = Quaternion(-dq.x, -dq.y, -dq.z, -dq.w);
            const Vector3 dth(dq.x * 2.0f, dq.y * 2.0f, dq.z * 2.0f);
            b.dp_ += dc;
            b.dr_ += dth;
            b.v_ += dc * inv;
            b.w_ += dth * inv;
            if (dth.lengthSquared() > 1e-12f)
                inertia(b);
            held |= !(b.flags_ & Body::kAsleep);
        }
        if (!last)
            return;
        float fast = 0.0f;
        for (int i = f; i < n; ++i)
        {
            const float v2 = (x[i] - p[i]).lengthSquared();
            fast = v2 > fast ? v2 : fast;
        }
        r.sleepTime_ = (!held && fast < cfg::kSleepSpeedSq * hs * hs) ? r.sleepTime_ + hs * static_cast<float>(w.substeps_) : 0.0f;
        if (r.sleepTime_ > cfg::kSleepTime)
        {
            r.asleep_ = true;
            for (int i = f; i < n; ++i)
                p[i] = x[i];
        }
        r.tension_ = tension / (0.5f * r.nodeW_ * hs * hs);
    }
}
