#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "Math/Vector.hpp"
#include "Math/Color.hpp"

namespace pip3D
{
    class Renderer;
    class RayCaster;

    enum ParticleShape : uint8_t
    {
        Puff,
        Bright,
        Solid,
        Spark,
    };

    struct EmitterConfig
    {
        ParticleShape shape = ParticleShape::Puff;
        bool additive = false;
        Color from = rgb(255, 255, 255);
        Color mid = rgb(255, 255, 255);
        Color to = rgb(0, 0, 0);
        float midAt = 0.0f;
        float alpha = 1.0f;
        float fadeIn = 0.0f;
        float sizeFrom = 0.3f;
        float sizeTo = 0.0f;
        float sizeVar = 0.0f;
        float stretch = 1.0f;
        float noise = 0.0f;
        bool heat = false;
        float tail = 0.12f;

        uint16_t max = 64;
        float rate = 30.0f;
        uint16_t burst = 0;
        bool oneShot = false;
        float lifeMin = 0.4f;
        float lifeMax = 0.8f;
        float speed = 1.0f;
        float speedVar = 0.0f;
        float spread = 0.4f;
        float radius = 0.0f;

        Vector3 accel;
        float drag = 0.0f;
        float wobble = 0.0f;
        float bounce = 0.0f;

        EmitterConfig scaled(float k) const;
    };

    EmitterConfig fire();
    EmitterConfig smoke();
    EmitterConfig sparks();
    EmitterConfig explosion();
    EmitterConfig steam();
    EmitterConfig mist();
    EmitterConfig trail();
    EmitterConfig spray();

    class Emitter
    {
    public:
        Emitter(const Emitter &) = delete;
        Emitter &operator=(const Emitter &) = delete;

        void setPosition(const Vector3 &position) noexcept { position_ = position; }

        void teleport(const Vector3 &position) noexcept { position_ = lastPosition_ = position; }
        const Vector3 &getPosition() const noexcept { return position_; }

        void setVelocity(const Vector3 &velocity) noexcept { velocity_ = velocity; }
        const Vector3 &getVelocity() const noexcept { return velocity_; }

        void setDirection(const Vector3 &direction) noexcept;
        const Vector3 &getDirection() const noexcept { return axis_; }

        void setEnabled(bool on) noexcept { enabled_ = on; }
        bool isEnabled() const noexcept { return enabled_; }

        EmitterConfig &config() noexcept
        {
            dirty_ = true;
            return config_;
        }
        const EmitterConfig &config() const noexcept { return config_; }

        void burst(int count);

        void prewarm(float seconds);
        void clear() noexcept;
        int getCount() const noexcept { return live_; }

        bool isDone() const noexcept { return live_ == 0 && (config_.rate <= 0.0f || !enabled_); }

    private:
        friend class Particles;

        struct Particle
        {
            Vector3 position;
            Vector3 velocity;
            float t;
            float rate;
            uint32_t rnd;
        };

        Emitter(const EmitterConfig &config, const Vector3 &position);
        ~Emitter();

        bool isValid() const noexcept { return pool_ != nullptr; }
        void update(float dt, const RayCaster *world);
        void prepare(Renderer &r);
        void paint(Renderer &r, int left, int right) const;
        bool shownIn(int bandTop) const noexcept;
        void spawn(const Vector3 &origin, float lag) noexcept;
        Color tint(float t) const noexcept;
        uint32_t next() noexcept;
        float rand01() noexcept;

        EmitterConfig config_;
        Vector3 position_;
        Vector3 lastPosition_;
        Vector3 velocity_;
        Vector3 axis_ = Vector3(0.0f, 1.0f, 0.0f);
        Vector3 sideU_ = Vector3(1.0f, 0.0f, 0.0f);
        Vector3 sideV_ = Vector3(0.0f, 0.0f, 1.0f);
        Particle *pool_ = nullptr;
        void *marks_ = nullptr;
        uint32_t markBytes_ = 0;
        uint32_t seed_;
        float pending_ = 0.0f;
        uint32_t bandMask_ = 0;
        uint32_t view_ = 0;
        uint16_t capacity_ = 0;
        uint16_t live_ = 0;
        uint16_t shown_ = 0;
        bool enabled_ = true;
        bool dirty_ = true;
        bool rebuilt_ = false;
    };

    class Particles
    {
    public:
        Particles() = default;
        ~Particles();
        Particles(const Particles &) = delete;
        Particles &operator=(const Particles &) = delete;

        Emitter *add(const EmitterConfig &config, const Vector3 &position = Vector3());
        Emitter *burst(EmitterConfig config, const Vector3 &position, const Vector3 &direction, int count);

        void explode(const Vector3 &position, float size = 1.0f);
        void remove(Emitter *emitter);
        void clear();

        size_t getCount() const noexcept;
        size_t getEmitterCount() const noexcept { return emitters_.size(); }

        void update(float dt, const RayCaster *world = nullptr);
        void draw(Renderer &r);

    private:
        struct Ref
        {
            uint16_t z;
            uint16_t index;
            uint16_t emitter;
        };

        void sortFlat();
        void paintSorted(Renderer &r, int left, int right) const;

        std::vector<Emitter *> emitters_;
        Ref *order_ = nullptr;
        uint32_t orderCap_ = 0;
        uint32_t orderLen_ = 0;
        bool stale_ = true;
    };
}
