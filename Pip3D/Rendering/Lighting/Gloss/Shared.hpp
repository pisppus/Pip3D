#pragma once

#include "Rendering/Lighting/Gloss/Gloss.hpp"

namespace pip3D
{
    struct DisplayConfig;
}

namespace pip3D::detail::gloss
{
    struct Span
    {
        int lo, hi;
    };

    struct View
    {
        Vector3 eye, ray, across, down;
        float scale, invX, invZ;
    };

    struct Band
    {
        View view;
        const GlossFloor *list;
        uint16_t *frame;
        const uint16_t *depth;
        unsigned floors, cuts;
    };

    void paintFloor(const Band &band, const GlossFloor &floor, Span window, int from, int to);

    struct Pass
    {
        void (*draw)(Renderer &, const GlossFloor *, int, uint8_t cuts);
        bool (*begin)(Renderer &, const GlossFloor *, int, uint8_t cuts, const DisplayConfig *);
        void (*enter)(int side);
        uint32_t (*finish)(int side);
    };

    extern const Pass *g_pass;
}
