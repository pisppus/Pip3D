#pragma once

#include <cstdint>
#include <cstring>

#include "Core/Platform.hpp"
#include "Core/Display.hpp"
#include "Rendering/Buffers/ZCurve.hpp"
#include "Rendering/Simd/Common/Pixels.hpp"

namespace pip3D
{
    class ZBufferStorage
    {
    public:
        static constexpr uint32_t kPixelCount =
            static_cast<uint32_t>(SURFACE_WIDTH) * SCREEN_BAND_HEIGHT;

        ZBufferStorage() = default;
        ZBufferStorage(const ZBufferStorage &) = delete;
        ZBufferStorage &operator=(const ZBufferStorage &) = delete;

        PIP3D_FORCE_INLINE uint16_t *data() { return pixels; }

    private:
        alignas(PIP3D_CACHELINE_SIZE) uint16_t pixels[kPixelCount];
    };

    class ZBuffer
    {
    public:
        static constexpr uint32_t kPixelCount = ZBufferStorage::kPixelCount;
        static constexpr uint32_t kByteSize = kPixelCount * sizeof(uint16_t);
        static constexpr uint32_t kStride = SURFACE_WIDTH;
        static_assert(kPixelCount % 8 == 0, "a band must be a whole number of 8-pixel groups");

        ZBuffer() = default;
        explicit ZBuffer(uint16_t *base) noexcept : base_(base) {}

        void bind(uint16_t *base) noexcept { base_ = base; }

        void clear()
        {
#if PIP3D_SIMD
            Simd::fill16(base_, kPixelCount / 8, kZClearDepth);
#else
            std::memset(base_, 0, kByteSize);
#endif
            shadowEntries = false;
        }

        PIP3D_FORCE_INLINE uint16_t *data() { return base_; }
        PIP3D_FORCE_INLINE const uint16_t *data() const { return base_; }

        PIP3D_FORCE_INLINE uint16_t depthAt(int x, int y) const
        {
            return base_[static_cast<uint32_t>(y) * kStride + x] & kZDepthMask;
        }

        float distanceAt(int x, int y) const
        {
            const uint32_t d = depthAt(x, y);
            return d ? g_wBufferScale / zOfCode(d) : 0.0f;
        }

        bool hidden(int x, int y, float z) const
        {
            return depthAt(x, y) > zCode(z);
        }

        void markShadowEntries() { shadowEntries = true; }
        bool hasShadowEntries() const { return shadowEntries; }
        void copyShadowFlag(const ZBuffer &whole) noexcept { shadowEntries = whole.shadowEntries; }

    private:
        uint16_t *base_ = nullptr;
        bool shadowEntries = false;
    };
}
