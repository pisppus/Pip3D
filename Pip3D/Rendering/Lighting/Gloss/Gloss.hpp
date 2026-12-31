#pragma once

#include <cstdint>

#include "Math/Vector.hpp"

namespace pip3D
{
    class Renderer;
    struct CubeMap;
    struct GlossFloor
    {
        Vector3 corner = Vector3(0.0f, 0.0f, 0.0f);
        float sizeX = 0.0f, sizeZ = 0.0f;
        const CubeMap *map = nullptr;
        float amount = 0.25f;
        float edge = 0.8f;
        bool soft = false;
        uint8_t probesX = 0, probesZ = 0;
    };

    constexpr GlossFloor glossFloor(const Vector3 &corner, float sizeX, float sizeZ, const CubeMap *map,
                                    float amount = 0.25f, float edge = 0.8f)
    {
        return {corner, sizeX, sizeZ, map, amount, edge};
    }

    class Gloss
    {
    public:
        static constexpr int kMax = 8;

        void setEnabled(bool on);
        bool isEnabled() const { return enabled_; }

        int add(const GlossFloor &floor);
        bool cut(const Vector3 &corner, float sizeX, float sizeZ);
        GlossFloor *get(int id) { return const_cast<GlossFloor *>(static_cast<const Gloss &>(*this).get(id)); }
        const GlossFloor *get(int id) const { return id >= 0 && id < n_ && !(cuts_ & (1u << id)) ? &list_[id] : nullptr; }
        void clear() { n_ = cuts_ = 0; }

    private:
        friend class Renderer;

        GlossFloor list_[kMax]{};
        uint8_t n_ = 0, cuts_ = 0;
        bool enabled_ = false;
    };
}
