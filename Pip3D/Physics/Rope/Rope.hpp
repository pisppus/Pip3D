#pragma once

#include "Physics/Body/Body.hpp"
#include "Math/Color.hpp"

namespace pip3D
{
    class Mesh;
    class Rope
    {
    public:
        Rope(const Vector3 &from, const Vector3 &to, int segments, float thickness = 0.04f);
        Rope(const Vector3 *path, int points, int segments, float thickness = 0.04f);
        ~Rope();
        Rope(const Rope &) = delete;
        Rope &operator=(const Rope &) = delete;

        void attach(int node, Body *body);
        void detach(int node);
        void move(int node, const Vector3 &p);

        int count() const { return n_ - first_; }
        Vector3 point(int i) const;
        Quaternion frame(int i) const;
        void bind(Mesh *mesh, int count, const Color &color = WHITE, bool chain = false);

        void setLength(float meters);
        float length() const;
        void reel(float meters);
        float tension() const { return tension_; }

        void setThickness(float t) { radius_ = t * 0.5f; }
        void setMass(float kg);
        void setFriction(float f) { friction_ = f; }
        void setDamping(float d) { damping_ = d; }
        void setStiffness(float bend) { bend_ = bend < 0.0f ? 0.0f : (bend > 1.0f ? 1.0f : bend); }
        void setMask(uint32_t mask) { mask_ = mask; }

    private:
        friend class PhysicsWorld;
        friend struct detail::Phys;
        struct Pin
        {
            Body *body;
            Vector3 local;
            int16_t node;
        };

        struct Look
        {
            Vector3 position;
            Quaternion rotation;
        };

        void init(const Vector3 *path, int points, int segments, float thickness);
        void place();
        void wake()
        {
            asleep_ = false;
            sleepTime_ = 0.0f;
        }
        int pinAt(int node) const;
        float rest(int seg) const { return seg == first_ ? len0_ : seg_; }

        Vector3 *x_ = nullptr;
        Vector3 *p_ = nullptr;
        float *w_ = nullptr;
        int n_ = 0;
        int first_ = 0;
        float seg_ = 0.1f;
        float len0_ = 0.1f;
        float radius_ = 0.02f;
        float nodeW_ = 10.0f;
        float friction_ = 0.4f;
        float damping_ = 0.02f;
        float bend_ = 0.0f;
        float tension_ = 0.0f;
        float sleepTime_ = 0.0f;
        bool asleep_ = false;
        uint32_t mask_ = 0xFFFFFFFFu;
        Mesh *mesh_ = nullptr;
        Look *look_ = nullptr;
        Color color_ = WHITE;
        uint16_t lookCount_ = 0;
        bool chain_ = false;
        bool placed_ = false;
        Pin *pins_ = nullptr;
        uint8_t pinCount_ = 0, pinCap_ = 0;
        PhysicsWorld *world_ = nullptr;
        Rope *next_ = nullptr;
        AABB box_;
    };
}
