#pragma once

#include "Physics/Body/Body.hpp"
#include "Physics/Solver/Joint.hpp"
#include "Physics/Rope/Rope.hpp"
#include "Rendering/Mesh/Copies.hpp"
#include "Core/Os.hpp"

namespace pip3D
{
    class StaticBoxes;
    namespace detail
    {
        struct Manifold;
        struct ShapeRef;
    }

    struct Hit
    {
        Body *a;
        Body *b;
        Vector3 point;
        Vector3 normal;
        float speed;
    };

    struct PhysicsStats
    {
        uint32_t stepUs;
        uint32_t collideUs;
        uint32_t solveUs;
        uint16_t steps;
        uint16_t pairs;
        uint16_t contacts;
        uint16_t awake;
    };

    class PhysicsWorld : public RayCaster
    {
    public:
        PhysicsWorld();
        ~PhysicsWorld();
        PhysicsWorld(const PhysicsWorld &) = delete;
        PhysicsWorld &operator=(const PhysicsWorld &) = delete;

        bool add(Body *body);
        void remove(Body *body);
        bool add(Joint *joint);
        void remove(Joint *joint);
        void add(Rope *rope);
        void remove(Rope *rope);
        void add(const StaticBoxes *boxes);

        template <class R>
        void render(R &r) const
        {
            r.draw(looks_);
        }

        void setGravity(const Vector3 &g) { gravity_ = g; }
        const Vector3 &gravity() const { return gravity_; }
        void setRate(int hz, int substeps = 4);
        void update(float dt);

        bool raycast(const Ray &ray, RaycastHit &hit, float maxDistance = 100.0f, uint32_t mask = 0xFFFFFFFFu) const override;
        int overlap(const Vector3 &center, float radius, Body **out, int max, uint32_t mask = 0xFFFFFFFFu) const;
        Vector3 pushOut(const Vector3 &center, float radius, uint32_t mask = 0xFFFFFFFFu) const;
        Vector3 pushOut(const Vector3 &bottom, float radius, float height, uint32_t mask = 0xFFFFFFFFu) const;

        void onHit(void (*fn)(const Hit &hit)) { onHit_ = fn; }
        void onTrigger(void (*fn)(Body *trigger, Body *other, bool enter)) { onTrigger_ = fn; }

        int bodyCount() const { return count_; }
        Body *body(int i) const;
        const PhysicsStats &stats() const { return stats_; }
        void draw() const;

    private:
        friend struct detail::Phys;
        friend class Body;
        friend class Joint;

        Vector3 push(detail::ShapeRef &probe, uint32_t mask) const;

        struct Trig
        {
            Body *trigger;
            Body *other;
            bool enter;
        };
        static constexpr int kEvents = 16;

        void join() const;
        void runSteps(int n);
        void step();
        void broadphase();
        void narrowphase();
        void islands();
        void solve();
        void finish();
        void syncMeshes();
        void dispatch();
        bool grow();
        bool moreContacts();
        void reserve(int pairs);
        static void taskEntry(void *self);

        Body **slots_ = nullptr;
        uint16_t *sap_ = nullptr;
        uint16_t slotCap_ = 0, slotEnd_ = 0, count_ = 0, sapCount_ = 0;

        detail::Manifold **blocks_ = nullptr;
        uint16_t *free_ = nullptr;
        uint32_t *keys_[2] = {};
        uint16_t *pairSlot_[2] = {};
        uint16_t manCap_ = 0, freeCount_ = 0, pairCount_ = 0, pairCap_ = 0, newPairs_ = 0;
        uint8_t cur_ = 0;

        Joint **joints_ = nullptr;
        uint16_t jointCount_ = 0, jointCap_ = 0;
        Rope *ropes_ = nullptr;
        const StaticBoxes *boxes_ = nullptr;

        Vector3 gravity_{0.0f, -9.81f, 0.0f};
        float h_ = 1.0f / 60.0f;
        float acc_ = 0.0f;
        float alpha_ = 0.0f;
        float batchTime_ = 0.0f;
        uint8_t substeps_ = 4;
        volatile uint8_t pending_ = 0;

        Hit hits_[kEvents];
        Trig trigs_[kEvents];
        uint8_t hitCount_ = 0, trigCount_ = 0;
        void (*onHit_)(const Hit &) = nullptr;
        void (*onTrigger_)(Body *, Body *, bool) = nullptr;

        PhysicsStats stats_ = {};
        uint32_t collideUs_ = 0, solveUs_ = 0;
        detail::os::Task task_;
        bool taskTried_ = false;
        uint8_t warned_ = 0;
        uint16_t dynamic_ = 0;

        struct Move
        {
            Body *body;
            Vector3 position;
            Quaternion rotation;
        };
        Move *moves_ = nullptr;
        uint8_t moveCount_ = 0, moveCap_ = 0;
        bool queueMove(Body *b, const Vector3 &p, const Quaternion &q);

        struct Looks final : CopySource
        {
            explicit Looks(const PhysicsWorld *w) : world(w) {}
            int copies() const override { return world->lookCount(); }
            bool copy(int i, Copy &out) const override { return world->look(i, out); }
            const PhysicsWorld *world;
        };
        Looks looks_{this};
        int lookCount() const;
        bool look(int i, Copy &out) const;
    };
}
