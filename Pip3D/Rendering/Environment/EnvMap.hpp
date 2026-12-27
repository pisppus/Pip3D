#pragma once

#include <cstdint>

#include "Math/Vector.hpp"
#include "Math/Color.hpp"
#include "Rendering/Environment/Sky.hpp"
#include "Resources/CubeMap.hpp"

namespace pip3D
{
    class EnvMap
    {
    public:
        EnvMap() noexcept = default;
        ~EnvMap() { release(); }
        EnvMap(const EnvMap &) = delete;
        EnvMap &operator=(const EnvMap &) = delete;

        bool create(uint8_t shift = 6) noexcept;
        void release() noexcept;

        bool valid() const noexcept { return map_.valid(); }
        const CubeMap &map() const noexcept { return map_; }

        uint16_t *face(int index) noexcept
        {
            ++map_.stamp;
            return const_cast<uint16_t *>(map_.face(index));
        }

        void fill(Color color) noexcept;

        void drawSky(const Sky &sky, const Vector3 &toSun, Color sunColor, float power, int first = 0,
                     int count = 6) noexcept;

    private:
        CubeMap map_;
        void *memory_ = nullptr;
    };
}
