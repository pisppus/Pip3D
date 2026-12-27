// Player - a walking body in the physics world:
// steps, jumps, crouching and the soft motion of the eyes.

#pragma once

#include "Input.hpp"

namespace mansion
{
    inline constexpr uint8_t kPropLayer = 1, kDoorLayer = 2, kLightLayer = 3, kPlayerLayer = 31;
    inline constexpr uint32_t kWorldMask = ~(1u << kPlayerLayer);
    inline constexpr uint32_t kWalkMask = kWorldMask & ~(1u << kDoorLayer);

    inline float ease(float from, float to, float rate, float dt)
    {
        const float k = rate * dt;
        return from + (to - from) * (k / (1.0f + k));
    }

    class Player
    {
    public:
        static constexpr float kRadius = 0.27f, kHeight = 1.75f, kStep = 0.36f;

        Vector3 feet, velocity;
        float yaw = 180.0f, pitch = 0.0f;
        float stride = 0.0f, sway = 0.0f, dip = 0.0f;
        bool grounded = true;

        void spawn(PhysicsWorld &world, const Vector3 &at)
        {
            world_ = &world;
            feet = at;
            body_.setCapsule(kRadius, 1.5f);
            body_.setLayer(kPlayerLayer);
            body_.setPosition(Vector3(at.x, at.y + 0.85f, at.z));
            world.add(&body_);
            eyeY_ = at.y + kEye;
        }

        void teleport(const Vector3 &at)
        {
            feet = at;
            velocity = Vector3();
            eyeY_ = at.y + kEye;
        }

        void update(const Input &in, float dt)
        {
            yaw += in.turn;
            pitch = clamp(pitch + in.tilt, -85.0f, 85.0f);
            sway = ease(sway, clamp(in.turn * 0.35f, -4.0f, 4.0f), 9.0f, dt);

            float s, c;
            fastSinCos(yaw * kDegToRad, s, c);
            Vector3 wish(s * in.forward - c * in.right, 0.0f, c * in.forward + s * in.right);
            const float len = wish.lengthSquared();
            if (len > 1.0f)
                wish *= fastInvSqrt(len);
            const float speed = in.crouch ? 1.2f : (in.run ? 4.4f : 2.5f);
            velocity.x = ease(velocity.x, wish.x * speed, grounded ? 12.0f : 2.0f, dt);
            velocity.z = ease(velocity.z, wish.z * speed, grounded ? 12.0f : 2.0f, dt);
            if (in.jump && grounded)
            {
                velocity.y = 3.9f;
                grounded = false;
            }
            crouch_ = ease(crouch_, in.crouch ? 0.65f : 0.0f, 10.0f, dt);

            const float go = sqrtf(velocity.x * velocity.x + velocity.z * velocity.z);
            const int parts = 1 + static_cast<int>(go * dt / 0.12f);
            for (int i = 0; i < parts; ++i)
                move(dt / static_cast<float>(parts));
            body_.moveTo(Vector3(feet.x, feet.y + 0.85f, feet.z), Quaternion());

            if (grounded && go > 0.3f)
                stride += go * dt * (in.run ? 0.62f : 0.72f);
            move_ = ease(move_, grounded ? clamp(go / 2.5f, 0.0f, 1.4f) : 0.0f, 8.0f, dt);
            dip = ease(dip, 0.0f, 9.0f, dt);
            const float want = feet.y + kEye;
            eyeY_ = absf(want - eyeY_) > 1.2f ? want : ease(eyeY_, want, grounded ? 16.0f : 60.0f, dt);
        }

        float moving() const { return move_; }

        void press(const Vector3 &normal, float depth)
        {
            feet += normal * depth;
            const float into = velocity.x * normal.x + velocity.z * normal.z;
            if (into < 0.0f)
                velocity -= normal * into;
        }

        Vector3 eye() const
        {
            return Vector3(feet.x, eyeY_ - crouch_ - dip, feet.z);
        }

    private:
        static constexpr float kEye = 1.64f;

        void move(float h)
        {
            Vector3 p = feet;
            p.x += velocity.x * h;
            p.z += velocity.z * h;
            const Vector3 out = world_->pushOut(Vector3(p.x, p.y + kStep, p.z), kRadius, kHeight - kStep, kWalkMask);
            p.x += out.x;
            p.z += out.z;
            const float l = out.x * out.x + out.z * out.z;
            if (l > 1e-8f)
            {
                const float k = fastInvSqrt(l), nx = out.x * k, nz = out.z * k;
                const float into = velocity.x * nx + velocity.z * nz;
                if (into < 0.0f)
                {
                    velocity.x -= nx * into;
                    velocity.z -= nz * into;
                }
            }

            velocity.y -= 12.0f * h;
            p.y += velocity.y * h;
            float floor = -1e9f;
            const float from = feet.y + kStep + 0.15f;
            constexpr float kR = kRadius * 0.6f;
            static constexpr float kOff[5][2] = {{0.0f, 0.0f}, {kR, 0.0f}, {-kR, 0.0f}, {0.0f, kR}, {0.0f, -kR}};
            for (const auto &o : kOff)
            {
                RaycastHit hit;
                if (world_->raycast(Ray(Vector3(p.x + o[0], from, p.z + o[1]), Vector3(1e-4f, -1.0f, 1e-4f)), hit, 3.0f, kWalkMask) &&
                    hit.distance > 0.001f && hit.point.y > floor)
                    floor = hit.point.y;
            }
            const float reach = grounded ? kStep : 0.0f;
            if (velocity.y <= 0.0f && p.y <= floor + reach)
            {
                if (!grounded && velocity.y < -2.5f)
                    dip = clamp(-velocity.y * 0.028f, 0.0f, 0.3f);
                p.y = floor;
                velocity.y = 0.0f;
                grounded = true;
            }
            else
                grounded = false;
            feet = p;
        }

        PhysicsWorld *world_ = nullptr;
        Body body_{Kinematic, Vector3()};
        float eyeY_ = 0.0f, crouch_ = 0.0f, move_ = 0.0f;
    };
}
