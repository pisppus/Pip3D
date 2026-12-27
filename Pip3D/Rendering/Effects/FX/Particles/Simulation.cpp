#include <algorithm>
#include <cmath>

#include "Rendering/Effects/FX/Particles/Particles.hpp"

#include "Core/Mem.hpp"
#include "Math/Shapes.hpp"

namespace pip3D
{
    namespace
    {
        constexpr float kWobbleCycles = 12.0f;

        PIP3D_FORCE_INLINE float sway(uint32_t phase) noexcept
        {
            const float x = static_cast<float>(static_cast<int16_t>(phase)) * (1.0f / 32768.0f);
            return 4.0f * x * (1.0f - std::fabs(x));
        }
    }

    static_assert(sizeof(Emitter) <= 320, "an emitter is documented as about 0.3 KB");

    EmitterConfig EmitterConfig::scaled(float k) const
    {
        EmitterConfig c = *this;
        c.sizeFrom *= k;
        c.sizeTo *= k;
        c.speed *= k;
        c.radius *= k;
        c.accel = accel * k;
        return c;
    }

    EmitterConfig fire()
    {
        EmitterConfig c;
        c.additive = true;
        c.from = rgb(255, 225, 120);
        c.mid = rgb(255, 120, 10);
        c.to = rgb(120, 10, 0);
        c.midAt = 0.4f;
        c.alpha = 0.8f;
        c.fadeIn = 0.06f;
        c.sizeFrom = 1.7f;
        c.sizeTo = 0.25f;
        c.sizeVar = 0.3f;
        c.max = 64;
        c.rate = 42.0f;
        c.lifeMin = 0.5f;
        c.lifeMax = 1.0f;
        c.speed = 1.8f;
        c.speedVar = 0.3f;
        c.spread = 0.6f;
        c.radius = 0.15f;
        c.accel = Vector3(0.0f, 4.5f, 0.0f);
        c.drag = 0.5f;
        c.noise = 0.6f;
        c.stretch = 1.5f;
        c.heat = true;
        return c;
    }

    EmitterConfig smoke()
    {
        EmitterConfig c;
        c.from = rgb(150, 150, 152);
        c.to = rgb(55, 55, 58);
        c.alpha = 0.85f;
        c.fadeIn = 0.2f;
        c.sizeFrom = 1.5f;
        c.sizeTo = 2.9f;
        c.sizeVar = 0.3f;
        c.max = 42;
        c.rate = 16.0f;
        c.lifeMin = 1.1f;
        c.lifeMax = 2.0f;
        c.speed = 1.2f;
        c.speedVar = 0.3f;
        c.spread = 0.35f;
        c.radius = 0.12f;
        c.accel = Vector3(0.1f, 1.4f, 0.1f);
        c.drag = 0.3f;
        c.wobble = 1.5f;
        c.noise = 0.65f;
        return c;
    }

    EmitterConfig sparks()
    {
        EmitterConfig c;
        c.shape = ParticleShape::Spark;
        c.additive = true;
        c.from = rgb(255, 250, 200);
        c.mid = rgb(255, 190, 50);
        c.to = rgb(255, 50, 0);
        c.midAt = 0.35f;
        c.max = 180;
        c.rate = 120.0f;
        c.lifeMin = 0.6f;
        c.lifeMax = 1.4f;
        c.speed = 6.0f;
        c.speedVar = 0.5f;
        c.spread = 1.3f;
        c.accel = Vector3(0.0f, -11.0f, 0.0f);
        c.drag = 0.15f;
        c.bounce = 0.5f;
        return c;
    }

    EmitterConfig explosion()
    {
        EmitterConfig c;
        c.shape = ParticleShape::Bright;
        c.additive = true;
        c.from = rgb(255, 240, 170);
        c.mid = rgb(255, 130, 25);
        c.to = rgb(80, 10, 0);
        c.midAt = 0.3f;
        c.sizeFrom = 0.95f;
        c.sizeTo = 1.9f;
        c.sizeVar = 0.35f;
        c.max = 80;
        c.rate = 0.0f;
        c.burst = 80;
        c.oneShot = true;
        c.lifeMin = 0.35f;
        c.lifeMax = 0.8f;
        c.speed = 4.5f;
        c.speedVar = 0.55f;
        c.spread = 1.5f;
        c.accel = Vector3(0.0f, 1.2f, 0.0f);
        c.drag = 1.2f;
        c.noise = 0.45f;
        c.heat = true;
        return c;
    }

    EmitterConfig steam()
    {
        EmitterConfig c;
        c.from = rgb(235, 240, 245);
        c.to = rgb(190, 200, 215);
        c.alpha = 0.4f;
        c.fadeIn = 0.3f;
        c.sizeFrom = 0.4f;
        c.sizeTo = 1.9f;
        c.sizeVar = 0.25f;
        c.max = 44;
        c.rate = 20.0f;
        c.lifeMin = 1.1f;
        c.lifeMax = 2.0f;
        c.speed = 0.8f;
        c.speedVar = 0.3f;
        c.spread = 0.3f;
        c.radius = 0.1f;
        c.accel = Vector3(0.0f, 0.9f, 0.0f);
        c.drag = 0.4f;
        c.wobble = 1.2f;
        c.noise = 0.5f;
        return c;
    }

    EmitterConfig mist()
    {
        EmitterConfig c;
        c.from = rgb(205, 212, 222);
        c.to = rgb(190, 198, 210);
        c.alpha = 0.3f;
        c.fadeIn = 0.35f;
        c.sizeFrom = 2.0f;
        c.sizeTo = 2.8f;
        c.sizeVar = 0.3f;
        c.max = 12;
        c.rate = 2.2f;
        c.lifeMin = 5.0f;
        c.lifeMax = 8.0f;
        c.speed = 0.1f;
        c.spread = 2.0f;
        c.radius = 3.0f;
        c.wobble = 0.6f;
        c.noise = 0.55f;
        return c;
    }

    EmitterConfig trail()
    {
        EmitterConfig c;
        c.additive = true;
        c.from = rgb(210, 230, 255);
        c.to = rgb(50, 90, 230);
        c.sizeFrom = 0.2f;
        c.sizeTo = 0.02f;
        c.max = 48;
        c.rate = 70.0f;
        c.lifeMin = 0.3f;
        c.lifeMax = 0.6f;
        c.speed = 0.1f;
        c.speedVar = 0.5f;
        c.spread = 0.4f;
        c.drag = 1.0f;
        return c;
    }

    EmitterConfig spray()
    {
        EmitterConfig c;
        c.from = rgb(235, 245, 255);
        c.to = rgb(190, 215, 230);
        c.alpha = 0.85f;
        c.sizeFrom = 0.09f;
        c.sizeTo = 0.04f;
        c.sizeVar = 0.4f;
        c.max = 48;
        c.rate = 0.0f;
        c.lifeMin = 0.45f;
        c.lifeMax = 0.9f;
        c.speed = 3.0f;
        c.speedVar = 0.45f;
        c.spread = 0.5f;
        c.radius = 0.08f;
        c.accel = Vector3(0.0f, -9.8f, 0.0f);
        c.drag = 0.35f;
        return c;
    }

    Emitter::Emitter(const EmitterConfig &config, const Vector3 &position)
        : config_(config), position_(position), lastPosition_(position),
          seed_(static_cast<uint32_t>(pip3D::random(1, 0x7FFFFFFF)))
    {
        if (config_.max == 0)
            return;
        pool_ = static_cast<Particle *>(memAlloc(sizeof(Particle) * config_.max, 16));
        if (!pool_)
            return;
        capacity_ = config_.max;
        burst(config_.burst);
    }

    Emitter::~Emitter()
    {
        memFree(pool_);
        memFree(marks_);
    }

    void Emitter::setDirection(const Vector3 &direction) noexcept
    {
        const float lenSq = direction.lengthSquared();
        if (lenSq < 1e-8f)
            return;
        axis_ = direction * fastInvSqrt(lenSq);
        const Vector3 helper = (axis_.y > 0.99f || axis_.y < -0.99f) ? Vector3(1.0f, 0.0f, 0.0f) : Vector3(0.0f, 1.0f, 0.0f);
        sideU_ = helper.cross(axis_);
        sideU_.normalize();
        sideV_ = axis_.cross(sideU_);
    }

    uint32_t Emitter::next() noexcept
    {
        seed_ ^= seed_ << 13;
        seed_ ^= seed_ >> 17;
        seed_ ^= seed_ << 5;
        return seed_;
    }

    float Emitter::rand01() noexcept { return static_cast<float>(next() >> 8) * (1.0f / 16777216.0f); }

    void Emitter::spawn(const Vector3 &origin, float lag) noexcept
    {
        if (live_ >= capacity_)
            return;
        float life = config_.lifeMin + (config_.lifeMax - config_.lifeMin) * rand01();
        if (life < 0.05f)
            life = 0.05f;

        const float a = (rand01() - 0.5f) * config_.spread;
        const float b = (rand01() - 0.5f) * config_.spread;
        Vector3 dir = axis_ + sideU_ * a + sideV_ * b;
        dir = dir * fastInvSqrt(dir.lengthSquared());

        float speed = config_.speed;
        if (config_.speedVar > 0.0f)
            speed *= 1.0f + config_.speedVar * (rand01() * 2.0f - 1.0f);

        Particle &p = pool_[live_++];
        p.position = origin;
        if (config_.radius > 0.0f)
        {
            float x = rand01() * 2.0f - 1.0f;
            float y = rand01() * 2.0f - 1.0f;
            if (x * x + y * y > 1.0f)
            {
                x *= 0.7071f;
                y *= 0.7071f;
            }
            p.position += sideU_ * (x * config_.radius) + sideV_ * (y * config_.radius);
        }
        p.velocity = dir * speed + velocity_;
        p.rate = fastReciprocal(life);
        p.t = lag * p.rate;
        p.rnd = next();
        if (lag > 0.0f)
            p.position += p.velocity * lag;
        dirty_ = true;
    }

    void Emitter::burst(int count)
    {
        for (int i = 0; i < count; ++i)
            spawn(position_, 0.0f);
    }

    void Emitter::prewarm(float seconds)
    {
        constexpr float kStep = 0.1f;
        for (; seconds > 0.0f; seconds -= kStep)
            update(seconds < kStep ? seconds : kStep, nullptr);
    }

    void Emitter::clear() noexcept
    {
        live_ = 0;
        pending_ = 0.0f;
        dirty_ = true;
    }

    PIP3D_NOINLINE static bool bounceOff(const RayCaster &world, const Vector3 &position, Vector3 &velocity, Vector3 &out,
                                         float dt, float bounce) noexcept
    {
        const float speedSq = velocity.lengthSquared();
        if (speedSq <= 1e-8f)
            return false;
        const float invSpeed = fastInvSqrt(speedSq);
        const float dist = speedSq * invSpeed * dt;
        RaycastHit hit;
        if (dist <= 1e-4f || !world.raycast(Ray(position, velocity * invSpeed), hit, dist))
            return false;
        out = hit.point + hit.normal * 0.03f;
        velocity = (velocity - hit.normal * (2.0f * velocity.dot(hit.normal))) * bounce;
        return true;
    }

    void Emitter::update(float dt, const RayCaster *world)
    {
        if (dt <= 0.0f || !pool_)
            return;
        dirty_ = true;

        const Vector3 dv = config_.accel * dt;
        const float push = config_.wobble * dt;
        const float keep = config_.drag > 0.0f ? std::max(1.0f - config_.drag * dt, 0.0f) : 1.0f;
        const RayCaster *solid = config_.bounce > 0.0f ? world : nullptr;

        Particle *dst = pool_;
        const Particle *src = pool_;
        const Particle *const end = pool_ + live_;
#pragma GCC unroll 1
        for (; src != end; ++src)
        {
            const float t = src->t + src->rate * dt;
            if (t >= 1.0f)
                continue;

            Vector3 v = (src->velocity + dv) * keep;
            if (push != 0.0f)
            {
                const uint32_t phase = src->rnd + static_cast<uint32_t>(static_cast<int32_t>(t * (kWobbleCycles * 65536.0f)));
                v.x += sway(phase) * push;
                v.z += sway(phase + 16384u) * push;
            }

            Vector3 pos;
            if (!solid || !bounceOff(*solid, src->position, v, pos, dt, config_.bounce))
                pos = src->position + v * dt;

            dst->position = pos;
            dst->velocity = v;
            dst->t = t;
            dst->rate = src->rate;
            dst->rnd = src->rnd;
            ++dst;
        }
        live_ = static_cast<uint16_t>(dst - pool_);

        if (enabled_ && config_.rate > 0.0f)
        {
            pending_ += config_.rate * dt;
            int n = static_cast<int>(pending_);
            pending_ -= static_cast<float>(n);
            if (n > capacity_)
                n = capacity_;
            if (n > 0)
            {
                const bool moving = position_.x != lastPosition_.x || position_.y != lastPosition_.y ||
                                    position_.z != lastPosition_.z;
                const float step = fastReciprocal(static_cast<float>(n));
                for (int i = 0; i < n; ++i)
                {
                    const float f = (static_cast<float>(i) + 0.5f) * step;
                    spawn(moving ? lerp(lastPosition_, position_, f) : position_, dt * (1.0f - f));
                }
            }
        }
        lastPosition_ = position_;
    }

    Color Emitter::tint(float t) const noexcept
    {
        const float at = config_.midAt;
        if (at > 0.0f && at < 1.0f)
        {
            if (t < at)
                return config_.from.blend(config_.mid, static_cast<uint8_t>(t * fastReciprocal(at) * 255.0f));
            return config_.mid.blend(config_.to, static_cast<uint8_t>((t - at) * fastReciprocal(1.0f - at) * 255.0f));
        }
        return config_.from.blend(config_.to, static_cast<uint8_t>(t * 255.0f));
    }

    Particles::~Particles()
    {
        clear();
        memFree(order_);
    }

    size_t Particles::getCount() const noexcept
    {
        size_t n = 0;
        for (const Emitter *emitter : emitters_)
            n += static_cast<size_t>(emitter->live_);
        return n;
    }

    Emitter *Particles::add(const EmitterConfig &config, const Vector3 &position)
    {
        Emitter *emitter = new Emitter(config, position);
        if (!emitter->isValid())
        {
            delete emitter;
            return nullptr;
        }
        emitters_.push_back(emitter);
        stale_ = true;
        return emitter;
    }

    Emitter *Particles::burst(EmitterConfig config, const Vector3 &position, const Vector3 &direction, int count)
    {
        if (count <= 0)
            return nullptr;
        config.rate = 0.0f;
        config.burst = 0;
        config.oneShot = true;
        config.max = static_cast<uint16_t>(std::min(count, 65535));
        Emitter *emitter = add(config, position);
        if (emitter)
        {
            emitter->setDirection(direction);
            emitter->burst(count);
        }
        return emitter;
    }

    void Particles::explode(const Vector3 &position, float size)
    {
        const Vector3 up(0.0f, 1.0f, 0.0f);
        add(explosion().scaled(size), position);
        burst(sparks().scaled(size), position, up, 28);

        EmitterConfig cloud = smoke().scaled(size);
        cloud.from = rgb(95, 90, 85);
        cloud.to = rgb(30, 28, 28);
        cloud.lifeMin = 1.2f;
        cloud.lifeMax = 2.2f;
        cloud.speed *= 2.0f;
        cloud.drag = 1.0f;
        burst(cloud, position, up, 18);
    }

    void Particles::remove(Emitter *emitter)
    {
        for (size_t i = 0; i < emitters_.size(); ++i)
        {
            if (emitters_[i] == emitter)
            {
                delete emitter;
                emitters_[i] = emitters_.back();
                emitters_.pop_back();
                stale_ = true;
                return;
            }
        }
    }

    void Particles::clear()
    {
        for (Emitter *emitter : emitters_)
            delete emitter;
        emitters_.clear();
        stale_ = true;
    }

    void Particles::update(float dt, const RayCaster *world)
    {
        for (size_t i = emitters_.size(); i-- > 0;)
        {
            Emitter *emitter = emitters_[i];
            emitter->update(dt, world);
            if (emitter->config_.oneShot && emitter->isDone())
            {
                delete emitter;
                emitters_[i] = emitters_.back();
                emitters_.pop_back();
                stale_ = true;
            }
        }
    }
}
