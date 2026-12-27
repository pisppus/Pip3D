#pragma once

#include "Physics/World.hpp"
#include "Math/Color.hpp"

namespace pip3D
{
    class Mesh;
    enum Material : uint8_t
    {
        Glass,
        Wood,
        Stone
    };

    class Debris : private CopySource
    {
    public:
        explicit Debris(int capacity = 48);
        ~Debris();
        Debris(const Debris &) = delete;
        Debris &operator=(const Debris &) = delete;

        void setWorld(PhysicsWorld *world) { world_ = world; }

        bool add(Body *body, Material material, const Color &color, float speed = 4.0f);
        void hit(const Hit &h);
        void shatter(Body *body, const Vector3 &at, const Vector3 &push);
        void burst(const Vector3 &center, const Vector3 &size, const Quaternion &rotation, Material material, const Color &color,
                   const Vector3 &at, const Vector3 &push);

        void update(float dt);
        template <class R>
        void render(R &r) const
        {
            if (count_)
                r.draw(static_cast<const CopySource &>(*this));
        }

        int count() const { return count_; }
        void clear()
        {
            count_ = 0;
            targetCount_ = 0;
        }

    private:
        static constexpr float kFade = 0.6f;
        struct Piece
        {
            Vector3 p, v, w, size;
            Quaternion q;
            float life;
            Color color;
            uint8_t shape;
            uint8_t rest;
        };
        static_assert(sizeof(Piece) <= 72, "Piece grew");
        struct Target
        {
            Body *body;
            float speed;
            Color color;
            Material material;
            bool broken;
            Vector3 at, push;
        };

        static Mesh *shape(int i);
        int copies() const override { return count_; }
        bool copy(int i, Copy &out) const override;
        Piece &spawn();
        float rnd();
        void piece(int shape, const Vector3 &pos, const Quaternion &q, const Vector3 &size, const Color &color, const Vector3 &v, float life);

        Piece *pieces_ = nullptr;
        uint16_t cap_ = 0, count_ = 0;
        Target *targets_ = nullptr;
        uint8_t targetCount_ = 0, targetCap_ = 0;
        PhysicsWorld *world_ = nullptr;
        uint32_t seed_ = 0x9E3779B9u;
    };
}
