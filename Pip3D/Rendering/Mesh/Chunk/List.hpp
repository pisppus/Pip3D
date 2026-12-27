#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

#include "Core/Mem.hpp"
#include "Core/Platform.hpp"
#include "Core/Display.hpp"
#include "Rendering/Mesh/Chunk/Pool.hpp"

namespace pip3D::detail::mesh
{
    inline constexpr int kRenderSides = 2;
    using RefBands = std::conditional_t<(kBandCount <= 8), uint8_t, BandMask>;

    struct ChunkRef
    {
        static constexpr uint8_t kNoSlot = 0xFF;
        static constexpr uint16_t kNoDepth = 0x7FFF;
        static constexpr int32_t kCell = 8;
        static_assert(SURFACE_WIDTH / kCell <= 256 && SURFACE_HEIGHT / kCell <= 256, "cell coords are 8-bit");

        uint16_t chunk;
        uint16_t posBase;
        uint16_t attrBase;
        uint16_t depth;

        uint8_t cx0, cx1, cy0, cy1;

        uint8_t slot[kRenderSides];
        RefBands bands[kRenderSides];
        RefBands drawn[kRenderSides];
        uint8_t culledCounted;

        [[nodiscard]] int32_t xMin() const noexcept { return cx0 * kCell; }
        [[nodiscard]] int32_t xMax() const noexcept { return cx1 * kCell + kCell - 1; }
        [[nodiscard]] int32_t yMin() const noexcept { return cy0 * kCell; }
        [[nodiscard]] int32_t yMax() const noexcept { return cy1 * kCell + kCell - 1; }

        [[nodiscard]] RefBands span() const noexcept
        {
            constexpr int32_t last = static_cast<int32_t>(kBandCount) - 1;
            const int32_t a = yMin() / SCREEN_BAND_HEIGHT;
            const int32_t b = yMax() / SCREEN_BAND_HEIGHT;
            return static_cast<RefBands>(bandSpan(static_cast<unsigned>(a > last ? last : a),
                                                  static_cast<unsigned>(b > last ? last : b)));
        }

        void resetSide(int s) noexcept
        {
            slot[s] = kNoSlot;
            bands[s] = span();
            drawn[s] = 0;
            culledCounted = static_cast<uint8_t>(culledCounted & ~(1u << s));
        }
    };
    static_assert(sizeof(ChunkRef) <= 16 + 5 * sizeof(RefBands), "ChunkRef is stored per chunk of every visible instance");
    struct ChunkList
    {
        uint32_t viewVersion = 0;
        uint32_t instanceVersion = 0;

        uint32_t poolStamp[kRenderSides] = {};
        uint16_t count = 0;
        uint16_t capacity = 0;
        int16_t xMin = 0, xMax = -1, yMin = 0, yMax = -1;
        uint16_t depth = 0;
        uint8_t light = 0;
        ChunkRef *refs = nullptr;

        struct SphereTest
        {
            uint32_t viewVersion = 0;
            uint32_t instanceVersion = 0;
            bool valid = false;
            bool frustumOn = false;
            bool visible = false;
            float eyeZ = 0.0f;
            float radiusPixels = 0.0f;
            float minX = 0.0f;
            float maxX = 0.0f;
            float minY = 0.0f;
            float maxY = 0.0f;
        } sphere;

        ChunkList() noexcept = default;
        ~ChunkList() noexcept { memFree(refs); }
        ChunkList(const ChunkList &) = delete;
        ChunkList &operator=(const ChunkList &) = delete;

        [[nodiscard]] size_t requestedBytes() const noexcept
        {
            return static_cast<size_t>(capacity) * sizeof(ChunkRef);
        }

        static constexpr uint16_t kReserveAll = 64;

        [[nodiscard]] bool ensure(uint16_t n) noexcept
        {
            if (likely(refs && capacity >= n))
                return true;
            ChunkRef *grown = static_cast<ChunkRef *>(
                memAlloc(static_cast<size_t>(n) * sizeof(ChunkRef), 4));
            if (unlikely(!grown))
                return false;
            if (refs && count)
                memcpy(grown, refs, static_cast<size_t>(count) * sizeof(ChunkRef));
            memFree(refs);
            refs = grown;
            capacity = n;
            return true;
        }

        [[nodiscard]] bool fit(uint16_t n, uint16_t all) noexcept
        {
            count = 0;
            if (refs && capacity >= n && capacity <= 2u * n + kReserveAll)
                return true;
            memFree(refs);
            refs = nullptr;
            capacity = 0;
            const uint32_t want = n + n / 4u + 8u;
            const uint16_t size = static_cast<uint16_t>(want < all ? want : all);
            if (size == 0)
                return true;
            uint32_t take = size;
            refs = static_cast<ChunkRef *>(memAlloc(static_cast<size_t>(take) * sizeof(ChunkRef), 4));
            if (unlikely(!refs))
            {
                const size_t largest = memLargestInternal();
                take = largest > 64u ? static_cast<uint32_t>((largest - 64u) / sizeof(ChunkRef)) : 0u;
                take = take < n ? take : n;
                if (take)
                    refs = static_cast<ChunkRef *>(memAlloc(static_cast<size_t>(take) * sizeof(ChunkRef), 4));
                if (!refs)
                    return false;
            }
            capacity = static_cast<uint16_t>(take);
            return true;
        }

        void drop() noexcept
        {
            if (capacity <= kReserveAll)
                return;
            memFree(refs);
            refs = nullptr;
            capacity = 0;
            count = 0;
            viewVersion = 0;
        }
    };
}
