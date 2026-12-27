#pragma once

#include <cstdint>

#include "Core/Config.hpp"
#include "Core/Logging.hpp"

#if defined(ESP_PLATFORM)
#define PIP3D_TARGET_ESP32 1
#define PIP3D_TARGET_PC 0
#else
#define PIP3D_TARGET_ESP32 0
#define PIP3D_TARGET_PC 1
#endif

#if defined(_MSC_VER)
#include <intrin.h>

#define PIP3D_FORCE_INLINE __forceinline
#define PIP3D_FLATTEN __forceinline
#define PIP3D_NOINLINE __declspec(noinline)
#define PIP3D_RESTRICT __restrict

#ifndef __restrict__
#define __restrict__ __restrict
#endif
#ifndef __attribute__
#define __attribute__(x)
#endif
#ifndef __builtin_expect
#define __builtin_expect(x, v) (x)
#endif
#ifndef __builtin_prefetch
#define __builtin_prefetch(ptr, ...) ((void)0)
#endif
#ifndef __builtin_inff
#define __builtin_inff() (1e30f)
#endif
#ifndef __sync_synchronize
#define __sync_synchronize() _ReadWriteBarrier()
#endif

#elif defined(__GNUC__) || defined(__clang__)
#define PIP3D_FORCE_INLINE inline __attribute__((always_inline))
#define PIP3D_FLATTEN __attribute__((flatten))
#define PIP3D_NOINLINE __attribute__((noinline))
#define PIP3D_RESTRICT __restrict__
#else
#define PIP3D_FORCE_INLINE inline
#define PIP3D_FLATTEN
#define PIP3D_NOINLINE
#define PIP3D_RESTRICT
#endif

#if defined(__GNUC__) || defined(__clang__)
#define PIP3D_HOT __attribute__((hot))
#define PIP3D_COLD __attribute__((cold))
#define PIP3D_ALWAYS_INLINE __attribute__((always_inline))
#define PIP3D_ALWAYS_INLINE_HOT __attribute__((always_inline, hot))
#define PIP3D_NOINLINE_HOT __attribute__((noinline, hot))
#define PIP3D_PREFETCH_R(ptr) __builtin_prefetch((ptr), 0, 0)
#define PIP3D_PREFETCH_W(ptr) __builtin_prefetch((ptr), 1, 0)
#define PIP3D_ASSUME_ALIGNED(ptr, bytes) __builtin_assume_aligned((ptr), (bytes))
#ifndef likely
#define likely(x) __builtin_expect(!!(x), 1)
#endif
#ifndef unlikely
#define unlikely(x) __builtin_expect(!!(x), 0)
#endif
#else
#define PIP3D_HOT
#define PIP3D_COLD
#define PIP3D_ALWAYS_INLINE
#define PIP3D_ALWAYS_INLINE_HOT
#define PIP3D_NOINLINE_HOT
#define PIP3D_PREFETCH_R(ptr) ((void)0)
#define PIP3D_PREFETCH_W(ptr) ((void)0)
#define PIP3D_ASSUME_ALIGNED(ptr, bytes) (ptr)
#ifndef likely
#define likely(x) (x)
#endif
#ifndef unlikely
#define unlikely(x) (x)
#endif
#endif

#define PIP3D_CACHELINE_SIZE 32

#if PIP3D_TARGET_ESP32
#include <esp_attr.h>
#include <esp_cpu.h>
#include <esp_random.h>
#include <esp_rom_sys.h>
#include <esp_timer.h>
#else
#include <cstdlib>
#include <chrono>

using SemaphoreHandle_t = void *;
using TaskHandle_t = void *;
using BaseType_t = long;
using UBaseType_t = unsigned long;
using TickType_t = uint32_t;

#ifndef portMAX_DELAY
#define portMAX_DELAY 0xFFFFFFFFUL
#endif
#ifndef pdTRUE
#define pdTRUE 1
#endif
#ifndef pdFALSE
#define pdFALSE 0
#endif
#ifndef pdPASS
#define pdPASS 1
#endif
#ifndef pdFAIL
#define pdFAIL 0
#endif
#ifndef pdMS_TO_TICKS
#define pdMS_TO_TICKS(ms) (ms)
#endif

inline void vSemaphoreDelete(SemaphoreHandle_t) {}
inline SemaphoreHandle_t xSemaphoreCreateBinary() { return reinterpret_cast<SemaphoreHandle_t>(1); }
inline SemaphoreHandle_t xSemaphoreCreateMutex() { return reinterpret_cast<SemaphoreHandle_t>(1); }
inline SemaphoreHandle_t xSemaphoreCreateCounting(unsigned long, unsigned long) { return reinterpret_cast<SemaphoreHandle_t>(1); }
inline BaseType_t xSemaphoreTake(SemaphoreHandle_t, TickType_t) { return pdTRUE; }
inline BaseType_t xSemaphoreGive(SemaphoreHandle_t) { return pdTRUE; }

inline void vTaskDelay(TickType_t) {}
inline void vTaskDelete(TaskHandle_t) {}
inline void taskYIELD() {}
inline void xTaskNotifyGive(TaskHandle_t) {}
inline uint32_t ulTaskNotifyTake(BaseType_t, TickType_t) { return 1; }
#endif

#ifndef IRAM_ATTR
#define IRAM_ATTR
#endif
#ifndef DRAM_ATTR
#define DRAM_ATTR
#endif

#if PIP3D_FAST_TEXTURES
#define PIP3D_IRAM_LIT
#define PIP3D_IRAM_TEX IRAM_ATTR
#else
#define PIP3D_IRAM_LIT IRAM_ATTR
#define PIP3D_IRAM_TEX
#endif

#if PIP3D_TARGET_ESP32
#define PIP3D_FAST_DATA DRAM_ATTR
#else
#define PIP3D_FAST_DATA
#endif

namespace pip3D
{
    PIP3D_FORCE_INLINE int countLeadingZeros(uint32_t v)
    {
#if defined(_MSC_VER) && !defined(__clang__)
        unsigned long top;
        _BitScanReverse(&top, v);
        return 31 - static_cast<int>(top);
#else
        return __builtin_clz(v);
#endif
    }

    PIP3D_FORCE_INLINE uint16_t byteSwap16(uint16_t v)
    {
#if defined(_MSC_VER) && !defined(__clang__)
        return _byteswap_ushort(v);
#else
        return __builtin_bswap16(v);
#endif
    }

    PIP3D_FORCE_INLINE uint32_t cpuCycles() noexcept
    {
#if PIP3D_TARGET_ESP32
        asm volatile("" ::: "memory");
        const uint32_t c = esp_cpu_get_cycle_count();
        asm volatile("" ::: "memory");
        return c;
#else
        return static_cast<uint32_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count() * 6 / 25);
#endif
    }

    PIP3D_FORCE_INLINE uint32_t cpuMHz() noexcept
    {
#if PIP3D_TARGET_ESP32
        return esp_rom_get_cpu_ticks_per_us();
#else
        return 240u;
#endif
    }

    namespace detail
    {
        inline uint32_t g_randomState = 0;
    }

    inline void randomSeed(uint32_t seed) noexcept
    {
#if PIP3D_TARGET_ESP32
        detail::g_randomState = seed | 1u;
#else
        std::srand(seed);
#endif
    }

    inline long random(long minVal, long maxVal)
    {
        if (maxVal <= minVal)
            return minVal;
        const uint32_t range = static_cast<uint32_t>(maxVal - minVal);
#if PIP3D_TARGET_ESP32
        uint32_t &state = detail::g_randomState;
        if (unlikely(state == 0))
            state = esp_random() | 1u;
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return minVal + static_cast<long>((static_cast<uint64_t>(state) * range) >> 32);
#else
        return minVal + static_cast<long>(static_cast<uint32_t>(std::rand()) % range);
#endif
    }

    template <typename T, typename MinT, typename MaxT>
    PIP3D_FORCE_INLINE constexpr T clamp(T value, MinT min_val, MaxT max_val)
    {
        return (value < static_cast<T>(min_val)) ? static_cast<T>(min_val) : ((value > static_cast<T>(max_val)) ? static_cast<T>(max_val) : value);
    }

    PIP3D_FORCE_INLINE constexpr float minf(float a, float b) noexcept { return a < b ? a : b; }
    PIP3D_FORCE_INLINE constexpr float maxf(float a, float b) noexcept { return a > b ? a : b; }
#if defined(__GNUC__) || defined(__clang__)
    PIP3D_FORCE_INLINE constexpr float absf(float v) noexcept { return __builtin_fabsf(v); }
#else
    PIP3D_FORCE_INLINE constexpr float absf(float v) noexcept { return v < 0.0f ? -v : v; }
#endif
    PIP3D_FORCE_INLINE constexpr float smooth01(float t) noexcept
    {
        t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
        return t * t * (3.0f - 2.0f * t);
    }
}
