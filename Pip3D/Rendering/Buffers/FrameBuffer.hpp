#pragma once

#include <cstddef>
#include <cstdint>

#include "Core/Platform.hpp"
#include "Core/Display.hpp"
#include "Core/Mem.hpp"
#include "Math/Color.hpp"
#include "Rendering/Simd/Common/Pixels.hpp"

#if PIP3D_TARGET_PC
#include <PipCore/Platforms/Desktop/Runtime.hpp>
#else
#include <Display.hpp>
#endif

namespace pip3D
{
    class FrameBuffer
    {
    public:
#if PIP3D_TARGET_PC
        bool init(const DisplayConfig &cfg, bool pcReady) noexcept
        {
            if (cfg.width != kWidth || cfg.height != kBandHeight)
            {
                LOGE(::pip3D::LOG_MODULE_RENDER,
                     "FB init: cfg %ux%u != static %ux%u",
                     (unsigned)cfg.width, (unsigned)cfg.height,
                     (unsigned)kWidth, (unsigned)kBandHeight);
                return false;
            }
            config = cfg;
            displayReady = pcReady;
            return true;
        }
#else
        bool init(const DisplayConfig &cfg, pipcore::Display *disp) noexcept
        {
            if (cfg.width != kWidth || cfg.height != kBandHeight)
            {
                LOGE(::pip3D::LOG_MODULE_RENDER,
                     "FB init: cfg %ux%u != static %ux%u",
                     (unsigned)cfg.width, (unsigned)cfg.height,
                     (unsigned)kWidth, (unsigned)kBandHeight);
                return false;
            }
            config = cfg;
            display = disp;
            return true;
        }
#endif

        PIP3D_ALWAYS_INLINE inline uint16_t *getBuffer() noexcept
        {
            return px_[activeSlot];
        }
        PIP3D_ALWAYS_INLINE inline const uint16_t *getBuffer() const noexcept
        {
            return px_[activeSlot];
        }

        PIP3D_ALWAYS_INLINE inline void swapStagingSlot() noexcept
        {
            activeSlot = static_cast<uint8_t>(activeSlot + 1u == slots_ ? 0u : activeSlot + 1u);
        }

        static constexpr uint8_t kFixedSlots = 2;
        static constexpr size_t kSlotBytes = static_cast<size_t>(SURFACE_WIDTH) * SCREEN_BAND_HEIGHT * 2u;
        uint8_t slots() const noexcept { return slots_; }
        bool grow() noexcept
        {
            if (slots_ >= BAND_BUFFERS)
                return false;
            uint16_t *px = static_cast<uint16_t *>(memAllocInternal(kSlotBytes, kDmaAlign));
            if (!px)
                return false;
            px_[slots_++] = px;
            return true;
        }
        uint16_t *takeSpare() noexcept
        {
            if (slots_ <= kFixedSlots)
                return nullptr;
            uint16_t *px = px_[--slots_];
            px_[slots_] = nullptr;
            if (activeSlot >= slots_)
                activeSlot = 0;
            return px;
        }
        void giveSpare(uint16_t *px) noexcept
        {
            if (px && slots_ < BAND_BUFFERS)
                px_[slots_++] = px;
        }

        PIP3D_ALWAYS_INLINE inline uint8_t getActiveSlot() const noexcept
        {
            return activeSlot;
        }

        PIP3D_ALWAYS_INLINE inline const DisplayConfig &getConfig() const noexcept
        {
            return config;
        }

        PIP3D_ALWAYS_INLINE inline void setClearColor(Color color) noexcept { clear_ = color.rgb565; }

        PIP3D_ALWAYS_INLINE inline void clear() noexcept
        {
#if PIP3D_SIMD
            Simd::fill16(px_[activeSlot], kBandPixels / 8u, clear_);
#else
            uint16_t *px = px_[activeSlot];
            for (uint32_t i = 0; i < kBandPixels; ++i)
                px[i] = clear_;
#endif
        }

        PIP3D_ALWAYS_INLINE inline void
        endFrameRegion(int16_t x, int16_t y, int16_t w, int16_t h) noexcept
        {
            if (unlikely(!readyForFlush()))
            {
                LOGE(::pip3D::LOG_MODULE_RENDER,
                     "FB endFrameRegion: invalid state buf=%p", (void *)getBuffer());
                return;
            }
            if (w <= 0 || h <= 0)
                return;

            const int16_t bandTop = g_bandOffsetY;
            const int16_t bandBottom = static_cast<int16_t>(bandTop + config.height);

            const int16_t x0 = (x < 0) ? 0 : x;
            const int16_t y0 = (y < bandTop) ? bandTop : y;
            const int16_t x1 = (x + w > config.width) ? config.width
                                                      : static_cast<int16_t>(x + w);
            const int16_t y1 = (y + h > bandBottom) ? bandBottom
                                                    : static_cast<int16_t>(y + h);
            if (x1 <= x0 || y1 <= y0)
                return;

            const int16_t localY = static_cast<int16_t>(y0 - bandTop);
            const int16_t clippedW = static_cast<int16_t>(x1 - x0);
            const int16_t clippedH = static_cast<int16_t>(y1 - y0);
            const uint16_t *region = getBuffer() + static_cast<size_t>(localY) * config.width + static_cast<size_t>(x0);

            flushRegion(x0, y0, clippedW, clippedH, region);
        }

        FrameBuffer() noexcept = default;
        ~FrameBuffer()
        {
            while (slots_ > kFixedSlots)
                memFree(takeSpare());
        }
        FrameBuffer(const FrameBuffer &) = delete;
        FrameBuffer &operator=(const FrameBuffer &) = delete;

    private:
        static constexpr uint16_t kWidth = SURFACE_WIDTH;
        static constexpr uint16_t kBandHeight = SCREEN_BAND_HEIGHT;
        static constexpr uint32_t kBandPixels = static_cast<uint32_t>(kWidth) * kBandHeight;
        static constexpr size_t kDmaAlign = 64;

        struct alignas(kDmaAlign) Slot
        {
            uint16_t px[kBandPixels];
        };
        Slot fixed_[kFixedSlots];
        uint16_t *px_[BAND_BUFFERS] = {fixed_[0].px, fixed_[1].px};
        uint8_t slots_ = kFixedSlots;

        uint16_t clear_ = 0;
        uint8_t activeSlot = 0;

        DisplayConfig config;
#if PIP3D_TARGET_PC
        bool displayReady = false;
#else
        pipcore::Display *display = nullptr;
#endif

        PIP3D_ALWAYS_INLINE inline bool readyForFlush() const noexcept
        {
#if PIP3D_TARGET_PC
            return displayReady;
#else
            return display != nullptr;
#endif
        }

#if PIP3D_TARGET_PC

        PIP3D_ALWAYS_INLINE inline void
        flushRegion(int16_t x, int16_t y, int16_t w, int16_t h,
                    const uint16_t *region) noexcept
        {
            uint16_t *pixels = const_cast<uint16_t *>(region);
            const size_t stride = static_cast<size_t>(config.width);

            for (int16_t row = 0; row < h; ++row)
            {
                uint16_t *line = pixels + static_cast<size_t>(row) * stride;
                for (int16_t col = 0; col < w; ++col)
                    line[col] = static_cast<uint16_t>(byteSwap16(line[col]));
            }
            pipcore::desktop::Runtime::instance().writeRect565(x, y, w, h, region, config.width);
            for (int16_t row = 0; row < h; ++row)
            {
                uint16_t *line = pixels + static_cast<size_t>(row) * stride;
                for (int16_t col = 0; col < w; ++col)
                    line[col] = static_cast<uint16_t>(byteSwap16(line[col]));
            }
        }
#else
        PIP3D_ALWAYS_INLINE inline void
        flushRegion(int16_t x, int16_t y, int16_t w, int16_t h,
                    const uint16_t *region) noexcept
        {
            display->writeRect565(x, y, w, h, region, config.width);
        }
#endif
    };
}
