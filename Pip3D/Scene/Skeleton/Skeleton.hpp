#pragma once

#include <cstdint>

#include "Core/Config.hpp"
#include "Math/Vector.hpp"
#include "Math/Matrix.hpp"
#include "Math/Quaternion.hpp"

namespace pip3D
{
    class RigNode;
    struct Bone
    {
        const char *name;
        int8_t parent;
        float x, y, z;
        Quaternion rot = Quaternion();
    };

    struct Pose
    {
        static constexpr int kMaxBones = PIP3D_MAX_BONES;

        Quaternion q[kMaxBones];
        Vector3 pos[kMaxBones];
    };

    class Skeleton
    {
    public:
        Skeleton(const Bone *bones, int count);
        ~Skeleton();
        Skeleton(const Skeleton &) = delete;
        Skeleton &operator=(const Skeleton &) = delete;

        int count() const { return count_; }
        int find(const char *name) const;
        const Bone &bone(int i) const { return bones_[i]; }
        uint32_t subtree(int bone) const;

        void setRotation(int bone, const Quaternion &q)
        {
            pose_.q[bone] = q;
            stale_ = true;
        }
        void setEuler(int bone, float pitchDeg, float yawDeg, float rollDeg);
        void setPosition(int bone, const Vector3 &p)
        {
            pose_.pos[bone] = p;
            stale_ = true;
        }
        const Quaternion &rotation(int bone) const { return pose_.q[bone]; }
        const Vector3 &position(int bone) const { return pose_.pos[bone]; }
        void turn(int bone, const Quaternion &delta);

        Pose &pose()
        {
            stale_ = true;
            return pose_;
        }
        void reset();

        Quaternion bindRotation(int bone) const;
        Vector3 bindPosition(int bone) const;

        const Quaternion &boneRot(int bone)
        {
            solve();
            return rot_[bone];
        }
        const Vector3 &bonePos(int bone)
        {
            solve();
            return pos_[bone];
        }
        AffineMatrix world(int bone)
        {
            solve();
            return rot_[bone].toMatrix(pos_[bone]);
        }

    private:
        friend class RigNode;

        void solve()
        {
            if (stale_)
                build();
        }
        void build();
        Quaternion chain(int bone) const;

        const Bone *bones_;
        Quaternion *rot_;
        Vector3 *pos_;
        uint16_t solved_ = 0;
        uint8_t count_;
        bool stale_ = true;
        Pose pose_;
    };

    struct ClipEvent
    {
        uint8_t frame;
        uint8_t id;
    };

    struct Clip
    {
        const int16_t *rot;
        const int16_t *pos;
        const uint8_t *posBone;
        const ClipEvent *events;
        uint8_t frames;
        uint8_t bones;
        uint8_t posCount;
        uint8_t eventCount;
        bool loop;
        float length;
        float groundSpeed;

        void sample(float t, Pose &out, float weight = 1.0f, uint32_t mask = ~0u) const;
    };

    class Animator
    {
    public:
        void play(const Clip *clip, float fade = 0.15f, bool keepPhase = false);
        void blend(const Clip *other, float weight)
        {
            other_ = other;
            weight_ = weight;
        }
        void setSpeed(float s) { speed_ = s; }
        float speed() const { return speed_; }

        void onEvent(void (*fn)(int id, void *user), void *user = nullptr)
        {
            handler_ = fn;
            user_ = user;
        }

        void update(float dt, Pose &out);

        const Clip *clip() const { return cur_; }
        float phase() const { return cur_ && cur_->length > 0.0f ? t_ / cur_->length : 0.0f; }
        bool done() const { return cur_ && !cur_->loop && t_ >= cur_->length; }

    private:
        static float advance(const Clip *c, float t, float dt);
        void fire(float from, float to);

        const Clip *cur_ = nullptr;
        const Clip *prev_ = nullptr;
        const Clip *other_ = nullptr;
        void (*handler_)(int, void *) = nullptr;
        void *user_ = nullptr;
        float t_ = 0.0f;
        float prevT_ = 0.0f;
        float fade_ = 0.0f;
        float fadeLeft_ = 0.0f;
        float weight_ = 0.0f;
        float speed_ = 1.0f;
    };
}
