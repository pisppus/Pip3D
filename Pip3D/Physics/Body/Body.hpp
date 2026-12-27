#pragma once

#include "Core/Platform.hpp"
#include "Math/Vector.hpp"
#include "Math/Quaternion.hpp"
#include "Math/Shapes.hpp"
#include "Math/Color.hpp"

namespace pip3D
{
    class PhysicsWorld;
    class MeshInstance;
    class Mesh;
    class Joint;
    class Rope;

    namespace detail
    {
        extern volatile uint8_t g_physicsBusy;
        void physicsWait();
        struct Phys;
        struct ShapeRef;
    }

#define PIP3D_PHYS_SYNC()                             \
    do                                                \
    {                                                 \
        if (unlikely(::pip3D::detail::g_physicsBusy)) \
            ::pip3D::detail::physicsWait();           \
    } while (0)

    enum class Shape : uint8_t
    {
        Sphere,
        Box,
        Capsule,
        Cylinder,
        Hull
    };

    enum BodyType : uint8_t
    {
        Static,
        Kinematic,
        Dynamic
    };

    class Hull
    {
    public:
        Hull(const Vector3 *points, int count, int maxVerts = 32);
        template <class M>
        explicit Hull(const M &mesh, const Vector3 &scale = Vector3(1.0f, 1.0f, 1.0f), int maxVerts = 32);
        ~Hull();
        Hull(const Hull &) = delete;
        Hull &operator=(const Hull &) = delete;

        bool valid() const { return nf_ >= 4; }
        int vertexCount() const { return nv_; }
        Vector3 vertex(int i) const { return v_[i] + center_; }
        float volume() const { return volume_; }

        struct Face
        {
            Vector3 n;
            float d;
            uint16_t first;
            uint8_t count;
        };
        struct Edge
        {
            uint8_t v0, v1, f0, f1;
        };

    private:
        friend class Body;
        friend struct detail::Phys;
        friend struct detail::ShapeRef;
        void build(const Vector3 *points, int count, int maxVerts);
        static Vector3 *scratch(int count);

        Vector3 *v_ = nullptr;
        Face *f_ = nullptr;
        Edge *e_ = nullptr;
        uint8_t *idx_ = nullptr;
        uint8_t nv_ = 0, nf_ = 0, ne_ = 0;
        uint16_t ni_ = 0;
        Vector3 center_, boxC_, boxH_;
        float volume_ = 0.0f;
        float radius_ = 0.0f;
        float inertia_[6] = {};
    };

    const Hull *cylinderHull(float radius, float height, int sides = 16);

    template <class M>
    Hull::Hull(const M &mesh, const Vector3 &scale, int maxVerts)
    {
        const int n = static_cast<int>(mesh.numVertices());
        Vector3 *pts = scratch(n);
        if (!pts)
            return;
        int k = 0;
        mesh.forEachPosition([&](const Vector3 &p) { if (k < n) pts[k++] = Vector3(p.x * scale.x, p.y * scale.y, p.z * scale.z); });
        build(pts, k, maxVerts);
        scratch(-1);
    }

    class Body
    {
    public:
        explicit Body(BodyType type = BodyType::Dynamic);
        Body(BodyType type, const Vector3 &position);
        ~Body();
        Body(const Body &) = delete;
        Body &operator=(const Body &) = delete;

        void setBox(float sx, float sy, float sz);
        void setBox(const Vector3 &size) { setBox(size.x, size.y, size.z); }
        void setSphere(float radius);
        void setCapsule(float radius, float height);
        void setCylinder(float radius, float height);
        void setHull(const Hull *hull);
        Shape shape() const { return shape_; }
        Vector3 size() const;
        float radius() const { return radius_; }

        void setType(BodyType t);
        BodyType type() const { return type_; }
        void setMass(float kg);
        float mass() const { return mass_; }

        void setPosition(const Vector3 &p);
        void setPosition(float x, float y, float z) { setPosition(Vector3(x, y, z)); }
        Vector3 position() const;
        void setRotation(const Quaternion &q);
        void setEuler(float pitchDeg, float yawDeg, float rollDeg);
        Quaternion rotation() const
        {
            PIP3D_PHYS_SYNC();
            return q_;
        }
        void moveTo(const Vector3 &p, const Quaternion &q);
        void moveTo(const Vector3 &p) { moveTo(p, rotation()); }

        void setVelocity(const Vector3 &v);
        Vector3 velocity() const
        {
            PIP3D_PHYS_SYNC();
            return v_;
        }
        void setSpin(const Vector3 &w);
        Vector3 spin() const
        {
            PIP3D_PHYS_SYNC();
            return w_;
        }
        Vector3 pointVelocity(const Vector3 &worldPoint) const;

        void applyForce(const Vector3 &f);
        void applyForce(const Vector3 &f, const Vector3 &worldPoint);
        void applyTorque(const Vector3 &t);
        void applyImpulse(const Vector3 &i);
        void applyImpulse(const Vector3 &i, const Vector3 &worldPoint);

        void setFriction(float f) { friction_ = f < 0.0f ? 0.0f : f; }
        float friction() const { return friction_; }
        void setBounce(float b) { bounce_ = b < 0.0f ? 0.0f : (b > 1.0f ? 1.0f : b); }
        float bounce() const { return bounce_; }
        void setDamping(float linear, float angular);
        void setGravityScale(float s) { gravity_ = s; }
        void lockRotation(bool lock = true);

        void setLayer(uint8_t layer) { layer_ = layer & 31; }
        uint8_t layer() const { return layer_; }
        void setMask(uint32_t mask) { mask_ = mask; }
        uint32_t mask() const { return mask_; }
        void setTrigger(bool t);
        bool trigger() const { return flags_ & kTrigger; }

        void setSleep(bool allowed);
        bool sleeping() const { return flags_ & kAsleep; }
        void wake();

        void pose(Vector3 &position, Quaternion &rotation) const;
        void bind(MeshInstance *mesh) { mesh_ = mesh; }

        void bind(Mesh *mesh, const Color &color = WHITE, const Vector3 &scale = Vector3(1.0f, 1.0f, 1.0f));
        MeshInstance *mesh() const { return mesh_; }
        void setUser(void *data) { user_ = data; }
        void *user() const { return user_; }
        const AABB &bounds() const
        {
            PIP3D_PHYS_SYNC();
            return box_;
        }
        PhysicsWorld *world() const { return world_; }

    private:
        friend class PhysicsWorld;
        friend class Joint;
        friend class BallJoint;
        friend class HingeJoint;
        friend class SliderJoint;
        friend class FixedJoint;
        friend class DistanceJoint;
        friend class Rope;
        friend struct detail::Phys;
        friend struct detail::ShapeRef;

        enum : uint8_t
        {
            kTrigger = 1,
            kAsleep = 2,
            kNoSleep = 4,
            kNoRotate = 8,
            kMoveTo = 16,
            kTouched = 32,
            kTarget = 64,
            kHold = 128
        };

        void updateMass();
        void updateInertia();
        Vector3 comOffset() const;
        void touch();

        Vector3 c_;
        Quaternion q_;
        Vector3 v_, w_;
        Vector3 dp_, dr_;
        float invMass_ = 0.0f;
        float invI_[6] = {};
        float invIw_[6] = {};
        AABB box_;

        Vector3 force_, torque_;
        Vector3 pc_;
        Quaternion pq_;
        Vector3 target_;
        Quaternion targetQ_;

        const Hull *hull_ = nullptr;
        Vector3 half_{0.5f, 0.5f, 0.5f};
        float radius_ = 0.5f;
        float mass_ = 1.0f;
        float friction_ = 0.6f;
        float bounce_ = 0.0f;
        float linDamp_ = 0.0f;
        float angDamp_ = 0.05f;
        float gravity_ = 1.0f;
        float sleepTime_ = 0.0f;
        uint32_t mask_ = 0xFFFFFFFFu;
        uint16_t id_ = 0xFFFF;
        uint16_t index_ = 0xFFFF;
        uint16_t island_ = 0;
        Shape shape_ = Shape::Box;
        BodyType type_;
        uint8_t layer_ = 0;
        uint8_t flags_ = 0;

        struct Look
        {
            Mesh *mesh;
            Vector3 scale;
            Vector3 position;
            Quaternion rotation;
            Color color;
        };

        MeshInstance *mesh_ = nullptr;
        Look *look_ = nullptr;
        void *user_ = nullptr;
        PhysicsWorld *world_ = nullptr;
        Joint *joints_ = nullptr;
    };
}
