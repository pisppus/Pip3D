#pragma once

#include <cstdint>

#include "Rendering/Effects/FX/Glow/Glow.hpp"

#include "Core/Platform.hpp"
#include "Geometry/Mesh.hpp"
#include "Resources/Texture.hpp"

namespace pip3D::detail::glow
{
    struct Colour
    {
        float r, g, b;
    };

    PIP3D_FORCE_INLINE Colour unpack(uint16_t c) noexcept
    {
        return {static_cast<float>((c >> 11) & 0x1Fu) * (255.0f / 31.0f), static_cast<float>((c >> 5) & 0x3Fu) * (255.0f / 63.0f),
                static_cast<float>(c & 0x1Fu) * (255.0f / 31.0f)};
    }

    PIP3D_FORCE_INLINE uint8_t byteOf(float v) noexcept { return static_cast<uint8_t>(clamp(v, 0.0f, 255.0f) + 0.5f); }

    struct Shape
    {
        float a, b, c;
        Vector3 normal;
        bool flat;
    };

    Shape shapeOf(MeshInstance &inst, const Mesh &mesh) noexcept;
    Colour textureMean(const Texture &t) noexcept;
}
