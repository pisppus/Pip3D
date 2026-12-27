#include "Host.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>

namespace pipcore::desktop
{
    namespace
    {
        constexpr uint64_t kHeadlessQuitUs = 10000000u;
    }

    Runtime &Runtime::instance() noexcept
    {
        static Runtime runtime;
        return runtime;
    }

    bool Runtime::configureDisplay(uint16_t width, uint16_t height) noexcept
    {
        if (width == 0 || height == 0)
            return false;
        width_ = width;
        height_ = height;
        return true;
    }

    bool Runtime::beginDisplay(uint8_t) noexcept
    {
        frame_.assign(static_cast<size_t>(width_) * height_, 0);
        displayUs_ = nowMicros();
        return true;
    }

    void Runtime::fillScreen565(uint16_t color565) noexcept
    {
        std::fill(frame_.begin(), frame_.end(), color565);
    }

    void Runtime::writeRect565(int16_t x, int16_t y, int16_t w, int16_t h, const uint16_t *pixels, int32_t stridePixels) noexcept
    {
        if (!pixels || w <= 0 || h <= 0 || stridePixels <= 0 || frame_.empty())
            return;
        const int x0 = std::max<int>(x, 0), y0 = std::max<int>(y, 0);
        const int x1 = std::min<int>(width_, x + w), y1 = std::min<int>(height_, y + h);
        for (int row = y0; row < y1 && x0 < x1; ++row)
            std::memcpy(frame_.data() + static_cast<size_t>(row) * width_ + x0,
                        pixels + static_cast<size_t>(row - y) * stridePixels + (x0 - x), static_cast<size_t>(x1 - x0) * 2);
        if (y + h >= height_)
        {
            ++frames_;
            if (window_.present)
                window_.present(window_.user);
        }
    }

    bool Runtime::shouldQuit() const noexcept
    {
        if (quit_)
            return true;
        return !window_.present && displayUs_ && nowMicros() - displayUs_ > kHeadlessQuitUs;
    }

    uint64_t Runtime::realMicros() noexcept
    {
        static const auto start = std::chrono::steady_clock::now();
        return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count());
    }

    uint64_t Runtime::nowMicros() const noexcept
    {
        std::lock_guard<std::mutex> lock(clockLock_);
        if (stopped_)
            return simBase_;
        return simBase_ + static_cast<uint64_t>(static_cast<double>(realMicros() - realBase_) * scale_);
    }

    void Runtime::setTimeScale(float scale) noexcept
    {
        const uint64_t now = nowMicros();
        std::lock_guard<std::mutex> lock(clockLock_);
        simBase_ = now;
        realBase_ = realMicros();
        scale_ = scale > 0.0f ? scale : 1.0f;
    }

    void Runtime::setClockStopped(bool stopped) noexcept
    {
        const uint64_t now = nowMicros();
        std::lock_guard<std::mutex> lock(clockLock_);
        simBase_ = now;
        realBase_ = realMicros();
        stopped_ = stopped;
    }

    void Runtime::delayMs(uint32_t ms) noexcept
    {
        if (window_.present)
            std::this_thread::sleep_for(std::chrono::milliseconds(ms));
    }

    void Runtime::serialWrite(const char *s) noexcept
    {
        if (s)
            serialWrite(s, std::strlen(s));
    }

    void Runtime::serialWrite(const char *s, size_t n) noexcept
    {
        if (s && n)
        {
            std::fwrite(s, 1, n, stdout);
            std::fflush(stdout);
        }
    }

    void Runtime::serialWrite(const uint8_t *s, size_t n) noexcept
    {
        serialWrite(reinterpret_cast<const char *>(s), n);
    }

    int Runtime::serialAvailable() noexcept
    {
        std::lock_guard<std::mutex> lock(serialLock_);
        return static_cast<int>(serialIn_.size());
    }

    int Runtime::serialRead() noexcept
    {
        std::lock_guard<std::mutex> lock(serialLock_);
        if (serialIn_.empty())
            return -1;
        const int c = static_cast<unsigned char>(serialIn_.front());
        serialIn_.pop_front();
        return c;
    }

    void Runtime::serialFeed(const char *s, size_t n) noexcept
    {
        std::lock_guard<std::mutex> lock(serialLock_);
        serialIn_.insert(serialIn_.end(), s, s + n);
    }

    void Runtime::setTouch(bool down, int16_t x, int16_t y) noexcept
    {
        touchX_ = x;
        touchY_ = y;
        if (down && !touchDown_)
            touchTap_ = true;
        touchDown_ = down;
    }

    void Runtime::setPin(uint8_t pin, bool pressed) noexcept
    {
        if (pin >= 64)
            return;
        const uint64_t bit = uint64_t{1} << pin;
        if (pressed)
            pins_.fetch_or(bit);
        else
            pins_.fetch_and(~bit);
    }

    bool Runtime::digitalRead(uint8_t pin) const noexcept
    {
        return pin < 64 && !(pins_.load() & (uint64_t{1} << pin));
    }

    int16_t Runtime::analogRead(uint8_t) const noexcept
    {
        return 2048;
    }

#if PIPCORE_ENABLE_AUDIO
    bool SoundOut::init(const audio::BackendConfig &cfg) noexcept
    {
        rate_ = cfg.sampleRate ? cfg.sampleRate : 44100;
        user_ = cfg.pumpUser;
        pump_ = cfg.pump;
        return true;
    }

    void SoundOut::deinit() noexcept
    {
        pump_ = nullptr;
    }

    void SoundOut::pull(int16_t *interleaved, size_t frames) noexcept
    {
        if (const auto pump = pump_.load())
            pump(interleaved, frames, user_);
        else
            std::memset(interleaved, 0, frames * 4);
    }
#endif

    Platform::Platform() noexcept
#if PIPCORE_ENABLE_AUDIO
        : audio_(sound_)
#endif
    {
    }

    void *Platform::alloc(size_t bytes, AllocCaps) noexcept
    {
        return std::malloc(bytes);
    }

    void Platform::free(void *ptr) noexcept
    {
        std::free(ptr);
    }

    void *Platform::allocAligned(size_t bytes, size_t align, AllocCaps) noexcept
    {
        if (align == 0)
            align = 16;
        if (align & (align - 1))
            return nullptr;
#if defined(_WIN32)
        return _aligned_malloc(bytes, align);
#else
        void *p = nullptr;
        return posix_memalign(&p, std::max(align, sizeof(void *)), bytes) == 0 ? p : nullptr;
#endif
    }

    void Platform::freeAligned(void *ptr) noexcept
    {
#if defined(_WIN32)
        _aligned_free(ptr);
#else
        std::free(ptr);
#endif
    }

    Platform &platform() noexcept
    {
        static Platform instance;
        return instance;
    }
}

namespace pipcore
{
    Platform *GetPlatform() noexcept
    {
        return &desktop::platform();
    }
}
