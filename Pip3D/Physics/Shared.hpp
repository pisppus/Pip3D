#pragma once

#include <cstring>

#include "Physics/World.hpp"
#include "Core/Mem.hpp"

namespace pip3D::detail
{
    namespace cfg
    {
        constexpr float kSlop = 0.005f;
        constexpr float kSpeculative = 4.0f * kSlop;
        constexpr float kFat = 0.05f;
        constexpr float kContactHertz = 30.0f;
        constexpr float kContactZeta = 10.0f;
        constexpr float kPushout = 3.0f;
        constexpr float kJointZeta = 2.0f;
        constexpr float kBounceSpeed = 1.0f;
        constexpr float kMaxSpeed = 60.0f;
        constexpr float kMaxTurn = 0.25f * kPi;
        constexpr float kSleepSpeedSq = 0.05f * 0.05f;
        constexpr float kSleepSpinSq = 0.06f * 0.06f;
        constexpr float kSleepTime = 0.5f;
        constexpr float kHitSpeed = 0.5f;
        constexpr int kMaxBatch = 6;
        constexpr int kHullVerts = 64;
        constexpr uint16_t kBoxFlag = 0x8000;
    }

    struct Softness
    {
        float bias, mass, impulse;
    };

    inline Softness soft(float hertz, float zeta, float h)
    {
        if (hertz <= 0.0f)
            return {0.0f, 1.0f, 0.0f};
        const float omega = 2.0f * kPi * hertz;
        const float a1 = 2.0f * zeta + h * omega;
        const float a2 = h * omega * a1;
        const float a3 = 1.0f / (1.0f + a2);
        return {omega / a1, a2 * a3, a3};
    }

    struct Step
    {
        float h, inv;
        Softness contact, still, joint;
    };

    PIP3D_FORCE_INLINE Vector3 mulSym(const float *m, const Vector3 &v)
    {
        return Vector3(m[0] * v.x + m[3] * v.y + m[4] * v.z,
                       m[3] * v.x + m[1] * v.y + m[5] * v.z,
                       m[4] * v.x + m[5] * v.y + m[2] * v.z);
    }
    bool invertSym(const float *m, float *out);

    template <class T>
    bool regrow(T *&p, int oldCount, int newCap)
    {
        T *n = static_cast<T *>(memAlloc(sizeof(T) * newCap, 4));
        if (!n)
            return false;
        if (p)
        {
            memcpy(n, p, sizeof(T) * oldCount);
            memFree(p);
        }
        p = n;
        return true;
    }

    struct Point
    {
        Vector3 rA, rB;
        float base;
        float pn, pt1, pt2;
        float mn, mt;
        float relVel, maxPn;
        uint32_t id;
    };

    struct Cache
    {
        Quaternion q;
        Vector3 t;
        uint8_t type, i, j, k;
    };

    struct Manifold
    {
        Vector3 n, t1;
        float friction, bounce;
        uint16_t a, b;
        uint8_t count, flags;
        uint8_t pad[2];
        Cache cache;
        Point p[4];
    };
    enum : uint8_t
    {
        kManTrigger = 1,
        kManInside = 2,
        kManLive = 4,
        kManActive = 8,
        kManStatic = 16
    };

    struct ShapeRef
    {
        Vector3 c;
        Quaternion q;
        Vector3 half;
        float r;
        const Hull *hull;
        Shape type;

        void set(const Body &b)
        {
            c = b.c_;
            q = b.q_;
            half = b.half_;
            r = b.radius_;
            hull = b.hull_;
            type = b.shape_;
        }
        void box(const Vector3 &center, const Vector3 &h)
        {
            c = center;
            q = Quaternion();
            half = h;
            r = 0.0f;
            hull = nullptr;
            type = Shape::Box;
        }
        void sphere(const Vector3 &center, float radius)
        {
            c = center;
            q = Quaternion();
            half = Vector3(radius, radius, radius);
            r = radius;
            hull = nullptr;
            type = Shape::Sphere;
        }
        void capsule(const Vector3 &center, float halfHeight, float radius)
        {
            c = center;
            q = Quaternion();
            half = Vector3(radius, halfHeight, radius);
            r = radius;
            hull = nullptr;
            type = Shape::Capsule;
        }
    };

    struct Poly
    {
        const Vector3 *v;
        const Hull::Face *f;
        const uint8_t *idx;
        const Hull::Edge *e;
        int nv, nf, ne;
        Vector3 vb[8];
        Hull::Face fb[6];
    };

    struct Contact
    {
        Vector3 n;
        Vector3 p[4];
        float sep[4];
        uint32_t id[4];
        int count;
    };

    bool collide(const ShapeRef &a, const ShapeRef &b, float margin, Contact &out, Cache *cache);
    bool raycastShape(const ShapeRef &s, const Ray &ray, float maxT, float &t, Vector3 &n);
    AABB shapeBounds(const ShapeRef &s);

    namespace narrow
    {
        constexpr int kMaxVerts = 64;
        constexpr int kMaxFaces = 64;
        constexpr int kClip = 48;

        PIP3D_FORCE_INLINE void basis(const Quaternion &q, Vector3 &x, Vector3 &y, Vector3 &z)
        {
            const float xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z;
            const float xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z;
            const float wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;
            x = Vector3(1.0f - 2.0f * (yy + zz), 2.0f * (xy + wz), 2.0f * (xz - wy));
            y = Vector3(2.0f * (xy - wz), 1.0f - 2.0f * (xx + zz), 2.0f * (yz + wx));
            z = Vector3(2.0f * (xz + wy), 2.0f * (yz - wx), 1.0f - 2.0f * (xx + yy));
        }

        PIP3D_FORCE_INLINE int support(const Vector3 *v, int n, const Vector3 &d)
        {
            int bi = 0;
            float bd = v[0].dot(d);
            for (int i = 1; i < n; ++i)
            {
                const float x = v[i].dot(d);
                if (x > bd)
                    bd = x, bi = i;
            }
            return bi;
        }

        PIP3D_FORCE_INLINE void addPoint(Contact &out, const Vector3 &p, float sep, uint32_t id)
        {
            if (out.count >= 4)
                return;
            out.p[out.count] = p;
            out.sep[out.count] = sep;
            out.id[out.count] = id;
            ++out.count;
        }

        PIP3D_FORCE_INLINE void toWorld(const ShapeRef &s, Contact &out)
        {
            out.n = s.q.rotate(out.n);
            for (int i = 0; i < out.count; ++i)
                out.p[i] = s.c + s.q.rotate(out.p[i]);
        }

        void closestSegments(const Vector3 &p0, const Vector3 &p1, const Vector3 &q0, const Vector3 &q1, Vector3 &cp, Vector3 &cq);
        int boxBox(const ShapeRef &A, const ShapeRef &B, float margin, Contact &out, Cache *cache);
        bool polyPoly(const ShapeRef &A, const ShapeRef &B, float margin, Contact &out, Cache *cache);
    }

    struct Phys
    {
        static Body &ground();
        static void integrateVelocity(Body &b, const Vector3 &g, float h);
        static void prepare(PhysicsWorld &w, const Step &s);
        static void warm(PhysicsWorld &w);
        static void solveContacts(PhysicsWorld &w, const Step &s, bool bias);
        static void restitution(PhysicsWorld &w);
        static bool ropeAwake(PhysicsWorld &w, Rope &r);
        static void stepRope(PhysicsWorld &w, Rope &r, float hs, bool last);
        static void hullBox(const Hull &h, Vector3 &c, Vector3 &half);
        static void poly(const ShapeRef &s, Poly &p);
        static void inertia(Body &b);
        struct Pair;
        static Body &bodyOf(PhysicsWorld &w, uint16_t i);
        static constexpr int kBlock = 8;
        PIP3D_FORCE_INLINE static Manifold &man(const PhysicsWorld &w, uint16_t slot) { return w.blocks_[slot / kBlock][slot % kBlock]; }
        static Vector3 cur(const Body &b, const Vector3 &r);
        static void apply(Body &A, Body &B, const Vector3 &rA, const Vector3 &rB, const Vector3 &P);
        static void applyAng(Body &A, Body &B, const Vector3 &L);
        static void solvePoint(Body &A, Body &B, const Vector3 &la, const Vector3 &lb, Vector3 &acc, const Step &s, bool bias);
        static void solveAngle3(Body &A, Body &B, const Quaternion &rel, Vector3 &acc, const Step &s, bool bias);
        static float hingeAngle(const Body &A, const Body &B, const Vector3 &axA, const Vector3 &refA, const Vector3 &refB);
        static uint16_t find(Body **slots, uint16_t i);
        static void unite(Body **slots, uint16_t a, uint16_t b);
        PIP3D_FORCE_INLINE static bool moving(const Body &b) { return b.type_ != BodyType::Static && !(b.flags_ & Body::kAsleep); }
        PIP3D_FORCE_INLINE static bool dynamic(const Body &b) { return b.type_ == BodyType::Dynamic; }
    };
}
