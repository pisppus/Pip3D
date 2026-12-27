#pragma once

#include <cstddef>
#include <cstdint>

#include "Core/List.hpp"
#include "Math/Color.hpp"
#include "Math/Vector.hpp"

namespace pip3D
{
    class Renderer;
    class ZBuffer;
    class MeshInstance;
    enum FlareShape : uint8_t
    {
        Orb,
        Halo,
        Ring,
        Disc,
        Gauss,
        Tail,
        Streak,
    };

    enum FlareStyle : uint8_t
    {
        Natural,
        Cinematic,
        Pastel,
        Prism,
        Minimal,
    };

    struct FlareElement
    {
        float pos;
        float size;
        float alpha;
        FlareShape shape;
        Color color;
    };

    namespace detail
    {
        constexpr size_t kFlareMaxElements = 12;

        struct FlareTrack
        {
            struct Slot
            {
                int16_t x, y, r;
                uint8_t alpha;
                uint8_t shape;
                uint16_t color;
            };

            Slot slots[kFlareMaxElements];
            size_t slotCount = 0;
            bool sampling = false;
            float visibility = 0.0f;
            float coverage = 1.0f;
            float x = 0.0f, y = 0.0f;
            float diskRadius = 1.0f;
            float scale = 1.0f;
            uint16_t depth = 0;
        };
    }

    struct FlareSource
    {
        Vector3 position;
        MeshInstance *instance = nullptr;
        float radius = 0.1f;
        Color color = WHITE;
        float intensity = 1.0f;
        float scale = 1.0f;
        bool enabled = true;

        float visibility() const noexcept { return track_.visibility; }

    private:
        friend class LensFlare;
        friend class Renderer;
        detail::FlareTrack track_;
    };

    class LensFlare
    {
    public:
        static constexpr size_t kMaxElements = detail::kFlareMaxElements;
        static constexpr size_t kMaxSources = 8;

        LensFlare() noexcept { reset(); }

        void setEnabled(bool on) noexcept { enabled_ = on; }
        bool isEnabled() const noexcept { return enabled_; }

        void setIntensity(float value) noexcept { intensity_ = value < 0.0f ? 0.0f : (value > 2.0f ? 2.0f : value); }
        float getIntensity() const noexcept { return intensity_; }

        void setStyle(FlareStyle style) noexcept;
        FlareStyle getStyle() const noexcept { return style_; }

        void setElements(const FlareElement *list, size_t count) noexcept;
        size_t getElementCount() const noexcept { return count_; }
        const FlareElement *getElements() const noexcept { return elements_; }

        void setSunFlare(bool on) noexcept { sun_ = on; }
        bool hasSunFlare() const noexcept { return sun_; }

        int addSource(const Vector3 &position, float radius, Color color = WHITE, float intensity = 1.0f);
        int addSource(MeshInstance *instance, float intensity = 1.0f);
        FlareSource *getSource(int id) noexcept;
        void removeSource(int id) noexcept;
        void clearSources() noexcept { sources_.clear(); }
        size_t sourceCount() const noexcept { return sources_.size(); }

        void reset() noexcept;

        float getSunVisibility() const noexcept { return sunTrack_.visibility; }

    private:
        friend class Renderer;

        void beginFrame(float dt) noexcept;
        void follow(detail::FlareTrack &t, const Vector3 *screen, float diskRadius, float strength, Color tint) noexcept;
        void buildSlots(detail::FlareTrack &t, float diskRadius, float strength, Color tint) const noexcept;
        static float sampleCoverage(const detail::FlareTrack &t, const ZBuffer &zbuf, int bandTop) noexcept;
        void draw(uint16_t *fb, const ZBuffer &zbuf, int bandTop, int bandBottom) noexcept;
        static void drawPart(void *user, int part);

        FlareElement elements_[kMaxElements];
        detail::List<FlareSource> sources_;
        detail::FlareTrack sunTrack_;
        size_t count_ = 0;
        FlareStyle style_ = FlareStyle::Natural;
        float intensity_ = 1.0f;
        float dt_ = 1.0f / 60.0f;
        bool enabled_ = false;
        bool sun_ = true;
        uint32_t frame_ = 0;
    };
}
