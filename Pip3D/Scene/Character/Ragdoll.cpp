#include <new>

#include "Scene/Character/Character.hpp"
#include "Physics/World.hpp"
#include "Core/Mem.hpp"

namespace pip3D
{
    namespace
    {
        enum : uint8_t
        {
            kBox,
            kBall,
            kStick
        };

        struct PartDef
        {
            uint8_t bone, tip, shape;
            float radius, mass;
        };
        constexpr PartDef kParts[] = {
            {Pelvis, Spine1, kBox, 0.10f, 12.0f},
            {Spine1, Neck, kBox, 0.11f, 18.0f},
            {Head, Head, kBall, 0.11f, 5.0f},
            {ArmL, ForearmL, kStick, 0.05f, 2.5f},
            {ForearmL, HandL, kStick, 0.045f, 1.8f},
            {ArmR, ForearmR, kStick, 0.05f, 2.5f},
            {ForearmR, HandR, kStick, 0.045f, 1.8f},
            {ThighL, ShinL, kStick, 0.07f, 8.0f},
            {ShinL, FootL, kStick, 0.055f, 4.5f},
            {ThighR, ShinR, kStick, 0.07f, 8.0f},
            {ShinR, FootR, kStick, 0.055f, 4.5f},
        };
        constexpr int kPartCount = sizeof(kParts) / sizeof(kParts[0]);

        struct JointDef
        {
            uint8_t a, b, pivot;
            bool hinge;
            float lo, hi;
        };
        constexpr JointDef kJoints[] = {
            {0, 1, Spine1, true, -20.0f, 60.0f},
            {1, 2, Neck, true, -40.0f, 50.0f},
            {1, 3, ArmL, false, 0.0f, 0.0f},
            {3, 4, ForearmL, true, -5.0f, 140.0f},
            {1, 5, ArmR, false, 0.0f, 0.0f},
            {5, 6, ForearmR, true, -5.0f, 140.0f},
            {0, 7, ThighL, true, -30.0f, 100.0f},
            {7, 8, ShinL, true, -140.0f, 5.0f},
            {0, 9, ThighR, true, -30.0f, 100.0f},
            {9, 10, ShinR, true, -140.0f, 5.0f},
        };
        constexpr int kJointCount = sizeof(kJoints) / sizeof(kJoints[0]);

        Quaternion fromTo(const Vector3 &a, const Vector3 &b)
        {
            const float d = a.dot(b);
            if (d < -0.9999f)
                return Quaternion(1.0f, 0.0f, 0.0f, 0.0f);
            const Vector3 c = a.cross(b);
            Quaternion q(c.x, c.y, c.z, 1.0f + d);
            q.normalize();
            return q;
        }

        Vector3 unit(const Vector3 &v, const Vector3 &fallback)
        {
            const float l = v.length();
            return l > 1e-5f ? v * (1.0f / l) : fallback;
        }
    }

    constexpr size_t kJointBytes = sizeof(HingeJoint) > sizeof(BallJoint) ? sizeof(HingeJoint) : sizeof(BallJoint);
    struct Character::Ragdoll
    {
        alignas(Body) unsigned char bodyMem[kPartCount][sizeof(Body)];
        alignas(8) unsigned char jointMem[kJointCount][kJointBytes];
        Body *body[kPartCount];
        ::pip3D::Joint *joint[kJointCount];
        Quaternion off[kPartCount];
        Vector3 rootAt;
        Quaternion keep[JointCount];
        int8_t partOf[JointCount];
    };

    Character::Ragdoll *Character::makeRagdoll()
    {
        void *mem = memAlloc(sizeof(Ragdoll), 8);
        if (!mem)
            return nullptr;
        Ragdoll *r = new (mem) Ragdoll;
        for (int i = 0; i < kPartCount; ++i)
            r->body[i] = new (r->bodyMem[i]) Body(BodyType::Dynamic);
        for (int i = 0; i < kJointCount; ++i)
            r->joint[i] = nullptr;
        return r;
    }

    void Character::freeRagdoll(Ragdoll *r)
    {
        if (!r)
            return;
        for (Body *b : r->body)
            b->~Body();
        r->~Ragdoll();
        memFree(r);
    }

    void Character::ragdoll(const Vector3 &push, const Vector3 &at)
    {
        if (rag_ || !phys_)
            return;
        Ragdoll *r = makeRagdoll();
        if (!r)
            return;
        Skeleton &sk = body_->skeleton();
        const AffineMatrix &w = body_->world();
        const Quaternion wq = fromMatrix(w);
        const auto at3 = [&](int b) { return w.transformPoint(sk.bonePos(b)); };
        const auto rot3 = [&](int b) { return wq * sk.boneRot(b); };

        float sy, cy;
        fastSinCos(bodyYaw_ * kDegToRad, sy, cy);
        const Vector3 fwd(sy, 0.0f, cy), up(0.0f, 1.0f, 0.0f);
        const Quaternion yaw = fromAxisAngle(up, bodyYaw_ * kDegToRad);

        for (int b = 0; b < JointCount; ++b)
        {
            r->keep[b] = sk.rotation(b);
            r->partOf[b] = -1;
        }
        for (int i = 0; i < kPartCount; ++i)
        {
            const PartDef &d = kParts[i];
            const Vector3 p0 = at3(d.bone);
            Vector3 c;
            Quaternion q;
            Body *body = r->body[i];
            if (d.shape == kBox)
            {
                const Vector3 top = at3(d.tip);
                const Vector3 axis = i == 0 ? up : unit(top - p0, up);
                q = fromTo(up, axis) * yaw;
                const float h = i == 0 ? 0.2f : (top - p0).length();
                c = i == 0 ? p0 + up * 0.02f : (p0 + top) * 0.5f;
                body->setBox(i == 0 ? 0.32f : 0.34f, h, 0.2f);
            }
            else if (d.shape == kBall)
            {
                const Vector3 axis = unit(p0 - at3(Neck), up);
                q = yaw;
                c = p0 + axis * 0.09f;
                body->setSphere(d.radius);
            }
            else
            {
                Vector3 tip = at3(d.tip);
                const Vector3 axis = unit(tip - p0, -up);
                if (d.tip == HandL || d.tip == HandR)
                    tip += axis * 0.08f;
                q = fromTo(up, axis);
                c = (p0 + tip) * 0.5f;
                body->setCapsule(d.radius, (tip - p0).length() + d.radius);
            }
            body->setPosition(c);
            body->setRotation(q);
            body->setMass(d.mass);
            body->setDamping(0.05f, 0.4f);
            body->setLayer(kCharacterLayer);
            body->setMask(~(1u << kCharacterLayer));
            body->setVelocity(vel_);
            body->setSpin(Vector3());
            r->off[i] = q.conjugate() * rot3(d.bone);
            r->partOf[d.bone] = static_cast<int8_t>(i);
            if (i == 0)
                r->rootAt = q.conjugate().rotate(p0 - c);
        }

        if (proxy_)
            phys_->remove(proxy_);
        for (int i = 0; i < kPartCount; ++i)
            phys_->add(r->body[i]);
        for (int i = 0; i < kJointCount; ++i)
        {
            const JointDef &d = kJoints[i];
            const Vector3 pivot = at3(d.pivot);
            ::pip3D::Joint *j;
            if (d.hinge)
            {
                const PartDef &child = kParts[d.b];
                const Vector3 dir = unit(at3(child.tip) - at3(child.bone), child.shape == kBox || child.shape == kBall ? up : -up);
                HingeJoint *h = new (r->jointMem[i]) HingeJoint(r->body[d.a], r->body[d.b], pivot, unit(dir.cross(fwd), up.cross(fwd)));
                h->setLimits(d.lo, d.hi);
                j = h;
            }
            else
                j = new (r->jointMem[i]) BallJoint(r->body[d.a], r->body[d.b], pivot);
            r->joint[i] = j;
            phys_->add(j);
        }

        if (push.lengthSquared() > 0.0f)
        {
            int best = 0;
            float bd = 1e30f;
            for (int i = 0; i < kPartCount; ++i)
            {
                const float dd = (r->body[i]->position() - at).lengthSquared();
                if (dd < bd)
                    bd = dd, best = i;
            }
            r->body[best]->applyImpulse(push, at);
        }
        body_->animator().setSpeed(0.0f);
        body_->overlay().setSpeed(0.0f);
        vel_ = Vector3();
        grounded_ = false;
        rag_ = r;
    }

    void Character::revive()
    {
        Ragdoll *r = rag_;
        if (!r)
            return;
        rag_ = nullptr;
        Vector3 c;
        Quaternion q;
        r->body[0]->pose(c, q);
        for (::pip3D::Joint *&j : r->joint)
            if (j)
            {
                if (phys_)
                    phys_->remove(j);
                j->~Joint();
                j = nullptr;
            }
        for (Body *b : r->body)
            if (b->world())
                b->world()->remove(b);
        freeRagdoll(r);
        if (phys_ && proxy_)
            phys_->add(proxy_);
        body_->animator().setSpeed(1.0f);
        body_->overlay().setSpeed(1.0f);
        body_->skeleton().reset();
        teleport(Vector3(c.x, c.y - 0.9f > floorY() ? c.y - 0.9f : floorY(), c.z));
    }

    void Character::poseRagdoll()
    {
        Ragdoll &r = *rag_;
        Vector3 c[kPartCount];
        Quaternion q[kPartCount];
        for (int i = 0; i < kPartCount; ++i)
            r.body[i]->pose(c[i], q[i]);

        const Vector3 root = c[0] + q[0].rotate(r.rootAt);
        setPosition(Vector3(root.x, root.y - 0.9f, root.z));
        const AffineMatrix &w = body_->world();
        const Quaternion qi = fromMatrix(w).conjugate();

        Skeleton &sk = body_->skeleton();
        Pose &pose = sk.pose();
        Quaternion rig[JointCount];
        for (int b = 0; b < sk.count() && b < JointCount; ++b)
        {
            const int parent = sk.bone(b).parent;
            const int part = r.partOf[b];
            if (part < 0)
            {
                pose.q[b] = r.keep[b];
                rig[b] = parent < 0 ? r.keep[b] : rig[parent] * r.keep[b];
                continue;
            }
            rig[b] = qi * (q[part] * r.off[part]);
            if (parent < 0)
            {
                pose.q[b] = rig[b];
                pose.pos[b] = qi.rotate(root - w.pos);
            }
            else
                pose.q[b] = rig[parent].conjugate() * rig[b];
        }
    }
}
