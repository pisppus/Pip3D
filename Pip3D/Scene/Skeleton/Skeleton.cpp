#include <cmath>
#include <cstring>
#include <new>

#include "Scene/Skeleton/Skeleton.hpp"

namespace pip3D
{
    static_assert(Pose::kMaxBones <= 32, "bone masks are 32 bits");

    Skeleton::Skeleton(const Bone *bones, int count) : bones_(bones), count_(static_cast<uint8_t>(count > Pose::kMaxBones ? Pose::kMaxBones : count))
    {
        rot_ = new (std::nothrow) Quaternion[count_];
        pos_ = new (std::nothrow) Vector3[count_];
        reset();
    }

    Skeleton::~Skeleton()
    {
        delete[] rot_;
        delete[] pos_;
    }

    int Skeleton::find(const char *name) const
    {
        for (int i = 0; i < count_; ++i)
            if (!std::strcmp(bones_[i].name, name))
                return i;
        return -1;
    }

    uint32_t Skeleton::subtree(int bone) const
    {
        if (bone < 0 || bone >= count_)
            return 0;
        uint32_t mask = 1u << bone;
        for (int i = bone + 1; i < count_; ++i)
            if (bones_[i].parent >= 0 && (mask & (1u << bones_[i].parent)))
                mask |= 1u << i;
        return mask;
    }

    void Skeleton::setEuler(int bone, float pitchDeg, float yawDeg, float rollDeg)
    {
        setRotation(bone, fromEuler(pitchDeg * kDegToRad, yawDeg * kDegToRad, rollDeg * kDegToRad));
    }

    Quaternion Skeleton::chain(int bone) const
    {
        if (!stale_)
            return rot_[bone];
        int8_t up[Pose::kMaxBones];
        int n = 0;
        for (int b = bone; b >= 0; b = bones_[b].parent)
            up[n++] = static_cast<int8_t>(b);
        Quaternion q = pose_.q[up[--n]];
        while (n > 0)
            q = q * pose_.q[up[--n]];
        return q;
    }

    void Skeleton::turn(int bone, const Quaternion &delta)
    {
        const int parent = bones_[bone].parent;
        Quaternion q = delta * pose_.q[bone];
        if (parent >= 0)
        {
            const Quaternion pr = chain(parent);
            q = pr.conjugate() * delta * pr * pose_.q[bone];
        }
        q.normalize();
        pose_.q[bone] = q;
        stale_ = true;
    }

    Quaternion Skeleton::bindRotation(int bone) const
    {
        Quaternion q = bones_[bone].rot;
        for (int p = bones_[bone].parent; p >= 0; p = bones_[p].parent)
            q = bones_[p].rot * q;
        return q;
    }

    Vector3 Skeleton::bindPosition(int bone) const
    {
        Vector3 p(bones_[bone].x, bones_[bone].y, bones_[bone].z);
        for (int b = bones_[bone].parent; b >= 0; b = bones_[b].parent)
            p = bones_[b].rot.rotate(p) + Vector3(bones_[b].x, bones_[b].y, bones_[b].z);
        return p;
    }

    void Skeleton::reset()
    {
        for (int i = 0; i < count_; ++i)
        {
            pose_.q[i] = bones_[i].rot;
            pose_.pos[i] = Vector3(bones_[i].x, bones_[i].y, bones_[i].z);
        }
        stale_ = true;
    }

    void Skeleton::build()
    {
        if (rot_ && pos_)
        {
            for (int i = 0; i < count_; ++i)
            {
                const int p = bones_[i].parent;
                if (p < 0)
                {
                    rot_[i] = pose_.q[i];
                    pos_[i] = pose_.pos[i];
                }
                else
                {
                    rot_[i] = rot_[p] * pose_.q[i];
                    pos_[i] = pos_[p] + rot_[p].rotate(pose_.pos[i]);
                }
            }
        }
        ++solved_;
        stale_ = false;
    }

    void Clip::sample(float t, Pose &out, float weight, uint32_t mask) const
    {
        if (!frames || !rot || weight <= 0.0f)
            return;
        const bool over = weight < 1.0f;

        float x = length > 0.0f ? t / length : 0.0f;
        const int n = loop ? frames : frames - 1;
        int i0 = 0, i1 = 0;
        float f = 0.0f;
        if (n > 0)
        {
            x = loop ? x - floorf(x) : (x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x));
            const float u = x * static_cast<float>(n);
            i0 = static_cast<int>(u);
            f = u - static_cast<float>(i0);
            if (i0 >= n)
            {
                i0 = n - 1;
                f = 1.0f;
            }
            i1 = loop ? (i0 + 1) % frames : i0 + 1;
        }

        constexpr float kInv = 1.0f / 32767.0f;
        const float k0 = (1.0f - f) * kInv, k1 = f * kInv;
        const int16_t *a = rot + i0 * bones * 4;
        const int16_t *c = rot + i1 * bones * 4;
        for (int b = 0; b < bones; ++b, a += 4, c += 4)
        {
            if (!(mask & (1u << b)))
                continue;
            const float ax = static_cast<float>(a[0]), ay = static_cast<float>(a[1]), az = static_cast<float>(a[2]), aw = static_cast<float>(a[3]);
            float cx = static_cast<float>(c[0]), cy = static_cast<float>(c[1]), cz = static_cast<float>(c[2]), cw = static_cast<float>(c[3]);
            if (ax * cx + ay * cy + az * cz + aw * cw < 0.0f)
            {
                cx = -cx;
                cy = -cy;
                cz = -cz;
                cw = -cw;
            }
            Quaternion q(ax * k0 + cx * k1, ay * k0 + cy * k1, az * k0 + cz * k1, aw * k0 + cw * k1);
            q.normalize();
            out.q[b] = over ? nlerp(out.q[b], q, weight) : q;
        }

        if (pos && posBone)
        {
            const int16_t *pa = pos + i0 * posCount * 3;
            const int16_t *pc = pos + i1 * posCount * 3;
            for (int k = 0; k < posCount; ++k, pa += 3, pc += 3)
            {
                const int b = posBone[k];
                if (b >= bones || !(mask & (1u << b)))
                    continue;
                const Vector3 p((static_cast<float>(pa[0]) + static_cast<float>(pc[0] - pa[0]) * f) * 0.001f,
                                (static_cast<float>(pa[1]) + static_cast<float>(pc[1] - pa[1]) * f) * 0.001f,
                                (static_cast<float>(pa[2]) + static_cast<float>(pc[2] - pa[2]) * f) * 0.001f);
                out.pos[b] = over ? lerp(out.pos[b], p, weight) : p;
            }
        }
    }

    float Animator::advance(const Clip *c, float t, float dt)
    {
        t += dt;
        if (c->length <= 0.0f)
            return 0.0f;
        if (c->loop)
        {
            t = fmodf(t, c->length);
            return t < 0.0f ? t + c->length : t;
        }
        return t < 0.0f ? 0.0f : (t > c->length ? c->length : t);
    }

    void Animator::fire(float from, float to)
    {
        if (!handler_ || !cur_ || !cur_->events || to <= from)
            return;
        const int n = cur_->loop ? cur_->frames : cur_->frames - 1;
        if (n <= 0)
            return;
        for (int i = 0; i < cur_->eventCount; ++i)
        {
            const float te = static_cast<float>(cur_->events[i].frame) * cur_->length / static_cast<float>(n);
            if ((te > from && te <= to) || (cur_->loop && te + cur_->length > from && te + cur_->length <= to))
                handler_(cur_->events[i].id, user_);
        }
    }

    void Animator::play(const Clip *clip, float fade, bool keepPhase)
    {
        if (!clip || clip == cur_)
            return;
        const float ph = phase();
        if (cur_ && fade > 0.0f)
        {
            prev_ = cur_;
            prevT_ = t_;
            fade_ = fadeLeft_ = fade;
        }
        else
        {
            prev_ = nullptr;
            fadeLeft_ = 0.0f;
        }
        cur_ = clip;
        other_ = nullptr;
        t_ = (keepPhase && prev_) ? ph * clip->length : 0.0f;
    }

    void Animator::update(float dt, Pose &out)
    {
        if (!cur_)
            return;
        const float step = dt * speed_;
        const float t0 = t_;
        t_ = advance(cur_, t_, step);
        fire(t0, cur_->loop ? t0 + step : t_);
        cur_->sample(t_, out);

        const int bones = cur_->bones;
        if (other_ && weight_ > 0.0f)
            other_->sample(phase() * other_->length, out, weight_ > 1.0f ? 1.0f : weight_, bones < 32 ? (1u << bones) - 1u : ~0u);

        if (fadeLeft_ > 0.0f && prev_)
        {
            prevT_ = advance(prev_, prevT_, step);
            fadeLeft_ -= dt;
            if (fadeLeft_ <= 0.0f)
            {
                fadeLeft_ = 0.0f;
                prev_ = nullptr;
                return;
            }
            Pose old;
            const int n = bones < prev_->bones ? bones : prev_->bones;
            for (int i = 0; i < n; ++i)
                old.pos[i] = out.pos[i];
            prev_->sample(prevT_, old, 1.0f, n < 32 ? (1u << n) - 1u : ~0u);
            float w = 1.0f - fadeLeft_ / fade_;
            w = w * w * (3.0f - 2.0f * w);
            for (int i = 0; i < n; ++i)
            {
                out.q[i] = nlerp(old.q[i], out.q[i], w);
                out.pos[i] = lerp(old.pos[i], out.pos[i], w);
            }
        }
    }
}
