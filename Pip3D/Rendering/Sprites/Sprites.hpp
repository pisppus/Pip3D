#pragma once

#include <cstddef>
#include <cstdint>

#include "Core/Display.hpp"
#include "Camera/Camera.hpp"
#include "Rendering/Frame/Projection.hpp"
#include "Camera/Frustum.hpp"
#include "Math/Vector.hpp"
#include "Math/Color.hpp"
#include "Rendering/Sprites/Raster.hpp"
#include "Resources/Texture.hpp"

namespace pip3D
{
    class Renderer;
    enum Facing : uint8_t
    {
        Billboard,
        Upright,
        Yaw,
        Floor,
    };

    struct Sprite
    {
        Vector3 pos;
        float w = 1.0f;
        float h = 1.0f;
        const Texture *tex = nullptr;
        Blend blend = Blend::Opaque;
        Facing facing = Facing::Billboard;
        Color tint = WHITE;
        uint8_t alpha = 255;
        uint16_t key = 0;
        float yaw = 0.0f;
        bool lit = false;
        bool pixels = false;
        float u0 = 0.0f, v0 = 0.0f, u1 = 1.0f, v1 = 1.0f;
    };

    class Sprites
    {
    public:
        explicit Sprites(uint16_t capacity = 64);
        ~Sprites();
        Sprites(const Sprites &) = delete;
        Sprites &operator=(const Sprites &) = delete;

        void begin(Renderer &r);
        bool add(const Sprite &s);
        void draw(Renderer &r);

        uint16_t getCount() const noexcept { return count_; }

    private:
        struct Quad
        {
            float x[4], y[4], z[4], w[4];
            float u0, v0, u1, v1;
            const Texture *tex;
            float dist;
            int16_t left, right, top, bottom;
            uint16_t key;
            uint8_t alpha;
            Blend blend;
            uint16_t r, g, b;
            uint8_t rank;
            bool rect;
        };
        static_assert(sizeof(Quad) <= 128, "Quad must stay compact");

        void sort();
        static void paint(const Quad &q, uint16_t *frame, ZBuffer *zb,
                          const DisplayConfig &win, float bandTop);

        Quad *quads_ = nullptr;
        uint16_t *order_ = nullptr;
        uint16_t capacity_ = 0;
        uint16_t count_ = 0;
        bool sorted_ = false;

        Vector3 pos_, fwd_, right_, up_, rightXZ_;
        float unit_ = 0.0f;
        int16_t viewW_ = 0;
        const ScreenProjector *proj_ = nullptr;
        const Frustum *frustum_ = nullptr;
    };
}
