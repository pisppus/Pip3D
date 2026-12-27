#pragma once

#include <cstdint>

#include "Core/Display.hpp"
#include "Core/Platform.hpp"
#include "Math/Vector.hpp"
#include "Resources/CubeMap.hpp"

namespace pip3D
{
    class Renderer;
    struct GlossFloor
    {
        Vector3 corner = Vector3(0.0f, 0.0f, 0.0f);
        float sizeX = 0.0f, sizeZ = 0.0f;
        const CubeMap *map = nullptr;
        float amount = 0.25f;
        float edge = 0.8f;
        bool hole = false;
    };

    inline GlossFloor glossFloor(const Vector3 &corner, float sizeX, float sizeZ, const CubeMap *map, float amount = 0.25f)
    {
        GlossFloor f;
        f.corner = corner;
        f.sizeX = sizeX;
        f.sizeZ = sizeZ;
        f.map = map;
        f.amount = amount;
        return f;
    }

    class Gloss
    {
    public:
        static constexpr int kMax = 8;

        void setEnabled(bool on);
        bool isEnabled() const { return enabled_; }

        int add(const GlossFloor &floor)
        {
            if (n_ >= kMax)
                return -1;
            list_[n_] = floor;
            return n_++;
        }
        GlossFloor *get(int id) { return id >= 0 && id < n_ ? &list_[id] : nullptr; }
        void clear() { n_ = 0; }
        int count() const { return n_; }

    private:
        friend class Renderer;

        GlossFloor list_[kMax];
        int n_ = 0;
        bool enabled_ = false;
    };
}

namespace pip3D::detail
{
    struct GlossPass
    {
        void (*draw)(Renderer &, const GlossFloor *, int);
        bool (*begin)(Renderer &, const GlossFloor *, int, const DisplayConfig *windows);
        void (*finish)(int part);
    };
    extern const GlossPass *g_gloss;
}
