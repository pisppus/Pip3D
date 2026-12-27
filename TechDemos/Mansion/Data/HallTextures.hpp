/*
 * Pip3D demo data: HallTextures
 * Generated for the Mansion. Do not edit.
 */

#pragma once

#include "Resources/Texture.hpp"

namespace pip3D
{
    namespace detail
    {
        alignas(64) inline constexpr uint8_t kHallTexels[] = {
#ifdef __INTELLISENSE__
0
#else
#embed "HallTextures.bin"
#endif
        };

        inline Texture hallPage(uint32_t at, uint8_t v, bool cutout)
        {
            const uint16_t *p = reinterpret_cast<const uint16_t *>(kHallTexels) + at;
            return {p, p + (256u << v), 8, v, 3, cutout, true};
        }
    }

    inline const Texture g_hall00Texture = detail::hallPage(0u, 8, false);
    inline const Texture g_hall01Texture = detail::hallPage(87040u, 8, false);
    inline const Texture g_hall02Texture = detail::hallPage(174080u, 8, false);
    inline const Texture g_hall03Texture = detail::hallPage(261120u, 8, false);
    inline const Texture g_hall04Texture = detail::hallPage(348160u, 8, false);
    inline const Texture g_hall05Texture = detail::hallPage(435200u, 8, false);
    inline const Texture g_hall06Texture = detail::hallPage(522240u, 8, false);
    inline const Texture g_hall07Texture = detail::hallPage(609280u, 8, false);
    inline const Texture g_hall08Texture = detail::hallPage(696320u, 8, false);
    inline const Texture g_hall09Texture = detail::hallPage(783360u, 8, false);
    inline const Texture g_hall10Texture = detail::hallPage(870400u, 8, false);
    inline const Texture g_hall11Texture = detail::hallPage(957440u, 8, false);
    inline const Texture g_hall12Texture = detail::hallPage(1044480u, 8, false);
    inline const Texture g_hall13Texture = detail::hallPage(1131520u, 8, false);
    inline const Texture g_hall14Texture = detail::hallPage(1218560u, 8, false);
    inline const Texture g_hall15Texture = detail::hallPage(1305600u, 8, false);
    inline const Texture g_hall16Texture = detail::hallPage(1392640u, 8, false);
    inline const Texture g_hall17Texture = detail::hallPage(1479680u, 8, false);
    inline const Texture g_hall18Texture = detail::hallPage(1566720u, 8, false);
    inline const Texture g_hall19Texture = detail::hallPage(1653760u, 8, false);
    inline const Texture g_hall20Texture = detail::hallPage(1740800u, 8, false);
    inline const Texture g_hall21Texture = detail::hallPage(1827840u, 8, false);
    inline const Texture g_hall22Texture = detail::hallPage(1914880u, 8, false);
    inline const Texture g_hall23Texture = detail::hallPage(2001920u, 8, false);
    inline const Texture g_hall24Texture = detail::hallPage(2088960u, 8, false);
    inline const Texture g_hall25Texture = detail::hallPage(2176000u, 8, false);
    inline const Texture g_hall26Texture = detail::hallPage(2263040u, 8, false);
    inline const Texture g_hall27Texture = detail::hallPage(2350080u, 8, false);
    inline const Texture g_hall28Texture = detail::hallPage(2437120u, 8, false);
    inline const Texture g_hall29Texture = detail::hallPage(2524160u, 8, true);
    inline const Texture g_hall30Texture = detail::hallPage(2611200u, 8, true);
    inline const Texture g_hall31Texture = detail::hallPage(2698240u, 6, true);
}
