/*
 * Pip3D demo data: LibraryTextures
 * Generated for the Mansion. Do not edit.
 */

#pragma once

#include "Resources/Texture.hpp"

namespace pip3D
{
    namespace detail
    {
        alignas(64) inline constexpr uint8_t kLibraryTexels[] = {
#ifdef __INTELLISENSE__
0
#else
#embed "LibraryTextures.bin"
#endif
        };

        inline Texture libraryPage(uint32_t at, uint8_t v, bool cutout)
        {
            const uint16_t *p = reinterpret_cast<const uint16_t *>(kLibraryTexels) + at;
            return {p, p + (256u << v), 8, v, 3, cutout, true};
        }
    }

    inline const Texture g_library00Texture = detail::libraryPage(0u, 8, false);
    inline const Texture g_library01Texture = detail::libraryPage(87040u, 8, false);
    inline const Texture g_library02Texture = detail::libraryPage(174080u, 8, false);
    inline const Texture g_library03Texture = detail::libraryPage(261120u, 8, false);
    inline const Texture g_library04Texture = detail::libraryPage(348160u, 8, false);
    inline const Texture g_library05Texture = detail::libraryPage(435200u, 8, false);
    inline const Texture g_library06Texture = detail::libraryPage(522240u, 8, false);
    inline const Texture g_library07Texture = detail::libraryPage(609280u, 8, false);
    inline const Texture g_library08Texture = detail::libraryPage(696320u, 8, false);
    inline const Texture g_library09Texture = detail::libraryPage(783360u, 8, false);
    inline const Texture g_library10Texture = detail::libraryPage(870400u, 8, false);
    inline const Texture g_library11Texture = detail::libraryPage(957440u, 8, false);
    inline const Texture g_library12Texture = detail::libraryPage(1044480u, 8, false);
    inline const Texture g_library13Texture = detail::libraryPage(1131520u, 8, false);
    inline const Texture g_library14Texture = detail::libraryPage(1218560u, 8, false);
    inline const Texture g_library15Texture = detail::libraryPage(1305600u, 8, false);
    inline const Texture g_library16Texture = detail::libraryPage(1392640u, 7, false);
    inline const Texture g_library17Texture = detail::libraryPage(1436160u, 8, true);
    inline const Texture g_library18Texture = detail::libraryPage(1523200u, 7, true);
}
