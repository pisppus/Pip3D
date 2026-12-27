/*
 * Pip3D demo data: WeaponTextures
 * Generated for the Mansion. Do not edit.
 */

#pragma once

#include "Math/Vector.hpp"
#include "Resources/Texture.hpp"

namespace pip3D
{
    namespace detail
    {
        alignas(64) inline constexpr uint8_t kWeaponTexels[] = {
#ifdef __INTELLISENSE__
0
#else
#embed "WeaponTextures.bin"
#endif
        };
    }

    inline const Texture g_weapongunTexture{reinterpret_cast<const uint16_t *>(detail::kWeaponTexels) + 0, reinterpret_cast<const uint16_t *>(detail::kWeaponTexels) + 65536, 8, 8, 2, false, true};
    inline const Texture g_weaponarmTexture{reinterpret_cast<const uint16_t *>(detail::kWeaponTexels) + 86016, reinterpret_cast<const uint16_t *>(detail::kWeaponTexels) + 151552, 8, 8, 2, false, true};
}
