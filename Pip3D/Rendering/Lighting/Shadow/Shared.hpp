#pragma once

#include <algorithm>
#include <cstdint>

#include "Core/Platform.hpp"
#include "Core/Display.hpp"
#include "Rendering/Mesh/Instance.hpp"
#include "Rendering/Lighting/Shadow/Shadow.hpp"

namespace pip3D::detail::shadows
{
    inline constexpr int kWidth = SURFACE_WIDTH;
    inline constexpr int kRows = SCREEN_BAND_HEIGHT;
    inline constexpr int kBlock = 8;
    inline constexpr int kCell = 8;
    inline constexpr int kThreaded = 1200;
    inline constexpr int kHullMax = 10;
    inline constexpr int kMaxPieces = 4;
    inline constexpr int kLightEdges = 12;
    inline constexpr int kProxyPoints = 64;
    inline constexpr float kReach = 5.0f;

    struct Edge
    {
        float nx, ny, c, s;
    };

    struct Piece
    {
        float cx, cy, r;
        float sMin, sMax;
        float g0, gu, gv;
        float umin, umax, vmin, vmax;
        uint8_t first, count;
        uint16_t pad;
    };

    struct Shape
    {
        uint8_t pieces, edges;
        uint16_t pad;
        float sMin, sMax;

        Piece *piece() { return reinterpret_cast<Piece *>(this + 1); }
        const Piece *piece() const { return reinterpret_cast<const Piece *>(this + 1); }
        Edge *edge() { return reinterpret_cast<Edge *>(piece() + pieces); }
        const Edge *edge() const { return reinterpret_cast<const Edge *>(piece() + pieces); }
        static size_t bytes(int pieces, int edges)
        {
            return sizeof(Shape) + static_cast<size_t>(pieces) * sizeof(Piece) + static_cast<size_t>(edges) * sizeof(Edge);
        }
    };

    struct Proxy
    {
        const Mesh *mesh;
        uint32_t sig;
        uint32_t used;
        float ox, oy, oz;
        float hx, hy, hz;
        uint16_t total;
        uint8_t groups;
        uint8_t count[kMaxPieces];
        uint8_t pad;

        int16_t *pts() { return reinterpret_cast<int16_t *>(this + 1); }
        const int16_t *pts() const { return reinterpret_cast<const int16_t *>(this + 1); }
        static size_t bytes(int points) { return sizeof(Proxy) + static_cast<size_t>(points) * 6u; }
    };

    struct Caster
    {
        const MeshInstance *inst;
        const Shape *shape;
        float u0, uc, ux, uy;
        float v0, vc, vx, vy;
        float s0, sc, sx, sy;
        float wc, wg, aaK;
        float str255, sFar, invFade, margin;
        float gate[kMaxPieces][4];
        uint8_t coarse[kMaxPieces];
        int16_t y0, y1;
        uint8_t hullCount;
        float hx[kHullMax], hy[kHullMax];
    };

    struct Slot
    {
        const MeshInstance *owner;
        const Mesh *mesh;
        uint32_t sig;
        uint32_t version;
        uint32_t used;
        Vector3 light;
        Shape *shape;
        int cap;
    };

    struct Candidate
    {
        const MeshInstance *inst;
        float score;
    };

    struct Frame
    {
        View view;
        float cx, cy, xo, wScale;
        Vector3 c1, c2, c3;
        uint16_t col[3];
        bool fog;
    };

    struct Unit
    {
        const Caster *c;
        const Piece *p;
        const Edge *e;
        int16_t a, b;
        uint8_t piece;
    };

    inline constexpr int kGrow = 8;
    inline constexpr int kUnitsExtra = 6;

    struct Context
    {
        Frame frame;
        uint32_t stamp;
        int candidates;
        int count;
        int cap;
        Candidate *cand;
        Slot *slots;
        Proxy **proxies;
        Caster *casters;
        Unit *units[2];

        int maxUnits() const { return cap + kUnitsExtra; }
        static size_t bytes(int cap)
        {
            return sizeof(Context) +
                   static_cast<size_t>(cap) * (sizeof(Candidate) + sizeof(Slot) + sizeof(Proxy *) + sizeof(Caster)) +
                   2u * static_cast<size_t>(cap + kUnitsExtra) * sizeof(Unit);
        }
    };

    struct Pass
    {
        Context *ctx;
        uint16_t *band;
        const uint16_t *depth;
        int bandTop;
        int next;
    };

    void passPart(void *data, int part);
}
