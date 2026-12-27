/*
 * Pip3D demo data: ParlourTextures
 * Generated for the Mansion. Do not edit.
 */

#pragma once

#include "Resources/Texture.hpp"

namespace pip3D
{
    namespace detail
    {
        alignas(64) inline constexpr uint8_t kParlourTexels[] = {
#ifdef __INTELLISENSE__
0
#else
#embed "ParlourTextures.bin"
#endif
        };

        inline Texture parlourPage(uint32_t at, uint8_t v, bool cutout)
        {
            const uint16_t *p = reinterpret_cast<const uint16_t *>(kParlourTexels) + at;
            return {p, p + (256u << v), 8, v, 3, cutout, true};
        }
    }

    inline const Texture g_parlour00Texture = detail::parlourPage(0u, 8, false);
    inline const Texture g_parlour01Texture = detail::parlourPage(87040u, 8, false);
    inline const Texture g_parlour02Texture = detail::parlourPage(174080u, 8, false);
    inline const Texture g_parlour03Texture = detail::parlourPage(261120u, 8, false);
    inline const Texture g_parlour04Texture = detail::parlourPage(348160u, 8, false);
    inline const Texture g_parlour05Texture = detail::parlourPage(435200u, 8, false);
    inline const Texture g_parlour06Texture = detail::parlourPage(522240u, 8, false);
    inline const Texture g_parlour07Texture = detail::parlourPage(609280u, 8, false);
    inline const Texture g_parlour08Texture = detail::parlourPage(696320u, 8, false);
    inline const Texture g_parlour09Texture = detail::parlourPage(783360u, 8, false);
    inline const Texture g_parlour10Texture = detail::parlourPage(870400u, 8, false);
    inline const Texture g_parlour11Texture = detail::parlourPage(957440u, 8, false);
    inline const Texture g_parlour12Texture = detail::parlourPage(1044480u, 8, false);
    inline const Texture g_parlour13Texture = detail::parlourPage(1131520u, 8, false);
    inline const Texture g_parlour14Texture = detail::parlourPage(1218560u, 6, false);
    inline const Texture g_parlour15Texture = detail::parlourPage(1240320u, 8, true);
    inline const Texture g_parlour16Texture = detail::parlourPage(1327360u, 7, true);
}
