#pragma once

#include <cstdint>

#include "Core/Platform.hpp"
#include "Math/Color.hpp"
#include "Math/Vector.hpp"
#include "Rendering/Frame/Projection.hpp"
#include "Rendering/Lighting/Lamps/Lamps.hpp"

namespace pip3D
{
    struct Shaft
    {
        Vector3 position = Vector3(0.0f, 2.0f, 0.0f);
        Vector3 direction = Vector3(0.0f, -1.0f, 0.0f);
        Vector3 sideA = Vector3(0.0f, 0.0f, 0.0f);
        Vector3 sideB = Vector3(0.0f, 0.0f, 0.0f);
        Color color = WHITE;
        float range = 8.0f;
        float angle = 25.0f;
        float soft = 0.7f;
        float intensity = 1.0f;
    };

    inline Shaft spotShaft(const Vector3 &position, const Vector3 &direction, const Color &color, float range,
                           float angleDeg, float intensity = 1.0f)
    {
        Shaft s;
        s.position = position;
        s.direction = direction;
        s.color = color;
        s.range = range;
        s.angle = angleDeg;
        s.intensity = intensity;
        return s;
    }

    inline Shaft windowShaft(const Vector3 &corner, const Vector3 &sideA, const Vector3 &sideB,
                             const Vector3 &direction, const Color &color, float range, float intensity = 1.0f)
    {
        Shaft s;
        s.position = corner;
        s.sideA = sideA;
        s.sideB = sideB;
        s.direction = direction;
        s.color = color;
        s.range = range;
        s.angle = 0.0f;
        s.soft = 0.35f;
        s.intensity = intensity;
        return s;
    }

    class Shafts
    {
    public:
        static constexpr int kMax = 8;

        void setEnabled(bool on);
        bool isEnabled() const { return enabled_; }

        void setDensity(float d) { density_ = clamp(d, 0.0f, 4.0f); }
        float getDensity() const { return density_; }

        void setGlare(float g) { glare_ = clamp(g, 0.0f, 1.0f); }
        float getGlare() const { return glare_; }

        int add(const Shaft &shaft)
        {
            if (n_ >= kMax)
                return -1;
            list_[n_] = shaft;
            return n_++;
        }

        Shaft *get(int id) { return (id >= 0 && id < n_) ? &list_[id] : nullptr; }

        void remove(int id)
        {
            if (id < 0 || id >= n_)
                return;
            for (int i = id; i + 1 < n_; ++i)
                list_[i] = list_[i + 1];
            --n_;
        }

        void clear() { n_ = 0; }
        int count() const { return n_; }

    private:
        friend class Renderer;

        Shaft list_[kMax];
        int n_ = 0;
        bool enabled_ = false;
        float density_ = 1.0f;
        float glare_ = 0.5f;
    };
}

namespace pip3D::detail
{
    struct ShaftFrame
    {
        uint16_t *band;
        const uint16_t *depth;
        const ScreenProjector *view;
        float zNear;
        const Shaft *shafts;
        int shaftCount;
        const Lamp *lamps;
        int lampCount;
        float clock;
        float density;
        float glare;
    };

    void drawShafts(const ShaftFrame &frame);
    void releaseShafts();

    using ShaftsDraw = void (*)(const ShaftFrame &);
    extern ShaftsDraw g_shaftsDraw;
}
