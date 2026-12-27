#pragma once

#include <cstdint>

#include "Rendering/Decals/Decals.hpp"

namespace pip3D::detail::decals
{
    struct Slot
    {
        Vector3 pos;
        Vector3 axis[3];
        const DecalMap *map;
        const AffineMatrix *anchor;
        float size, half;
        float life, age;
        uint16_t tr, tg, tb;
        uint8_t alpha, mode, cells, cell, lit;
    };
    static_assert(sizeof(void *) != 4 || sizeof(Slot) == 84, "Slot must stay compact");

    struct Look
    {
        float t[3];
        float g0[3], gu[3], gv[3];
        int16_t hull[8][2];
        const uint16_t *tex;
        uint32_t base;
        int16_t left, right, top, bottom;
        uint16_t cellN, key, strength, zLo, zSpan;
        uint8_t shift, hn, color, shade, smooth, live;
        int32_t c[3];
        float fRc;
        int16_t fcc, fkx;
        uint8_t fast, fn, fsx, fsar[3];
    };
    static_assert(sizeof(void *) != 4 || sizeof(Look) == 140, "Look must stay compact");

    constexpr int kMaxHull = 8;
    constexpr float kHullScale = 8.0f;
    constexpr float kHullLimit = 3900.0f;

    struct Pass
    {
        const Look *looks;
        const uint8_t *list;
        int count;
        uint16_t *band;
        const uint16_t *depth;
        int bandTop;
    };

    void paintPart(void *pass, int part);
}
