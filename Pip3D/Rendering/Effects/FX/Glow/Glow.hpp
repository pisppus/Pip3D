#pragma once

#include <cstddef>
#include <cstdint>

#include "Core/List.hpp"
#include "Math/Color.hpp"
#include "Math/Vector.hpp"
#include "Rendering/Lighting/Lamps/Lamps.hpp"

namespace pip3D
{
    class Renderer;
    class MeshInstance;
    class Bloom;
    class Glow;
    namespace detail
    {
        using GlowCollect = bool (*)(Glow &, Renderer &, const uint16_t *, int, uint16_t *);
        extern GlowCollect g_glowCollect;
    }

    class GlowPoint
    {
    public:
        Vector3 position;
        Color color = WHITE;
        float radius = 0.1f;
        float intensity = 1.0f;

    private:
        friend class Glow;
        float sx_ = 0.0f, sy_ = 0.0f, reach_ = 0.0f, light_ = 0.0f;
        uint16_t code_ = 0;
        uint8_t shown_ = 0;
        bool seen_ = false;
        bool on_ = false;
    };

    class Glow
    {
    public:
        static constexpr size_t kMaxPoints = 32;
        static constexpr int kMaxLamps = 8;

        Glow() = default;
        ~Glow() { release(); }
        Glow(const Glow &) = delete;
        Glow &operator=(const Glow &) = delete;

        void setEnabled(bool on) noexcept;
        bool isEnabled() const noexcept { return enabled_; }

        void setIntensity(float value) noexcept { intensity_ = clamp(value, 0.0f, 2.0f); }
        float getIntensity() const noexcept { return intensity_; }

        void setSize(float value) noexcept { size_ = clamp(value, 0.0f, 1.0f); }
        float getSize() const noexcept { return size_; }

        int add(const Vector3 &position, float radius, Color color, float intensity = 1.0f);
        GlowPoint *get(int id) noexcept;
        void remove(int id) noexcept;
        void clear() noexcept { points_.clear(); }
        int count() const noexcept { return static_cast<int>(points_.size()); }

        int visibleCount() const noexcept { return shown_; }

        void setLamps(bool on) noexcept { lampsOn_ = on; }
        bool isLamps() const noexcept { return lampsOn_; }

        void setLampStrength(float value) noexcept { lampStrength_ = clamp(value, 0.0f, 4.0f); }
        float getLampStrength() const noexcept { return lampStrength_; }

        void setLampRange(float value) noexcept { lampRange_ = clamp(value, 0.25f, 4.0f); }
        float getLampRange() const noexcept { return lampRange_; }

        void setMaxLamps(int count) noexcept { maxLamps_ = clamp(count, 0, kMaxLamps); }
        int getMaxLamps() const noexcept { return maxLamps_; }
        int lampCount() const noexcept { return lampCount_; }

    private:
        friend class Renderer;
        friend class Bloom;

        static constexpr float kGain = 0.7f;
        static constexpr float kWhite = 0.15f;

        struct Item
        {
            MeshInstance *inst;
            int16_t x0, y0, x1, y1;
            uint16_t codeLo, codeHi;
            bool small;
            bool seen;
        };
        struct Pass;

        bool active() const noexcept { return enabled_ && intensity_ > 0.0f && detail::g_glowCollect; }
        void plan(Renderer &r);
        bool collect(Renderer &r, const uint16_t *band, int bandTop, uint16_t *sums);
        void collectMesh(Renderer &r, Item &it, Pass &ps);
        static void facePart(void *user, int part);
        static void rectPart(void *user, int part);
        void collectPoint(Renderer &r, GlowPoint &p, int bandTop, uint16_t *sums);
        void collectLamps(Renderer &r);
        bool lampOf(Renderer &r, MeshInstance &inst, Lamp &lamp, float &score) const;
        const Lamp *lamps() const noexcept { return lamps_; }
        bool reserve() noexcept;
        void release() noexcept;

        detail::List<GlowPoint> points_;
        detail::List<Item> items_;
        Vector3 *verts_ = nullptr;
        uint16_t *codes_ = nullptr;
        float intensity_ = 1.0f;
        float size_ = 0.2f;
        uint32_t frame_ = 0xFFFFFFFFu;
        int shown_ = 0;
        bool enabled_ = false;

        Lamp lamps_[kMaxLamps];
        int lampCount_ = 0;
        uint32_t lampFrame_ = 0xFFFFFFFFu;
        float lampStrength_ = 1.0f;
        float lampRange_ = 1.0f;
        int maxLamps_ = 4;
        bool lampsOn_ = true;
    };
}
