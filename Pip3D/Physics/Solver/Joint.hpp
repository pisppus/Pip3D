#pragma once

#include "Physics/Body/Body.hpp"

namespace pip3D
{
    namespace detail
    {
        struct Step;
    }

    class Joint
    {
    public:
        virtual ~Joint();
        Joint(const Joint &) = delete;
        Joint &operator=(const Joint &) = delete;

        Body *bodyA() const { return a_; }
        Body *bodyB() const { return b_; }
        void setBreakForce(float newtons) { breakForce_ = newtons; }
        bool broken() const { return flags_ & kBroken; }
        void setCollide(bool collide);
        float force() const { return force_; }

    protected:
        Joint(Body *a, Body *b);
        void anchor(const Vector3 &pivot);
        Vector3 localAxis(const Body *b, const Vector3 &axis) const;

        virtual void warm() = 0;
        virtual void solve(const detail::Step &s, bool bias) = 0;
        virtual float impulse() const = 0;

        enum : uint8_t
        {
            kBroken = 1,
            kCollide = 2,
            kLimit = 4,
            kMotor = 8,
            kSpring = 16
        };

        Body *a_, *b_;
        Joint *nextA_ = nullptr, *nextB_ = nullptr;
        PhysicsWorld *world_ = nullptr;
        Vector3 la_, lb_;
        float breakForce_ = 0.0f;
        float force_ = 0.0f;
        uint8_t flags_ = 0;

    private:
        friend class PhysicsWorld;
        friend struct detail::Phys;
        void link();
        void unlink();
    };

    class BallJoint : public Joint
    {
    public:
        BallJoint(Body *a, Body *b, const Vector3 &pivot);

    private:
        void warm() override;
        void solve(const detail::Step &s, bool bias) override;
        float impulse() const override { return p_.length(); }
        Vector3 p_;
    };

    class HingeJoint : public Joint
    {
    public:
        HingeJoint(Body *a, Body *b, const Vector3 &pivot, const Vector3 &axis);
        void setLimits(float minDeg, float maxDeg);
        void setMotor(float speedDeg, float maxTorque);
        void setSpring(float hertz, float damping = 0.5f);
        void clear();
        float angle() const;
        float speed() const;

    private:
        void warm() override;
        void solve(const detail::Step &s, bool bias) override;
        float impulse() const override { return p_.length(); }
        Vector3 axA_, axB_, refA_, refB_;
        Vector3 p_;
        float pa_[2] = {};
        float lower_ = 0.0f, upper_ = 0.0f, motor_ = 0.0f, maxTorque_ = 0.0f, hz_ = 0.0f, zeta_ = 0.0f;
        float pm_ = 0.0f, pl_ = 0.0f, pu_ = 0.0f, ps_ = 0.0f;
    };

    class SliderJoint : public Joint
    {
    public:
        SliderJoint(Body *a, Body *b, const Vector3 &axis);
        void setLimits(float min, float max);
        void setMotor(float speed, float maxForce);
        void setSpring(float hertz, float damping = 0.5f);
        void clear();
        float offset() const;
        float speed() const;

    private:
        void warm() override;
        void solve(const detail::Step &s, bool bias) override;
        float impulse() const override { return sqrtf(pl2_[0] * pl2_[0] + pl2_[1] * pl2_[1]); }
        Vector3 axA_, refA_;
        Quaternion rel_;
        Vector3 pa_;
        float pl2_[2] = {};
        float lower_ = 0.0f, upper_ = 0.0f, motor_ = 0.0f, maxForce_ = 0.0f, hz_ = 0.0f, zeta_ = 0.0f;
        float pm_ = 0.0f, pl_ = 0.0f, pu_ = 0.0f, ps_ = 0.0f;
    };

    class FixedJoint : public Joint
    {
    public:
        FixedJoint(Body *a, Body *b);

    private:
        void warm() override;
        void solve(const detail::Step &s, bool bias) override;
        float impulse() const override { return p_.length(); }
        Quaternion rel_;
        Vector3 p_, pa_;
    };

    class DistanceJoint : public Joint
    {
    public:
        DistanceJoint(Body *a, Body *b, const Vector3 &pivotA, const Vector3 &pivotB);
        void setLength(float min, float max);
        void setLength(float length) { setLength(length, length); }
        void setSpring(float hertz, float damping = 0.5f);
        float length() const;

    private:
        void warm() override;
        void solve(const detail::Step &s, bool bias) override;
        float impulse() const override;
        float min_, max_, rest_;
        float hz_ = 0.0f, zeta_ = 0.0f;
        float p_ = 0.0f, pl_ = 0.0f, pu_ = 0.0f;
    };
}
