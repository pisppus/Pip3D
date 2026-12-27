#pragma once

#include "Core/Platform.hpp"

#if PIP3D_TARGET_ESP32
#include <esp_attr.h>
#include <esp_system.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#else
#include <cstdlib>
#ifndef RTC_NOINIT_ATTR
#define RTC_NOINIT_ATTR
#endif
#endif

namespace pip3D
{
    [[noreturn]] inline void restart()
    {
#if PIP3D_TARGET_ESP32
        esp_restart();
#else
        std::exit(0);
#endif
    }

    inline unsigned stackFree()
    {
#if PIP3D_TARGET_ESP32
        return static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr));
#else
        return 0;
#endif
    }
}
