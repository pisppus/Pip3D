#pragma once

#include <Platform.hpp>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <vector>

#if PIPCORE_ENABLE_AUDIO
#include <Audio.hpp>
#endif

namespace pipcore::desktop
{
    struct Window
    {
        void (*present)(void *user) = nullptr;
        void *user = nullptr;
    };

    class Runtime final
    {
    public:
        static Runtime &instance() noexcept;

        [[nodiscard]] bool configureDisplay(uint16_t width, uint16_t height) noexcept;
        [[nodiscard]] bool beginDisplay(uint8_t rotation) noexcept;
        [[nodiscard]] bool setDisplayRotation(uint8_t) noexcept { return true; }
        [[nodiscard]] uint16_t width() const noexcept { return width_; }
        [[nodiscard]] uint16_t height() const noexcept { return height_; }

        void fillScreen565(uint16_t color565) noexcept;
        void writeRect565(int16_t x, int16_t y, int16_t w, int16_t h, const uint16_t *pixels, int32_t stridePixels) noexcept;
        [[nodiscard]] const std::vector<uint16_t> &frame565() const noexcept { return frame_; }
        [[nodiscard]] uint32_t frames() const noexcept { return frames_; }

        void attach(const Window &window) noexcept { window_ = window; }
        [[nodiscard]] bool windowed() const noexcept { return window_.present != nullptr; }
        void pumpEvents() noexcept {}
        [[nodiscard]] bool shouldQuit() const noexcept;
        void requestQuit() noexcept { quit_ = true; }

        [[nodiscard]] uint32_t nowMs() const noexcept { return static_cast<uint32_t>(nowMicros() / 1000u); }
        [[nodiscard]] uint64_t nowMicros() const noexcept;
        void delayMs(uint32_t ms) noexcept;
        void setTimeScale(float scale) noexcept;
        [[nodiscard]] float timeScale() const noexcept { return scale_; }
        void setClockStopped(bool stopped) noexcept;

        void serialWrite(const char *s) noexcept;
        void serialWrite(const char *s, size_t n) noexcept;
        void serialWrite(const uint8_t *s, size_t n) noexcept;
        [[nodiscard]] int serialAvailable() noexcept;
        int serialRead() noexcept;
        void serialFeed(const char *s, size_t n) noexcept;

        void setTouch(bool down, int16_t x, int16_t y) noexcept;
        [[nodiscard]] bool screenPressed() noexcept { return touchTap_.exchange(false) || touchDown_; }
        [[nodiscard]] int16_t touchX() const noexcept { return touchX_; }
        [[nodiscard]] int16_t touchY() const noexcept { return touchY_; }

        void setPin(uint8_t pin, bool pressed) noexcept;
        [[nodiscard]] bool digitalRead(uint8_t pin) const noexcept;
        [[nodiscard]] int16_t analogRead(uint8_t pin) const noexcept;

    private:
        Runtime() = default;

        std::vector<uint16_t> frame_;
        uint16_t width_ = 0, height_ = 0;
        uint32_t frames_ = 0;
        uint64_t displayUs_ = 0;
        Window window_;
        std::atomic<bool> quit_{false};

        mutable std::mutex clockLock_;
        uint64_t realBase_ = 0, simBase_ = 0;
        float scale_ = 1.0f;
        bool stopped_ = false;
        [[nodiscard]] static uint64_t realMicros() noexcept;

        std::mutex serialLock_;
        std::deque<char> serialIn_;

        std::atomic<bool> touchDown_{false};
        std::atomic<bool> touchTap_{false};
        std::atomic<int16_t> touchX_{0}, touchY_{0};
        std::atomic<uint64_t> pins_{0};
    };

#if PIPCORE_ENABLE_AUDIO
    class SoundOut final : public audio::Backend
    {
    public:
        [[nodiscard]] bool init(const audio::BackendConfig &cfg) noexcept override;
        void deinit() noexcept override;
        [[nodiscard]] bool ready() const noexcept override { return pump_.load() != nullptr; }
        [[nodiscard]] uint32_t sampleRate() const noexcept override { return rate_; }
        void writeInterleavedS16(const int16_t *, size_t) noexcept override {}

        void pull(int16_t *interleaved, size_t frames) noexcept;

    private:
        std::atomic<audio::BackendConfig::Pump> pump_{nullptr};
        void *user_ = nullptr;
        uint32_t rate_ = 44100;
    };
#endif

    class Platform final : public pipcore::Platform
    {
    public:
        Platform() noexcept;

        [[nodiscard]] uint32_t nowMs() noexcept override { return Runtime::instance().nowMs(); }
        [[nodiscard]] uint64_t nowUs() noexcept override { return Runtime::instance().nowMicros(); }
        void delayMs(uint32_t ms) noexcept override { Runtime::instance().delayMs(ms); }
        [[nodiscard]] bool shouldQuit() const noexcept override { return Runtime::instance().shouldQuit(); }

        [[nodiscard]] bool digitalRead(uint8_t pin) noexcept override { return Runtime::instance().digitalRead(pin); }
        [[nodiscard]] int16_t analogRead(uint8_t pin) noexcept override { return Runtime::instance().analogRead(pin); }

        void *alloc(size_t bytes, AllocCaps caps = AllocCaps::Default) noexcept override;
        void free(void *ptr) noexcept override;
        [[nodiscard]] void *allocAligned(size_t bytes, size_t align, AllocCaps caps = AllocCaps::Default) noexcept override;
        void freeAligned(void *ptr) noexcept override;

        [[nodiscard]] bool configDisplay(const DisplayConfig &) noexcept override { return true; }
        [[nodiscard]] bool beginDisplay(uint8_t) noexcept override { return true; }
        [[nodiscard]] bool setDisplayRotation(uint8_t) noexcept override { return true; }

        void setHeap(uint32_t free, uint32_t largest) noexcept { heapFree_ = free, heapLargest_ = largest; }
        [[nodiscard]] uint32_t freeHeapTotal() noexcept override { return heapFree_; }
        [[nodiscard]] uint32_t freeHeapInternal() noexcept override { return heapFree_; }
        [[nodiscard]] uint32_t largestFreeBlock() noexcept override { return heapLargest_; }
        [[nodiscard]] uint32_t minFreeHeap() noexcept override { return heapFree_; }

#if PIPCORE_ENABLE_AUDIO
        [[nodiscard]] Audio *audio() noexcept override { return &audio_; }
        [[nodiscard]] const Audio *audio() const noexcept override { return &audio_; }
        [[nodiscard]] SoundOut &soundOut() noexcept { return sound_; }
#endif

    private:
        uint32_t heapFree_ = 0, heapLargest_ = 0;
#if PIPCORE_ENABLE_AUDIO
        SoundOut sound_;
        Audio audio_;
#endif
    };

    [[nodiscard]] Platform &platform() noexcept;
}
