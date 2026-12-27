// House - the rooms of the mansion with everything that moves in them.
//
// Doors are thin bodies on hinge joints with a spring, the chandelier
// hangs on a rope and falls when the rope is cut, crates and bottles
// break into debris. A room is drawn only when it can be seen,
// clipped to the doorway it is behind.

#pragma once

#include "../Data/CellarRoom.hpp"
#include "../Data/Cubes.hpp"
#include "../Data/HallChandelier.hpp"
#include "../Data/HallDoorLibrary.hpp"
#include "../Data/HallDoorParlour.hpp"
#include "../Data/HallPendulum.hpp"
#include "../Data/HallRoom.hpp"
#include "../Data/Level.hpp"
#include "../Data/LibraryDoorLibrary.hpp"
#include "../Data/LibraryRoom.hpp"
#include "../Data/ParlourDoorParlour.hpp"
#include "../Data/ParlourPendulum.hpp"
#include "../Data/ParlourRoom.hpp"
#include "../Data/Sprites.hpp"
#include "Player.hpp"

namespace mansion
{
    enum Zone : uint8_t
    {
        kHall,
        kLibrary,
        kParlour,
        kCellar,
        kZones
    };

    inline Zone zoneOf(const Vector3 &eye)
    {
        if (eye.x < -7.2f)
            return kLibrary;
        if (eye.x > 7.2f)
            return kParlour;
        const bool nook = absf(eye.x) < 1.45f && eye.z < -1.2f && eye.y < 2.1f && eye.y < (eye.z < -4.9f ? 2.1f : 2.1f + (eye.z + 4.9f) * -0.72f);
        return eye.y < -0.2f || nook ? kCellar : kHall;
    }

    inline MeshInstance *baked(Mesh *mesh, const Vector3 &at)
    {
        mesh->setCastShadows(false);
        MeshInstance *m = new MeshInstance(mesh);
        m->setPosition(at);
        m->setEmissive(true, WHITE, 1.0f, false);
        return m;
    }

    class Door
    {
    public:
        void build(PhysicsWorld &world, MeshInstance *hall, MeshInstance *room, float x, float hingeZ)
        {
            halves_[0] = hall;
            halves_[1] = room;
            at_ = Vector3(x, kH * 0.5f, kZ);
            body_.setPosition(at_);
            body_.setBox(0.06f, kH - 0.06f, 1.16f);
            body_.setMass(12.0f);
            body_.setLayer(kDoorLayer);
            body_.setMask(~1u);
            body_.setDamping(0.05f, 0.9f);
            body_.bind(&pose_);
            world.add(&body_);
            side_ = hingeZ > kZ ? 1.0f : -1.0f;
            hinge_ = new HingeJoint(nullptr, &body_, Vector3(x, kH * 0.5f, hingeZ), Vector3(0.0f, 1.0f, 0.0f));
            rest();
            world.add(hinge_);
        }

        void use(const Vector3 &from)
        {
            body_.wake();
            away_ = 0.0f;
            if (open_)
            {
                rest();
                return;
            }
            open_ = true;
            hinge_->clear();
            hinge_->setLimits(-kMax, kMax);
            hinge_->setMotor((from.x > at_.x ? 125.0f : -125.0f) * side_, 45.0f);
        }

        void push(const Vector3 &impulse, const Vector3 &at) { body_.applyImpulse(impulse, at); }

        void shove(Player &p, float dt)
        {
            const Vector3 leaf = pose_.rotation().rotate(Vector3(0.0f, 0.0f, -side_));
            const Vector3 hinge = pose_.position() - leaf * (kWide * 0.5f);
            Vector3 to(p.feet.x - hinge.x, 0.0f, p.feet.z - hinge.z);
            const float along = clamp(to.x * leaf.x + to.z * leaf.z, 0.0f, kWide);
            to -= Vector3(leaf.x, 0.0f, leaf.z) * along;
            const float d2 = to.lengthSquared();
            const float near = Player::kRadius + 0.06f;
            if (d2 > near * near || d2 < 1e-6f || p.feet.y > 1.0f)
                return;
            const float d = fastSqrt(d2);
            const Vector3 n = to * fastReciprocal(d);
            const float turn = n.x * leaf.z - n.z * leaf.x;
            const float lever = maxf(along, 0.35f);
            const float want = maxf(-(p.velocity.x * n.x + p.velocity.z * n.z), 0.0f) + (near - d) * 4.0f;
            if (absf(turn) > 0.5f)
            {
                touch_ = 0.2f;
                soften(true);
                body_.wake();
                body_.setSpin(Vector3(0.0f, clamp(want * fastReciprocal(lever), 0.0f, 5.0f) * (turn > 0.0f ? -1.0f : 1.0f), 0.0f));
            }
            const float keep = Player::kRadius - 0.07f;
            if (d < keep)
                p.press(n, minf(keep - d, 3.0f * dt));
        }

        void update(const Vector3 &eye, float dt)
        {
            if (open_)
            {
                const float dx = eye.x - at_.x, dz = eye.z - at_.z;
                away_ = dx * dx + dz * dz > kLeave * kLeave ? away_ + dt : 0.0f;
                if (away_ > 0.8f)
                {
                    body_.wake();
                    rest();
                }
            }
            touch_ -= dt;
            if (!open_ && touch_ <= 0.0f && turn_ > 0.0f)
                shut();
            const Quaternion &q = pose_.rotation();
            turn_ = absf(q.y);
            const Vector3 foot = pose_.position() - q.rotate(Vector3(0.0f, kH * 0.5f, 0.0f));
            for (MeshInstance *m : halves_)
                m->setTransform(foot, q, Vector3(1.0f, 1.0f, 1.0f));
        }

        void draw(Renderer &r) const
        {
            for (MeshInstance *m : halves_)
                r.draw(m);
        }

        bool ajar() const { return turn_ > 0.006f; }
        bool opened() const { return open_; }
        const Vector3 &at() const { return at_; }
        const Body *body() const { return &body_; }
        const AffineMatrix &transform() const { return halves_[0]->transform(); }
        Vector3 handle(const Vector3 &eye) const
        {
            const Vector3 side = pose_.rotation().rotate(Vector3(1.0f, 0.0f, 0.0f));
            const Vector3 p = pose_.position() + pose_.rotation().rotate(Vector3(0.0f, 0.97f - kH * 0.5f, -side_ * 0.48f));
            return p + side * ((eye - p).dot(side) > 0.0f ? 0.08f : -0.08f);
        }

    private:
        static constexpr float kLeave = 1.9f;
        static constexpr float kH = 2.4f, kZ = 1.0f, kWide = 1.2f, kMax = 84.0f;

        void rest()
        {
            open_ = false;
            soft_ = true;
            hinge_->clear();
            hinge_->setLimits(-kMax, kMax);
            soften(false);
        }

        void soften(bool on)
        {
            if (open_ || on == soft_)
                return;
            soft_ = on;
            hinge_->setSpring(on ? 0.3f : 0.75f, 1.0f);
        }

        void shut()
        {
            soften(false);
            if (turn_ > 0.012f)
            {
                body_.wake();
                return;
            }
            body_.setSpin(Vector3());
            body_.setVelocity(Vector3());
            body_.setPosition(at_);
            body_.setRotation(Quaternion());
        }

        MeshInstance pose_{nullptr};
        Body body_{Dynamic, Vector3()};
        HingeJoint *hinge_ = nullptr;
        MeshInstance *halves_[2] = {};
        Vector3 at_;
        float side_ = 1.0f, turn_ = 0.0f, away_ = 0.0f, touch_ = 0.0f;
        bool open_ = false, soft_ = false;
    };

    class Chandelier
    {
    public:
        static constexpr float kHook = 0.72f;

        void build(PhysicsWorld &world)
        {
            world_ = &world;
            mesh_ = baked(new HallChandelier(level::kHallChandelierSize), level::kHallChandelierAt);
            lit(true);
            body_.bind(mesh_);
            body_.setHull(new Hull(kShape, 18));
            body_.setMass(60.0f);
            body_.setLayer(kLightLayer);
            body_.setFriction(0.9f);
            body_.setBounce(0.05f);
            body_.setDamping(0.12f, 0.25f);
            link_ = link();
            link_->setCastShadows(false);
            hang();
        }

        void hang()
        {
            if (chain_)
            {
                world_->remove(chain_);
                world_->remove(&body_);
                delete chain_;
            }
            const Vector3 at = level::kHallChandelierAt;
            body_.setPosition(at);
            body_.setRotation(Quaternion());
            body_.setVelocity(Vector3());
            body_.setSpin(Vector3());
            world_->add(&body_);
            const Vector3 hook(at.x, at.y + kHook, at.z), top(at.x, level::kChandelier[0].size + hook.y, at.z);
            chain_ = new Rope(top, hook, 12, 0.03f);
            chain_->setMask(1u << 0);
            chain_->attach(0, nullptr);
            chain_->attach(chain_->count() - 1, &body_);
            chain_->setDamping(0.03f);
            chain_->bind(link_, kLinks, rgb(150, 108, 52), true);
            world_->add(chain_);
            cut_ = crashed_ = false;
            lit(true);
            damage_ = 0;
        }

        void hit(const Vector3 &at, const Vector3 &dir)
        {
            body_.applyImpulse(dir * 85.0f, at);
            if (++damage_ >= 4)
                cut();
        }

        bool shootChain(const Ray &ray)
        {
            if (cut_)
                return false;
            const Vector3 a = chain_->point(0), b = chain_->point(chain_->count() - 1);
            const Vector3 axis = b - a, w = a - ray.origin;
            const Vector3 n = axis.cross(ray.direction);
            const float l = n.lengthSquared();
            if (l < 1e-6f || absf(w.dot(n)) * fastInvSqrt(l) > 0.07f)
                return false;
            const float s = ray.direction.cross(w).dot(n) / l;
            return s > 0.0f && s < 1.0f;
        }

        void cut()
        {
            if (cut_)
                return;
            cut_ = true;
            chain_->detach(0);
            body_.wake();
        }

        bool strike(const Hit &h)
        {
            if (!cut_ || crashed_ || (h.a != &body_ && h.b != &body_) || h.speed < 2.5f)
                return false;
            crashed_ = true;
            lit(false);
            return true;
        }

        void draw(Renderer &r) const { r.draw(mesh_); }
        Vector3 toWorld(const Vector3 &local) const { return mesh_->position() + mesh_->rotation().rotate(local); }
        const Body *body() const { return &body_; }
        MeshInstance *mesh() const { return mesh_; }
        bool crashed() const { return crashed_; }

    private:
        static constexpr int kLinks = 24;
        static constexpr float kR = 1.3f, kD = 0.92f;
        static constexpr Vector3 kShape[18] = {
            {kR, 0.1f, 0.0f}, {kD, 0.1f, kD}, {0.0f, 0.1f, kR}, {-kD, 0.1f, kD}, {-kR, 0.1f, 0.0f}, {-kD, 0.1f, -kD}, {0.0f, 0.1f, -kR}, {kD, 0.1f, -kD}, {kR, -0.1f, 0.0f}, {kD, -0.1f, kD}, {0.0f, -0.1f, kR}, {-kD, -0.1f, kD}, {-kR, -0.1f, 0.0f}, {-kD, -0.1f, -kD}, {0.0f, -0.1f, -kR}, {kD, -0.1f, -kD}, {0.0f, 0.72f, 0.0f}, {0.0f, -0.6f, 0.0f}};

        void lit(bool on) { mesh_->setColor(on ? WHITE : rgb(104, 94, 88)); }

        static Mesh *link()
        {
            constexpr int kAround = 8, kWire = 3;
            constexpr float kWide = 0.040f, kLong = 0.077f, kThick = 0.015f;
            MeshBuilder b;
            b.reserve(kAround * kWire, kAround * kWire * 2);
            for (int i = 0; i < kAround; ++i)
                for (int k = 0; k < kWire; ++k)
                {
                    float s, c, s2, c2;
                    fastSinCos(static_cast<float>(i) * (2.0f * kPi / kAround) + kPi / kAround, s, c);
                    fastSinCos(static_cast<float>(k) * (2.0f * kPi / kWire), s2, c2);
                    b.normal(c * c2, s * c2, s2);
                    b.vertex(c * (kWide + kThick * c2), s * (kLong + kThick * c2), kThick * s2);
                }
            for (int i = 0; i < kAround; ++i)
                for (int k = 0; k < kWire; ++k)
                {
                    const int j = (i + 1) % kAround, l = (k + 1) % kWire;
                    b.quad(static_cast<uint16_t>(i * kWire + k), static_cast<uint16_t>(j * kWire + k), static_cast<uint16_t>(j * kWire + l),
                           static_cast<uint16_t>(i * kWire + l));
                }
            return b.finish();
        }

        PhysicsWorld *world_ = nullptr;
        MeshInstance *mesh_ = nullptr;
        Mesh *link_ = nullptr;
        Body body_{Dynamic, Vector3()};
        Rope *chain_ = nullptr;
        int damage_ = 0;
        bool cut_ = false, crashed_ = false;
    };

    class House
    {
    public:
        PhysicsWorld world;
        Debris debris{28};
        Chandelier chandelier;
        Door doors[2];

        void build()
        {
            boxes_.reserve(sizeof(level::kBoxes) / sizeof(level::kBoxes[0]));
            boxes_.add(level::kBoxes, sizeof(level::kBoxes) / sizeof(level::kBoxes[0]), Vector3());
            boxes_.build();
            world.add(&boxes_);
            world.setRate(40, 4);
            debris.setWorld(&world);

            rooms_[kHall] = baked(new HallRoom(level::kHallRoomSize), level::kHallRoomAt);
            rooms_[kLibrary] = baked(new LibraryRoom(level::kLibraryRoomSize), level::kLibraryRoomAt);
            rooms_[kParlour] = baked(new ParlourRoom(level::kParlourRoomSize), level::kParlourRoomAt);
            rooms_[kCellar] = baked(new CellarRoom(level::kCellarRoomSize), level::kCellarRoomAt);
            pendulum_[0] = baked(new HallPendulum(level::kHallPendulumSize), level::kHallPendulumAt);
            pendulum_[1] = baked(new ParlourPendulum(level::kParlourPendulumSize), level::kParlourPendulumAt);

            doors[0].build(world, baked(new HallDoorLibrary(level::kHallDoorLibrarySize), level::kHallDoorLibraryAt),
                           baked(new LibraryDoorLibrary(level::kLibraryDoorLibrarySize), level::kLibraryDoorLibraryAt), -7.2f, 1.6f);
            doors[1].build(world, baked(new HallDoorParlour(level::kHallDoorParlourSize), level::kHallDoorParlourAt),
                           baked(new ParlourDoorParlour(level::kParlourDoorParlourSize), level::kParlourDoorParlourAt), 7.2f, 0.4f);
            chandelier.build(world);

            Box *crate = new Box(1.0f, 1.0f, 1.0f);
            crate->setTexture(&art::kCrate);
            crate->setCastShadows(false);
            for (int i = 0; i < kCrates; ++i)
            {
                const level::Mark &m = level::kCrate[i];
                Body *b = new Body(Dynamic, Vector3(m.x, m.y + m.size * 0.5f + 0.01f, m.z));
                b->setBox(m.size, m.size, m.size);
                b->setMass(m.size * 24.0f);
                b->setLayer(kPropLayer);
                b->bind(crate, rgb(255, 225, 180), Vector3(m.size, m.size, m.size));
                world.add(b);
                debris.add(b, Wood, rgb(126, 88, 52), 7.0f);
                props_[i] = b;
            }
            Cylinder *glass = new Cylinder(0.037f, 0.24f, 7);
            glass->setCastShadows(false);
            for (int i = 0; i < kBottles; ++i)
            {
                const level::Mark &m = level::kBottle[i];
                Body *b = new Body(Static, Vector3(m.x, m.y + 0.125f, m.z));
                b->setCylinder(0.037f, 0.24f);
                b->setLayer(kPropLayer);
                b->bind(glass, i & 1 ? rgb(34, 50, 28) : rgb(60, 34, 18), Vector3(1.0f, 1.0f, 1.0f));
                world.add(b);
                debris.add(b, Glass, i & 1 ? rgb(90, 140, 80) : rgb(160, 96, 48), 3.0f);
                props_[kCrates + i] = b;
            }
        }

        void walk(Player &player, float dt)
        {
            for (Door &d : doors)
                if ((d.at() - player.feet).lengthSquared() < 9.0f)
                    d.shove(player, dt);
        }

        void update(float dt, const Vector3 &eye)
        {
            clock_ += dt;
            world.update(dt);
            debris.update(dt);
            for (Door &d : doors)
                d.update(eye, dt);
            float s, c;
            fastSinCos(clock_ * kPi, s, c);
            for (int i = 0; i < 2; ++i)
                pendulum_[i]->setRotation(i ? fromEuler(s * 5.5f * kDegToRad, 0.0f, 0.0f) : fromEuler(0.0f, 0.0f, s * 5.5f * kDegToRad));

            const Zone z = zoneOf(eye);
            zone_ = z;
            for (int i = 0; i < kZones; ++i)
                seen_[i] = i == z;
            seen_[kHall] |= z == kCellar ? eye.y > -2.3f : z != kHall && doors[z == kLibrary ? 0 : 1].ajar();
            seen_[kLibrary] |= seen_[kHall] && z != kCellar && doors[0].ajar();
            seen_[kParlour] |= seen_[kHall] && z != kCellar && doors[1].ajar();
            seen_[kCellar] |= z == kHall && eye.x < -1.38f && eye.y < 3.2f;
        }

        void draw(Renderer &r)
        {
            const Vector3 eye = r.getCamera().eye;
            const ScreenRect library = opening(r, eye, -7.2f, 0.21f, 0.4f, 1.6f, 2.4f);
            const ScreenRect parlour = opening(r, eye, 7.2f, 0.21f, 0.4f, 1.6f, 2.4f);
            const ScreenRect stairs = opening(r, eye, -1.45f, 0.16f, -6.7f, -5.4f, 2.05f);
            const ScreenRect hall = zone_ == kHall ? ScreenRect() : (zone_ == kLibrary ? library : (zone_ == kParlour ? parlour : stairs));
            const ScreenRect view[kZones] = {hall, zone_ == kLibrary ? ScreenRect() : library & hall, zone_ == kParlour ? ScreenRect() : parlour & hall,
                                             zone_ == kCellar ? ScreenRect() : stairs & hall};
            for (int i = 0; i < kZones; ++i)
            {
                seen_[i] = seen_[i] && !view[i].empty();
                if (!seen_[i])
                    continue;
                rooms_[i]->setPortal(view[i]);
                r.draw(rooms_[i]);
            }
            chandelier.mesh()->setPortal(view[kHall]);
            pendulum_[0]->setPortal(view[kHall]);
            pendulum_[1]->setPortal(view[kParlour]);
            for (const Door &d : doors)
                d.draw(r);
            if (seen_[kHall])
            {
                chandelier.draw(r);
                r.draw(pendulum_[0]);
            }
            if (seen_[kParlour])
                r.draw(pendulum_[1]);
            world.render(r);
            debris.render(r);
        }

        bool seen(int zone) const { return seen_[zone]; }
        unsigned sight() const { return seen_[0] | seen_[1] << 1 | seen_[2] << 2 | seen_[3] << 3; }
        Zone zone() const { return zone_; }
        bool breakable(const Body *b) const
        {
            for (const Body *p : props_)
                if (p == b)
                    return true;
            return false;
        }

    private:
        static ScreenRect opening(Renderer &r, const Vector3 &eye, float x, float half, float z0, float z1, float h)
        {
            if (absf(eye.x - x) < half + 0.12f && eye.z > z0 - 0.2f && eye.z < z1 + 0.2f)
                return ScreenRect();
            const float at = eye.x > x ? x + half : x - half;
            const Vector3 c[4] = {Vector3(at, 0.0f, z0), Vector3(at, 0.0f, z1), Vector3(at, h, z1), Vector3(at, h, z0)};
            return r.portal(c, 4);
        }

        static constexpr int kCrates = sizeof(level::kCrate) / sizeof(level::kCrate[0]);
        static constexpr int kBottles = sizeof(level::kBottle) / sizeof(level::kBottle[0]);

        StaticBoxes boxes_;
        MeshInstance *rooms_[kZones] = {};
        MeshInstance *pendulum_[2] = {};
        Body *props_[kCrates + kBottles] = {};
        bool seen_[kZones] = {true, false, false, false};
        Zone zone_ = kHall;
        float clock_ = 0.0f;
    };
}
