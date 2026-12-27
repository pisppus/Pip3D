// Weapon - the revolver in the hand of the visitor:
// six rounds, recoil, reload and the sway of a walking arm.

#pragma once

#include "../Data/Weapon.hpp"
#include "Effects.hpp"

namespace mansion
{
    class Weapon
    {
    public:
        static constexpr int kRounds = 6;

        void build()
        {
            parts_[kGun] = baked(new WeaponGun(weapon::kGunSize), Vector3());
            parts_[kDrum] = baked(new WeaponDrum(weapon::kDrumSize), Vector3());
            parts_[kHammer] = baked(new WeaponHammer(weapon::kHammerSize), Vector3());
            parts_[kArm] = baked(new WeaponArm(weapon::kArmSize), Vector3());
        }

        void pull() { want_ = maxf(reload_, 0.0f) + 0.45f; }

        bool fire()
        {
            if (want_ <= 0.0f || cool_ > 0.0f || reload_ > 0.0f)
                return false;
            if (!rounds_)
            {
                startReload();
                pull();
                return false;
            }
            want_ = 0.0f;
            --rounds_;
            cool_ = 0.28f;
            kick_ = 1.0f;
            turn_ += 60.0f;
            return true;
        }

        void startReload()
        {
            if (reload_ <= 0.0f && rounds_ < kRounds)
                reload_ = kReload;
        }

        void update(float dt, float blocked)
        {
            cool_ -= dt;
            want_ -= dt;
            if (!rounds_ && cool_ < -0.25f)
                startReload();
            kick_ = ease(kick_, 0.0f, 9.0f, dt);
            drum_ = ease(drum_, turn_, 16.0f, dt);
            wall_ = ease(wall_, blocked, 8.0f, dt);
            if (reload_ > 0.0f)
            {
                reload_ -= dt;
                turn_ += 420.0f * dt * (reload_ > 0.35f && reload_ < kReload - 0.3f ? 1.0f : 0.0f);
                if (reload_ <= 0.0f)
                    rounds_ = kRounds;
            }
        }

        void place(const Camera &cam, const Player &player)
        {
            const float t = reload_ > 0.0f ? reload_ / kReload : 0.0f;
            const float tip = reload_ > 0.0f ? smooth01(minf(1.0f, minf(t, 1.0f - t) * 5.0f)) : 0.0f;
            float s, c, s2, c2;
            fastSinCos(player.stride * 2.0f * kPi, s, c);
            fastSinCos(player.stride * 4.0f * kPi, s2, c2);
            const float walk = player.moving();
            const Vector3 f = cam.forward(), rt = cam.right(), up = rt.cross(f);
            const Vector3 off(s * 0.007f * walk - player.sway * 0.004f, -absf(c) * 0.007f * walk - player.dip * 0.18f - tip * 0.05f - wall_ * 0.05f,
                              -kick_ * 0.055f - wall_ * 0.16f);
            const Vector3 base = cam.eye + rt * off.x + up * off.y + f * off.z;
            AffineMatrix basis;
            const Vector3 axes[3] = {rt, up, f * -1.0f};
            for (int i = 0; i < 3; ++i)
            {
                basis.m[i * 3] = axes[i].x;
                basis.m[i * 3 + 1] = axes[i].y;
                basis.m[i * 3 + 2] = axes[i].z;
            }
            const Quaternion view = fromMatrix(basis);
            const Quaternion tilt = fromEuler((kick_ * 17.0f - tip * 34.0f + wall_ * 22.0f + s2 * 0.4f * walk) * kDegToRad,
                                              (-player.sway * 1.3f + tip * 14.0f) * kDegToRad, (tip * 26.0f - player.sway * 1.2f) * kDegToRad);
            hold_ = view * tilt;
            origin_ = base + view.rotate(kGrip - tilt.rotate(kGrip));
            put(kGun, weapon::kGunAt, Quaternion());
            put(kArm, weapon::kArmAt, Quaternion());
            put(kDrum, weapon::kDrumAt, fromEuler(0.0f, 0.0f, drum_ * kDegToRad));
            put(kHammer, weapon::kHammerAt, fromEuler((cool_ > 0.2f ? -32.0f : 0.0f) * kDegToRad, 0.0f, 0.0f));
        }

        Vector3 muzzle() const { return origin_ + hold_.rotate(kMuzzle); }

        void draw(Renderer &r) const
        {
            for (MeshInstance *m : parts_)
                if (m)
                    r.draw(m);
        }

    private:
        enum Part : uint8_t
        {
            kGun,
            kDrum,
            kHammer,
            kArm,
            kParts
        };
        static constexpr float kReload = 1.3f;
        static constexpr Vector3 kMuzzle{0.102f, -0.10f, -0.57f};
        static constexpr Vector3 kGrip{0.115f, -0.17f, -0.30f};

        void put(Part p, const Vector3 &at, const Quaternion &spin) { parts_[p]->setTransform(origin_ + hold_.rotate(at), hold_ * spin, Vector3(1.0f, 1.0f, 1.0f)); }

        MeshInstance *parts_[kParts] = {};
        Quaternion hold_;
        Vector3 origin_;
        float cool_ = 0.0f, kick_ = 0.0f, reload_ = 0.0f, turn_ = 0.0f, drum_ = 0.0f, wall_ = 0.0f, want_ = 0.0f;
        int rounds_ = kRounds;
    };
}
