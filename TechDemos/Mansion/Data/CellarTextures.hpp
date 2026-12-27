/*
 * Pip3D demo data: CellarTextures
 * Generated for the Mansion. Do not edit.
 */

#pragma once

#include "Resources/Texture.hpp"

namespace pip3D
{
    namespace detail
    {
        alignas(64) inline constexpr uint8_t kCellarTexels[] = {
#ifdef __INTELLISENSE__
0
#else
#embed "CellarTextures.bin"
#endif
        };

        inline Texture cellarPage(uint32_t at, uint8_t v, bool cutout)
        {
            const uint16_t *p = reinterpret_cast<const uint16_t *>(kCellarTexels) + at;
            return {p, p + (256u << v), 8, v, 3, cutout, true};
        }
    }

    inline const Texture g_cellar00Texture = detail::cellarPage(0u, 8, false);
    inline const Texture g_cellar01Texture = detail::cellarPage(87040u, 8, false);
    inline const Texture g_cellar02Texture = detail::cellarPage(174080u, 8, false);
    inline const Texture g_cellar03Texture = detail::cellarPage(261120u, 8, false);
    inline const Texture g_cellar04Texture = detail::cellarPage(348160u, 8, false);
    inline const Texture g_cellar05Texture = detail::cellarPage(435200u, 8, false);
    inline const Texture g_cellar06Texture = detail::cellarPage(522240u, 8, false);
    inline const Texture g_cellar07Texture = detail::cellarPage(609280u, 8, false);
    inline const Texture g_cellar08Texture = detail::cellarPage(696320u, 8, false);
    inline const Texture g_cellar09Texture = detail::cellarPage(783360u, 8, false);
    inline const Texture g_cellar10Texture = detail::cellarPage(870400u, 8, false);
    inline const Texture g_cellar11Texture = detail::cellarPage(957440u, 8, false);
    inline const Texture g_cellar12Texture = detail::cellarPage(1044480u, 8, true);
}
