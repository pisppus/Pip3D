#pragma once

#include <cstdint>

#include "Math/Vector.hpp"
#include "Math/Color.hpp"

namespace pip3D
{
    class Renderer;
    class Particles;
    class MeshInstance;
    class Mesh;
    
    namespace Simd
    {
        struct WaterRow;
    }
    namespace Rasterizer
    {
        struct WaterTri;
        namespace detail
        {
            struct FogState;
        }
    }

    enum WaterStyle : uint8_t
    {
        Lake,
        Sea,
        River,
        Pool,
        Swamp,
    };

    class Water
    {
    public:
        Water() = default;
        ~Water();
        Water(const Water &) = delete;
        Water &operator=(const Water &) = delete;

        void setStyle(WaterStyle style) noexcept;

        void setColor(Color deep) noexcept { deep_ = deep; }
        Color getColor() const noexcept { return deep_; }

        void setShallow(Color shore) noexcept { shallow_ = shore; }
        Color getShallow() const noexcept { return shallow_; }

        void setClarity(float metres) noexcept { clarity_ = clamp(metres, 0.0f, 60.0f); }
        float getClarity() const noexcept { return clarity_; }

        void setSky(float amount) noexcept { sky_ = clamp(amount, 0.0f, 1.0f); }
        float getSky() const noexcept { return sky_; }

        void setGlint(float amount) noexcept { glint_ = clamp(amount, 0.0f, 1.0f); }
        float getGlint() const noexcept { return glint_; }

        void setFoam(float amount) noexcept { foam_ = clamp(amount, 0.0f, 1.0f); }
        float getFoam() const noexcept { return foam_; }

        void setWaves(float amount) noexcept { waves_ = clamp(amount, 0.0f, 1.0f); }
        float getWaves() const noexcept { return waves_; }

        void setWaveLength(float metres) noexcept { length_ = clamp(metres, 0.3f, 40.0f); }
        float getWaveLength() const noexcept { return length_; }

        void setSpeed(float k) noexcept { speed_ = clamp(k, 0.0f, 8.0f); }
        float getSpeed() const noexcept { return speed_; }

        void setFlow(float degrees) noexcept { flow_ = degrees; }
        float getFlow() const noexcept { return flow_; }

        void setSight(float metres) noexcept { sight_ = clamp(metres, 1.0f, 200.0f); }
        float getSight() const noexcept { return sight_; }

        void setUnderwater(bool on) noexcept { underwaterOn_ = on; }
        bool hasUnderwater() const noexcept { return underwaterOn_; }

        void splash(const Vector3 &at, float strength = 1.0f) noexcept;
        void setDrops(Particles *fx) noexcept { drops_ = fx; }
        bool cast(const Vector3 &from, const Vector3 &dir, float maxDist, Vector3 &hit) const noexcept;

        bool submerged() const noexcept { return submerged_; }
        bool onSurface() const noexcept { return straddle_; }
        float level() const noexcept { return level_; }
        float height(float x, float z) const noexcept;
        Vector3 normal(float x, float z) const noexcept;
        void bob(MeshInstance *object, float yawDeg = 0.0f, float sink = 0.0f) const noexcept;

    private:
        friend class Renderer;

        static constexpr int kWaves = 8;
        static constexpr int kMaxBodies = 2;
        static constexpr int kSnow = 36;
        static constexpr int kRipples = 8;
        static constexpr int kChunkRows = 4;

        struct Body
        {
            const MeshInstance *instance;
            float level;
            float minX, maxX, minZ, maxZ;
            uint16_t faces;
            int8_t twoSided;
        };

        static constexpr int kTris = 24;
        struct TriCache
        {
            const MeshInstance *inst;
            Rasterizer::WaterTri *tri;
            Vector3 *verts;
            uint32_t frame;
            uint32_t vertFrame;
            uint16_t capacity;
            uint16_t n;
            bool live;
            bool complete;
        };
        TriCache *cacheFor(const MeshInstance *instance) noexcept;

        void beginFrame(Renderer &r, float dt) noexcept;
        void note(const MeshInstance *instance, uint16_t faces, float level, float minX, float maxX, float minZ,
                  float maxZ) noexcept;
        Body *find(const MeshInstance *instance) noexcept;
        struct Shade;
        void shade(Renderer &r, float level, int detail, Shade &s) const noexcept;
        void buildRows(const Shade &s, int first, int last, Simd::WaterRow *rows) const noexcept;
        void drawRipples(const Shade &s, int first, int last, const Simd::WaterRow *rows) const noexcept;
        void wobble(uint16_t *band, int bandTop, int part) const noexcept;
        void finishBand(Renderer &r, uint16_t *band, int bandTop) const noexcept;
        void surfaceRows(const void *job, int part) const noexcept;
        void tintBand(uint16_t *band, int bandTop, const uint8_t *rows, int part) const noexcept;
        void drawSnow(Renderer &r, uint16_t *band, int bandTop) const noexcept;

        Color deep_ = rgb(26, 70, 70);
        Color shallow_ = rgb(92, 138, 112);
        float clarity_ = 2.5f;
        float sky_ = 0.72f;
        float glint_ = 1.0f;
        float foam_ = 0.5f;
        float waves_ = 0.45f;
        float length_ = 3.0f;
        float speed_ = 1.0f;
        float flow_ = 30.0f;
        float sight_ = 14.0f;
        bool underwaterOn_ = true;

        bool straddle_ = false;
        float surf_ = 0.0f;
        float depthNow_ = 0.0f;
        Color tintBottom_;
        uint8_t tintA0_ = 0, tintA1_ = 0;
        bool submerged_ = false;
        float level_ = 0.0f;
        float light_ = 1.0f;
        Color fog_;
        Color skyTop_;

        float dirX_[kWaves] = {};
        float dirZ_[kWaves] = {};
        float cycles_[kWaves] = {};
        float amp_[kWaves] = {};
        float phase_[kWaves] = {};
        uint32_t frame_ = 0;
        mutable Rasterizer::detail::FogState *waterFog_ = nullptr;
        float clock_ = 0.0f;

        struct Ripple
        {
            float x, z, age, power;
        };
        Particles *drops_ = nullptr;
        Ripple ripples_[kRipples] = {};
        int rippleCount_ = 0;

        Body body_[kMaxBodies] = {};
        Body next_[kMaxBodies] = {};
        TriCache tris_[kMaxBodies] = {};
        int bodyCount_ = 0;
        int nextCount_ = 0;
    };
}
