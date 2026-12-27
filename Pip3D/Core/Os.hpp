#pragma once

#include <cstdint>

#include "Core/Platform.hpp"

#if PIP3D_TARGET_ESP32
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#endif

namespace pip3D::detail::os
{
    using TaskFn = void (*)(void *arg);

#if PIP3D_TARGET_ESP32
    inline constexpr int kCores = portNUM_PROCESSORS;

    PIP3D_FORCE_INLINE int coreId() noexcept { return static_cast<int>(xPortGetCoreID()); }
    inline void delayMs(uint32_t ms) { vTaskDelay(pdMS_TO_TICKS(ms)); }

    PIP3D_FORCE_INLINE void waitNotify() { ulTaskNotifyTake(pdTRUE, portMAX_DELAY); }

#if defined(CONFIG_FREERTOS_GENERATE_RUN_TIME_STATS)
    inline constexpr bool kHasLoadStats = true;

    inline uint64_t runTime() { return portGET_RUN_TIME_COUNTER_VALUE(); }
    inline uint64_t idleTime(int core) { return ulTaskGetIdleRunTimeCounterForCore(core); }
#else
    inline constexpr bool kHasLoadStats = false;
    inline uint64_t runTime() { return 0; }
    inline uint64_t idleTime(int) { return 0; }
#endif

    class Task
    {
    public:
        bool start(TaskFn fn, void *arg, const char *name, uint32_t stackBytes, int priority, int core)
        {
            return xTaskCreatePinnedToCore(fn, name, stackBytes, arg, static_cast<UBaseType_t>(priority), &handle_,
                                           static_cast<BaseType_t>(core)) == pdPASS;
        }
        PIP3D_FORCE_INLINE void notify() const { xTaskNotifyGive(handle_); }

        void kill()
        {
            if (handle_)
                vTaskDelete(handle_);
            handle_ = nullptr;
        }
        void forget() noexcept { handle_ = nullptr; }
        bool valid() const noexcept { return handle_ != nullptr; }

    private:
        TaskHandle_t handle_ = nullptr;
    };

    class Semaphore
    {
    public:
        bool create(uint32_t maxCount, uint32_t initial)
        {
            handle_ = xSemaphoreCreateCounting(maxCount, initial);
            return handle_ != nullptr;
        }
        void destroy()
        {
            if (handle_)
                vSemaphoreDelete(handle_);
            handle_ = nullptr;
        }
        PIP3D_FORCE_INLINE void give() const { xSemaphoreGive(handle_); }
        PIP3D_FORCE_INLINE void take() const { xSemaphoreTake(handle_, portMAX_DELAY); }
        PIP3D_FORCE_INLINE bool tryTake() const { return xSemaphoreTake(handle_, 0) == pdTRUE; }
        bool valid() const noexcept { return handle_ != nullptr; }

    private:
        SemaphoreHandle_t handle_ = nullptr;
    };
#else

    inline constexpr int kCores = 2;

    inline thread_local int g_coreId = 0;
    inline int coreId() noexcept { return g_coreId; }
    inline void delayMs(uint32_t) {}
    inline void waitNotify() {}

    inline constexpr bool kHasLoadStats = false;
    inline uint64_t runTime() { return 0; }
    inline uint64_t idleTime(int) { return 0; }

    class Task
    {
    public:
        bool start(TaskFn, void *, const char *, uint32_t, int, int) { return false; }
        void notify() const {}
        void kill() {}
        void forget() noexcept {}
        bool valid() const noexcept { return false; }
    };

    class Semaphore
    {
    public:
        bool create(uint32_t, uint32_t) { return true; }
        void destroy() {}
        void give() const {}
        void take() const {}
        bool tryTake() const { return false; }
        bool valid() const noexcept { return true; }
    };
#endif
}
