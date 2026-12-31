// Effects - everything in the house that shines, burns or leaves a trace.
//
// Window shafts, floor reflections and dust follow the rooms that can be
// seen. Candles and torches are sprites that a shot can put out, hearths
// are particle emitters, a bullet leaves a decal, a puff and chips of
// the colour it hit.

#pragma once

#include "../Data/Bullet.hpp"
#include "../Data/LibraryFloor.hpp"
#include "../Data/ParlourFloor.hpp"
#include "Dust.hpp"
#include "House.hpp"

namespace mansion
{
    class Effects
    {
    public:
        Particles air;
        Dust dust{kDust};
        Decals marks{24};

        void build(Renderer &r, House &house)
        {
            house_ = &house;
            r.setDecals(&marks);

            const level::Mark &hang = level::kChandelier[0];
            for (int i = 0; i < kFlames; ++i)
            {
                const level::Mark &m = level::kFlame[i];
                const float dx = m.x - hang.x, dy = m.y - hang.y, dz = m.z - hang.z;
                hung_[i >> 3] |= static_cast<uint8_t>((m.room == kHall && dx * dx + dy * dy + dz * dz < 4.0f) << (i & 7));
            }

            for (int i = 0; i < 2; ++i)
            {
                const level::Mark &m = level::kFire[i];
                EmitterConfig f = fire().scaled(0.42f);
                f.max = 20;
                hearth_[i] = air.add(f, Vector3(m.x, m.y, m.z));
                if (hearth_[i])
                    hearth_[i]->setEnabled(false);
            }

            r.shafts().setEnabled(true);
            r.shafts().setDensity(1.0f);
            r.shafts().setGlare(0.6f);
            r.gloss().setEnabled(true);
            r.setLamps(true);
            flash_ = r.addLamp(Vector3(), rgb(255, 180, 104), 2.4f, 0.0f);

            r.antialias().setEnabled(true);
            Bloom &b = r.bloom();
            b.setThreshold(0.64f);
            b.setIntensity(0.75f);
            b.setRadius(0.5f);
            b.setTint(rgb(255, 238, 214));
            b.setEnabled(true);
        }

        void update(Renderer &r, float dt)
        {
            clock_ += dt;
            const unsigned sight = house_->sight() | (house_->zone() == kCellar ? kBelow : 0u);
            if (sight != sight_)
                show(r, sight);
            const Vector3 eye = r.getCamera().eye;
            floorGloss(r.gloss(), sight, eye);
            const bool under = eye.y < 2.1f && eye.z < -4.4f && eye.z > -7.6f && eye.x < 0.0f;
            r.shafts().setDensity(under ? smooth01((-1.45f - eye.x) / 1.6f) : 1.0f);
            dust.update(dt);
            if (asleep_ > 0.0f && (asleep_ -= dt) <= 0.0f)
                for (uint8_t &o : out_)
                    o = 0;
            for (int i = 0; i < 2; ++i)
                if (hearth_[i])
                    hearth_[i]->setEnabled(house_->seen(level::kFire[i].room));
            air.update(dt);
            marks.update(dt);
            spark_ = ease(spark_, 0.0f, 30.0f, dt);
            Lamp *f = r.getLamp(flash_);
            f->intensity = spark_ > 0.03f ? spark_ * 0.5f : 0.0f;
        }

        void snuff(const Ray &ray, float reach)
        {
            for (int i = 0; i < kFlames; ++i)
            {
                const level::Mark &m = level::kFlame[i];
                if (!house_->seen(m.room) || gone(i))
                    continue;
                const Vector3 to = flameAt(i) - ray.origin;
                const float along = to.dot(ray.direction);
                if (along < 0.0f || along > reach + 0.15f || to.lengthSquared() - along * along > 0.0064f)
                    continue;
                out_[i >> 3] |= static_cast<uint8_t>(1u << (i & 7));
                asleep_ = 25.0f;
                air.burst(steam().scaled(0.10f), ray.origin + to, Vector3(0.0f, 1.0f, 0.0f), 5);
            }
        }

        void flash(Renderer &r, const Vector3 &muzzle, const Vector3 &dir)
        {
            const Vector3 at = muzzle + dir * 0.03f;
            spark_ = 1.0f;
            turn_ ^= 1u + (static_cast<uint32_t>(random(0, 4)) << 1);
            muzzle_ = muzzle;
            r.getLamp(flash_)->position = at;

            EmitterConfig smoke;
            smoke.from = rgb(176, 168, 158);
            smoke.to = rgb(120, 118, 120);
            smoke.alpha = 0.20f;
            smoke.noise = 0.7f;
            smoke.fadeIn = 0.12f;
            smoke.sizeFrom = 0.035f;
            smoke.sizeTo = 0.22f;
            smoke.sizeVar = 0.35f;
            smoke.lifeMin = 0.5f;
            smoke.lifeMax = 1.2f;
            smoke.speed = 0.9f;
            smoke.speedVar = 0.7f;
            smoke.spread = 0.16f;
            smoke.drag = 3.4f;
            smoke.accel = Vector3(0.0f, 0.28f, 0.0f);
            smoke.wobble = 0.15f;
            air.burst(smoke, at, dir, 9);

            EmitterConfig powder = sparks();
            powder.lifeMin = 0.05f;
            powder.lifeMax = 0.16f;
            powder.speed = 4.0f;
            powder.spread = 0.22f;
            powder.tail = 0.012f;
            powder.bounce = 0.0f;
            air.burst(powder, at, dir, 5);
        }

        void crash(const Vector3 &at)
        {
            EmitterConfig cloud;
            cloud.from = rgb(104, 96, 86);
            cloud.to = rgb(58, 54, 50);
            cloud.alpha = 0.30f;
            cloud.noise = 0.75f;
            cloud.fadeIn = 0.12f;
            cloud.sizeFrom = 0.35f;
            cloud.sizeTo = 1.3f;
            cloud.sizeVar = 0.4f;
            cloud.lifeMin = 0.8f;
            cloud.lifeMax = 2.0f;
            cloud.speed = 1.8f;
            cloud.speedVar = 0.6f;
            cloud.spread = 1.4f;
            cloud.drag = 2.6f;
            air.burst(cloud, at + Vector3(0.0f, 0.1f, 0.0f), Vector3(0.0f, 1.0f, 0.0f), 14);
        }

        void strike(const Vector3 &point, const Vector3 &normal, bool stone, const AffineMatrix *on = nullptr)
        {
            const Color wall = aim_;
            Decal hole;
            hole.map = &g_BulletDecal;
            hole.size = clamp(0.19f + 0.032f * (point - eye_).length(), 0.21f, 0.46f);
            hole.cells = 2;
            hole.lit = false;
            hole.tint = lerp(wall, rgb(255, 236, 206), 0.34f);
            hole.anchor = on;
            marks.add(point, normal, hole);

            EmitterConfig puff;
            puff.from = lerp(wall, rgb(214, 204, 188), 0.35f);
            puff.to = lerp(wall, rgb(120, 112, 102), 0.35f);
            puff.alpha = 0.42f;
            puff.noise = 0.75f;
            puff.fadeIn = 0.06f;
            puff.sizeFrom = 0.06f;
            puff.sizeTo = 0.42f;
            puff.sizeVar = 0.4f;
            puff.lifeMin = 0.45f;
            puff.lifeMax = 1.25f;
            puff.speed = 1.5f;
            puff.speedVar = 0.7f;
            puff.spread = 0.55f;
            puff.drag = 4.0f;
            puff.accel = Vector3(0.0f, -0.12f, 0.0f);
            air.burst(puff, point, normal, 9);

            EmitterConfig chip;
            chip.shape = Solid;
            chip.from = chip.mid = lerp(wall, BLACK, 0.15f);
            chip.to = lerp(wall, BLACK, 0.5f);
            chip.alpha = 2.0f;
            chip.sizeFrom = 0.018f;
            chip.sizeTo = 0.012f;
            chip.sizeVar = 0.5f;
            chip.lifeMin = 0.5f;
            chip.lifeMax = 1.0f;
            chip.speed = 2.3f;
            chip.speedVar = 0.6f;
            chip.spread = 0.85f;
            chip.accel = Vector3(0.0f, -9.0f, 0.0f);
            chip.bounce = 0.3f;
            air.burst(chip, point, normal, 11);
            if (!stone)
                return;
            EmitterConfig glint = sparks();
            glint.lifeMin = 0.08f;
            glint.lifeMax = 0.28f;
            glint.speed = 3.4f;
            glint.tail = 0.016f;
            air.burst(glint, point, normal, 5);
        }

        void submit(Renderer &r)
        {
            batch_.begin(r);
            const Vector3 eye = r.getCamera().eye;
            for (int i = 0; i < kFlames; ++i)
            {
                const level::Mark &m = level::kFlame[i];
                if (!house_->seen(m.room) || gone(i) || (hung(i) && house_->chandelier.crashed()))
                    continue;
                candle(flameAt(i), eye, m.size, i);
            }
            for (int i = 0; i < kTorches; ++i)
            {
                const level::Mark &m = level::kTorch[i];
                if (house_->seen(m.room))
                {
                    candle(Vector3(m.x, m.y + 0.06f, m.z), eye, 0.24f, i * 3 + 1);
                    halo(Vector3(m.x, m.y + 0.05f, m.z), eye, 0.6f, 85);
                }
            }
            for (const level::Mark &m : level::kGlow)
                if (house_->seen(m.room) && m.size < 2.0f)
                    halo(Vector3(m.x, m.y, m.z), eye, m.size, 105);
            if (spark_ > 0.2f)
            {
                Sprite s;
                s.pos = muzzle_;
                s.w = s.h = 0.13f + 0.05f * spark_;
                s.tex = &art::kFlash;
                s.blend = Additive;
                s.alpha = static_cast<uint8_t>(255.0f * minf(spark_ * 1.4f, 1.0f));
                s.u0 = turn_ & 2u ? 1.0f : 0.0f;
                s.u1 = 1.0f - s.u0;
                s.v0 = turn_ & 4u ? 1.0f : 0.0f;
                s.v1 = 1.0f - s.v0;
                batch_.add(s);
            }
        }

        void draw(Renderer &r)
        {
            look(r);
            batch_.draw(r);
            dust.draw(r);
            air.draw(r);
            r.applyPost();
        }

        void aim(const RaycastHit *hit, bool stone)
        {
            waiting_ = true;
            stone_ = stone;
            sure_ = hit;
            if (hit)
            {
                point_ = hit->point;
                normal_ = hit->normal;
            }
        }

        void land()
        {
            if (waiting_ && sure_)
                strike(point_, normal_, stone_);
            waiting_ = false;
        }

    private:
        static constexpr unsigned kBelow = 1u << kZones;
        static constexpr uint16_t kDust = 240;
        static constexpr int kFlames = sizeof(level::kFlame) / sizeof(level::kFlame[0]);
        static constexpr int kTorches = sizeof(level::kTorch) / sizeof(level::kTorch[0]);

        void look(Renderer &r)
        {
            const int y = SCREEN_HEIGHT / 2 - g_bandOffsetY;
            if (y < 0 || y >= g_bandHeight)
                return;
            const uint16_t *row = r.getFrameBuffer() + y * SURFACE_WIDTH + SCREEN_WIDTH / 2;
            uint32_t c[3] = {};
            for (int i = -4; i < 4; ++i)
            {
                c[0] += row[i] >> 11;
                c[1] += row[i] >> 5 & 63u;
                c[2] += row[i] & 31u;
            }
            eye_ = r.getCamera().eye;
            Vector3 at, n;
            if (waiting_ && r.surfaceAt(SCREEN_WIDTH / 2, SCREEN_HEIGHT / 2, at, n) && (at - r.getCamera().eye).lengthSquared() > 0.16f)
            {
                point_ = at;
                normal_ = n;
                sure_ = true;
            }
            aim_ = rgb(static_cast<uint8_t>(c[0] * 255u / 248u), static_cast<uint8_t>(c[1] * 255u / 504u), static_cast<uint8_t>(c[2] * 255u / 248u));
        }

        bool hung(int i) const { return hung_[i >> 3] >> (i & 7) & 1; }
        bool gone(int i) const { return out_[i >> 3] >> (i & 7) & 1; }
        Vector3 flameAt(int i) const
        {
            const level::Mark &m = level::kFlame[i];
            const Vector3 p(m.x, m.y, m.z);
            const level::Mark &c = level::kChandelier[0];
            return hung(i) ? house_->chandelier.toWorld(p - Vector3(c.x, c.y, c.z)) : p;
        }

        void candle(const Vector3 &p, const Vector3 &eye, float size, int i)
        {
            const float d2 = (p - eye).lengthSquared();
            if (d2 > 420.0f)
                return;
            const uint32_t t = static_cast<uint32_t>(clock_ * 11.0f) + static_cast<uint32_t>(i) * 5u;
            const float d = fastSqrt(d2);
            const float big = maxf(size, d * 0.011f);
            Sprite s;
            s.pos = p;
            s.h = big * (1.0f + 0.07f * static_cast<float>((t * 7u) % 5u));
            s.w = s.h * 0.5f;
            s.tex = &art::kFlame;
            s.blend = Additive;
            s.u0 = static_cast<float>(t & 3u) * 0.25f;
            s.u1 = s.u0 + 0.25f;
            batch_.add(s);
        }

        void halo(const Vector3 &p, const Vector3 &eye, float size, int alpha)
        {
            const float d2 = (p - eye).lengthSquared();
            if (d2 > 400.0f)
                return;
            const float near = clamp((d2 - 0.5f) * 0.4f, 0.0f, 1.0f);
            Sprite s;
            const Vector3 to = eye - p;
            s.pos = p + to * (0.12f * fastInvSqrt(d2 + 0.01f));
            s.w = s.h = size;
            s.tex = &art::kStar;
            s.blend = Additive;
            s.alpha = static_cast<uint8_t>(static_cast<float>(alpha) * near);
            if (s.alpha > 8)
                batch_.add(s);
        }

        struct Beam
        {
            Zone zone;
            float x, y, z, wide, high;
            Vector3 dir;
            Color color;
            float range, power;
        };
        static constexpr Beam kBeams[] = {
            {kHall, -1.5f, 3.4f, -8.98f, 3.0f, 4.6f, Vector3(-0.16f, -0.58f, 0.80f), rgb(168, 160, 190), 11.0f, 0.46f},
            {kLibrary, -17.35f, 1.0f, 5.98f, 1.5f, 2.5f, Vector3(-0.30f, -0.62f, -0.72f), rgb(120, 156, 225), 5.5f, 0.6f},
            {kLibrary, -10.95f, 1.0f, 5.98f, 1.5f, 2.5f, Vector3(-0.30f, -0.62f, -0.72f), rgb(120, 156, 225), 5.5f, 0.6f},
            {kParlour, 9.65f, 1.0f, 5.98f, 1.5f, 2.5f, Vector3(0.34f, -0.60f, -0.72f), rgb(120, 156, 225), 5.5f, 0.6f},
            {kParlour, 14.85f, 1.0f, 5.98f, 1.5f, 2.5f, Vector3(0.34f, -0.60f, -0.72f), rgb(120, 156, 225), 5.5f, 0.6f}};

        void show(Renderer &r, unsigned sight)
        {
            sight_ = sight;
            r.shafts().clear();
            for (const Beam &b : kBeams)
                if ((sight >> b.zone & 1u) && !(sight & kBelow))
                    r.shafts().add(windowShaft(Vector3(b.x, b.y, b.z), Vector3(b.wide, 0.0f, 0.0f), Vector3(0.0f, b.high, 0.0f), b.dir, b.color, b.range, b.power));
        }

        static void floorGloss(Gloss &gloss, unsigned sight, const Vector3 &eye)
        {
            gloss.clear();
            if (!(sight & ((1u << kLibrary) | (1u << kParlour))))
                return;
            constexpr float rugY = 0.012f;
            const float scale = eye.y > rugY + 1e-4f ? eye.y * fastReciprocal(eye.y - rugY) : 1.0f;
            const auto rug = [&](float x, float z, float w, float d) {
                gloss.cut({eye.x + (x - eye.x) * scale, 0.0f, eye.z + (z - eye.z) * scale}, w * scale, d * scale);
            };
            if (sight >> kLibrary & 1u)
            {
                auto floor = glossFloor({-19.39f, 0.0f, -4.99f}, 11.98f, 10.98f, &g_libraryfloorCube, 0.18f);
                floor.soft = true;
                floor.probesX = g_libraryfloorProbesX;
                floor.probesZ = g_libraryfloorProbesZ;
                gloss.add(floor);
                rug(-17.7f, -1.25f, 5.0f, 3.5f);
                rug(-12.6f, -2.25f, 2.7f, 3.6f);
            }
            if (sight >> kParlour & 1u)
            {
                auto floor = glossFloor({7.41f, 0.0f, -4.99f}, 10.98f, 10.98f, &g_parlourfloorCube, 0.18f);
                floor.soft = true;
                floor.probesX = g_parlourfloorProbesX;
                floor.probesZ = g_parlourfloorProbesZ;
                gloss.add(floor);
                rug(10.2f, -2.0f, 5.4f, 2.9f);
            }
        }

        House *house_ = nullptr;
        Sprites batch_{80};
        Emitter *hearth_[2] = {};
        uint8_t hung_[(kFlames + 7) / 8] = {}, out_[(kFlames + 7) / 8] = {};
        unsigned sight_ = ~0u;
        int flash_ = -1;
        float clock_ = 0.0f, spark_ = 0.0f, asleep_ = 0.0f;
        Vector3 muzzle_;
        Color aim_ = rgb(120, 110, 100);
        uint32_t turn_ = 0;
        Vector3 point_, normal_, eye_;
        bool waiting_ = false, sure_ = false, stone_ = false;
    };
}
