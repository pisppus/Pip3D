#pragma once

#include <cstdint>

#include "Core/Platform.hpp"
#include "Math/Color.hpp"
#include "Math/Matrix.hpp"
#include "Math/Shapes.hpp"
#include "Math/Vector.hpp"

namespace pip3D
{
    class Renderer;
    namespace detail::decals
    {
        struct Slot;
        struct Look;
    }

    struct DecalMap
    {
        const uint16_t *data = nullptr;
        uint8_t shift = 6;
        bool color = false;
        uint16_t key = 0xF81F;
        const uint16_t *bounds = nullptr;

        constexpr uint32_t side() const { return 1u << shift; }
    };

    enum class DecalMode : uint8_t
    {
        Paint,
        Shade,
    };

    struct Decal
    {
        const DecalMap *map = nullptr;
        float size = 0.3f;
        float depth = 0.0f;
        float roll = -1.0f;
        Color tint = WHITE;
        uint8_t alpha = 255;
        DecalMode mode = DecalMode::Paint;
        bool lit = true;
        uint8_t cells = 1;
        uint8_t cell = 255;
        float life = 0.0f;
        const AffineMatrix *anchor = nullptr;
    };

    Decal bullet(float size = 0.2f);
    Decal blood(float size = 0.5f);
    Decal scorch(float size = 0.8f);
    Decal splat(const Color &color, float size = 0.5f);

    class Decals
    {
    public:
        explicit Decals(uint16_t capacity = 32);
        ~Decals();
        Decals(const Decals &) = delete;
        Decals &operator=(const Decals &) = delete;

        bool add(const Vector3 &pos, const Vector3 &normal, const Decal &style = bullet());
        bool add(const RaycastHit &hit, const Decal &style = bullet());
        void update(float dt);
        void clear();
        void clear(const AffineMatrix *anchor);

        uint16_t count() const noexcept { return count_; }
        uint16_t capacity() const noexcept { return capacity_; }
        uint16_t visible() const noexcept { return visible_; }

    private:
        friend class Renderer;

        void prepare(Renderer &r);
        void draw(Renderer &r);

        detail::decals::Slot *slots_ = nullptr;
        detail::decals::Look *looks_ = nullptr;
        uint16_t capacity_ = 0;
        uint16_t count_ = 0;
        uint16_t visible_ = 0;
        uint32_t seed_ = 0x9E3779B9u;
    };

    extern const DecalMap bulletMap;
    extern const DecalMap bloodMap;
    extern const DecalMap scorchMap;
    extern const DecalMap splatMap;
}
