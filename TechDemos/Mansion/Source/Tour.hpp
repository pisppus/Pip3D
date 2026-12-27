// Tour - a flight of the camera through the whole house along a closed spline.

#pragma once

#include <cmath>

#include "House.hpp"

namespace mansion
{
    struct Stop
    {
        float x, y, z;
        float lookX, lookY, lookZ;
    };

    inline constexpr Stop kTour[] = {
        {-6.2f, 1.65f, 1.0f, -15.0f, 1.5f, 0.6f},
        {-7.6f, 1.65f, 1.0f, -18.0f, 1.4f, 0.6f},
        {-9.2f, 1.65f, 1.4f, -19.0f, 1.3f, 0.6f},
        {-11.2f, 1.65f, 2.6f, -19.0f, 1.3f, 0.0f},
        {-13.2f, 1.65f, 3.0f, -18.0f, 1.5f, -3.0f},
        {-14.0f, 1.65f, 1.6f, -14.0f, 1.7f, -6.0f},
        {-13.6f, 1.65f, -0.6f, -8.0f, 1.6f, -6.0f},
        {-12.4f, 1.65f, -2.6f, -6.0f, 1.4f, 0.0f},
        {-10.6f, 1.65f, -2.7f, -7.5f, 1.4f, 5.0f},
        {-9.2f, 1.65f, -1.8f, -8.0f, 1.5f, 6.0f},
        {-8.9f, 1.65f, -0.4f, -3.0f, 1.6f, 5.0f},
        {-8.6f, 1.65f, 0.7f, 2.0f, 1.7f, 1.5f},
        {-7.4f, 1.65f, 1.0f, 6.0f, 1.8f, 1.0f},
        {-6.0f, 1.65f, 1.0f, 7.0f, 2.0f, -1.0f},
        {-4.6f, 1.65f, 0.6f, 4.0f, 2.4f, -6.0f},
        {-3.8f, 1.65f, -0.8f, -2.0f, 1.8f, -10.0f},
        {-3.7f, 1.65f, -2.6f, -2.4f, 1.5f, -9.0f},
        {-3.6f, 1.65f, -4.4f, 0.0f, 1.2f, -8.0f},
        {-3.0f, 1.65f, -5.7f, 3.0f, 0.9f, -6.0f},
        {-1.9f, 1.65f, -5.85f, 4.0f, 0.5f, -5.6f},
        {-0.8f, 1.65f, -5.85f, 4.0f, -0.2f, -3.0f},
        {-0.1f, 1.55f, -5.4f, 2.0f, -1.2f, 0.0f},
        {0.0f, 0.95f, -4.4f, 0.0f, -1.6f, 3.0f},
        {0.0f, 0.2f, -3.4f, 0.0f, -1.9f, 4.0f},
        {0.0f, -0.65f, -2.4f, 0.0f, -2.0f, 5.0f},
        {0.0f, -1.45f, -1.4f, 0.2f, -2.1f, 6.0f},
        {0.1f, -1.75f, -0.2f, -0.6f, -2.0f, 6.0f},
        {0.6f, -1.75f, 1.2f, -2.0f, -2.0f, 5.0f},
        {1.1f, -1.75f, 2.7f, -5.0f, -2.0f, 4.0f},
        {1.15f, -1.75f, 4.3f, -6.0f, -1.9f, 3.0f},
        {0.7f, -1.75f, 5.7f, -5.0f, -1.9f, 0.0f},
        {-0.5f, -1.75f, 6.0f, -1.0f, -1.9f, -3.0f},
        {-1.1f, -1.75f, 4.8f, 2.0f, -1.8f, -4.0f},
        {-1.0f, -1.75f, 3.0f, 4.0f, -1.7f, -3.0f},
        {-0.5f, -1.75f, 1.2f, 1.0f, -1.0f, -7.0f},
        {0.0f, -1.7f, -0.2f, 0.0f, 0.2f, -8.0f},
        {0.0f, -1.35f, -1.4f, 0.0f, 0.9f, -9.0f},
        {0.0f, -0.6f, -2.4f, 0.0f, 1.4f, -10.0f},
        {0.0f, 0.25f, -3.4f, -0.5f, 1.6f, -11.0f},
        {0.0f, 1.05f, -4.4f, -3.0f, 1.7f, -10.0f},
        {-0.2f, 1.55f, -5.3f, -6.0f, 1.7f, -7.0f},
        {-0.9f, 1.65f, -5.85f, -8.0f, 1.7f, -4.8f},
        {-2.0f, 1.65f, -5.85f, -9.0f, 1.7f, -2.0f},
        {-3.1f, 1.65f, -5.5f, -7.0f, 1.8f, 2.0f},
        {-3.6f, 1.65f, -4.2f, -4.0f, 2.0f, 8.0f},
        {-3.7f, 1.65f, -2.4f, 0.0f, 2.2f, 8.0f},
        {-3.7f, 1.65f, -0.6f, 4.0f, 2.2f, 6.0f},
        {-2.6f, 1.65f, 1.0f, 8.0f, 2.0f, 2.5f},
        {-0.4f, 1.65f, 1.5f, 11.0f, 1.7f, 1.0f},
        {2.2f, 1.65f, 1.1f, 13.0f, 1.6f, 1.0f},
        {4.6f, 1.65f, 1.0f, 15.0f, 1.5f, 1.0f},
        {6.0f, 1.65f, 1.0f, 17.0f, 1.4f, 1.0f},
        {7.4f, 1.65f, 1.0f, 18.0f, 1.3f, 1.0f},
        {8.8f, 1.65f, 1.2f, 18.0f, 1.4f, 0.2f},
        {10.6f, 1.65f, 1.7f, 18.0f, 1.4f, -0.6f},
        {12.6f, 1.65f, 1.9f, 18.5f, 1.4f, 0.4f},
        {14.2f, 1.65f, 2.3f, 17.0f, 1.5f, 6.0f},
        {14.7f, 1.65f, 3.4f, 13.0f, 1.5f, 9.0f},
        {13.8f, 1.65f, 4.3f, 8.5f, 1.4f, 6.0f},
        {12.2f, 1.65f, 4.1f, 8.0f, 1.3f, 0.5f},
        {10.9f, 1.65f, 3.2f, 9.0f, 1.2f, -3.5f},
        {9.8f, 1.65f, 2.0f, 5.0f, 1.6f, -2.0f},
        {8.7f, 1.65f, 1.2f, -2.0f, 1.8f, 0.0f},
        {7.4f, 1.65f, 1.0f, -5.0f, 2.0f, 0.5f},
        {6.0f, 1.65f, 1.0f, -6.0f, 2.3f, 0.0f},
        {5.0f, 1.65f, 1.1f, -6.0f, 2.6f, -1.5f},
        {4.0f, 1.65f, 1.7f, -5.0f, 3.0f, -4.5f},
        {3.2f, 1.65f, 2.8f, -3.6f, 3.3f, -7.0f},
        {2.4f, 1.65f, 4.0f, -2.0f, 3.4f, -8.0f},
        {1.4f, 1.65f, 4.7f, -0.8f, 3.5f, -8.5f},
        {0.5f, 1.65f, 4.3f, 0.0f, 3.5f, -9.0f},
        {0.1f, 1.65f, 3.1f, 0.0f, 3.5f, -9.0f},
        {0.0f, 1.65f, 1.7f, 0.0f, 3.5f, -9.5f},
        {0.0f, 1.65f, 0.5f, 0.0f, 3.5f, -10.0f},
        {0.0f, 1.7f, -0.7f, 0.0f, 3.6f, -10.0f},
        {0.0f, 2.0f, -1.9f, 0.0f, 3.7f, -10.5f},
        {0.0f, 2.65f, -3.0f, 0.0f, 4.1f, -11.0f},
        {0.0f, 3.3f, -4.0f, 0.4f, 4.4f, -11.0f},
        {0.0f, 3.95f, -5.0f, 2.0f, 4.6f, -11.0f},
        {0.1f, 4.05f, -6.3f, 6.0f, 5.0f, -11.0f},
        {0.8f, 4.1f, -7.7f, 9.0f, 5.4f, -9.0f},
        {2.2f, 4.65f, -8.1f, 10.0f, 5.8f, -7.0f},
        {3.2f, 5.25f, -8.1f, 11.0f, 5.9f, -4.0f},
        {4.3f, 5.8f, -8.0f, 11.0f, 5.9f, 0.0f},
        {5.6f, 5.85f, -7.4f, 7.5f, 5.7f, 4.0f},
        {6.0f, 5.85f, -6.0f, 5.0f, 5.4f, 6.0f},
        {6.05f, 5.88f, -4.4f, 2.6f, 5.3f, 6.0f},
        {6.0f, 5.95f, -2.8f, 0.4f, 5.4f, 4.5f},
        {6.0f, 6.06f, -1.4f, -1.0f, 5.4f, 2.6f},
        {5.7f, 6.18f, 0.1f, -2.0f, 5.3f, 0.8f},
        {4.85f, 6.22f, 1.2f, -3.0f, 5.1f, -1.0f},
        {3.85f, 6.1f, 2.1f, -3.0f, 4.6f, -3.5f},
        {2.8f, 5.75f, 3.0f, -2.6f, 4.2f, -6.0f},
        {1.6f, 5.2f, 3.6f, -2.2f, 3.7f, -8.0f},
        {0.3f, 4.5f, 3.8f, -2.6f, 3.1f, -8.5f},
        {-1.0f, 3.7f, 3.5f, -4.0f, 2.7f, -8.0f},
        {-2.2f, 2.95f, 2.8f, -7.0f, 2.3f, -6.0f},
        {-3.4f, 2.3f, 1.9f, -11.0f, 1.9f, -3.0f},
        {-4.7f, 1.85f, 1.25f, -13.0f, 1.6f, -0.6f},
    };

    class Tour
    {
    public:
        bool running() const { return on_; }

        void start(const Vector3 &eye, float yaw, float pitch)
        {
            float best = 1e9f;
            for (int i = 0; i < kCount; ++i)
            {
                const Vector3 d = Vector3(kTour[i].x, kTour[i].y, kTour[i].z) - eye;
                const float far = d.x * d.x + d.z * d.z + d.y * d.y * 9.0f;
                if (far < best)
                {
                    best = far;
                    leg_ = i;
                }
            }
            t_ = pace_ = 0.0f;
            const Vector3 look = along(1, 0.0f) - along(0, 0.0f);
            eyeOff_ = eye - along(0, 0.0f);
            yawOff_ = turn(yaw - yawOf(look));
            pitchOff_ = pitch - pitchOf(look);
            ease_ = 1.0f;
            blend_ = maxf(kEase, eyeOff_.length() / kSpeed);
            on_ = true;
        }
        void stop() { on_ = false; }

        void update(float dt, House &house, Vector3 &eye, float &yaw, float &pitch)
        {
            advance(dt);
            ease_ = maxf(ease_ - dt / blend_, 0.0f);
            const float k = smooth01(ease_);
            const Vector3 at = along(0, t_), look = along(1, t_) - at;
            eye = at + eyeOff_ * k;
            yaw = yawOf(look) + yawOff_ * k;
            pitch = pitchOf(look) + pitchOff_ * k;

            for (Door &door : house.doors)
            {
                const float away = (door.at() - eye).lengthSquared();
                if (door.opened() ? away > 30.0f : away < 16.0f)
                    door.use(eye);
            }
        }

    private:
        static constexpr int kCount = sizeof(kTour) / sizeof(kTour[0]);
        static constexpr float kSpeed = 1.45f, kTurn = 34.0f;
        static constexpr float kEase = 2.5f;

        static float yawOf(const Vector3 &v) { return std::atan2(v.x, v.z) * kRadToDeg; }
        static float pitchOf(const Vector3 &v) { return std::atan2(v.y, std::sqrt(v.x * v.x + v.z * v.z)) * kRadToDeg; }
        static float turn(float d) { return d - 360.0f * std::floor((d + 180.0f) / 360.0f); }

        Vector3 along(int what, float t) const
        {
            const float u = 1.0f - t;
            const float w[4] = {u * u * u, (3.0f * t - 6.0f) * t * t + 4.0f, (3.0f * u - 6.0f) * u * u + 4.0f, t * t * t};
            Vector3 p;
            for (int i = 0; i < 4; ++i)
            {
                const Stop &s = kTour[(leg_ + i + kCount - 1) % kCount];
                p += (what ? Vector3(s.lookX, s.lookY, s.lookZ) : Vector3(s.x, s.y, s.z)) * (w[i] / 6.0f);
            }
            return p;
        }

        void advance(float dt)
        {
            constexpr float kProbe = 0.02f;
            const Vector3 p0 = along(0, t_), p1 = along(0, t_ + kProbe);
            Vector3 a = along(1, t_) - p0, b = along(1, t_ + kProbe) - p1;
            a.normalize();
            b.normalize();
            const float walk = (p1 - p0).length() / (kProbe * kSpeed);
            const float swing = (b - a).length() * kRadToDeg / (kProbe * kTurn);
            const float want = walk / std::sqrt(walk * walk + swing * swing + 1e-6f);
            pace_ += (want - pace_) * (1.0f - std::exp(-dt / 0.45f));
            for (t_ += pace_ * dt / maxf(walk, 0.05f); t_ >= 1.0f; t_ -= 1.0f)
                leg_ = (leg_ + 1) % kCount;
        }

        bool on_ = false;
        int leg_ = 0;
        float t_ = 0.0f, pace_ = 0.0f, ease_ = 0.0f, blend_ = kEase;
        float yawOff_ = 0.0f, pitchOff_ = 0.0f;
        Vector3 eyeOff_;
    };
}
