#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>

#include "Core/Platform.hpp"

#if PIP3D_TARGET_ESP32
#include <driver/uart.h>
#include <driver/uart_vfs.h>
#include <freertos/FreeRTOS.h>
#include "sdkconfig.h"
#else
#include <PipCore/Platforms/Desktop/Runtime.hpp>
#endif

namespace pip3D
{
#if PIP3D_TARGET_ESP32
    namespace detail
    {
        inline constexpr uart_port_t kLinkPort = static_cast<uart_port_t>(CONFIG_ESP_CONSOLE_UART_NUM);
        inline size_t g_linkTx = 0, g_linkRx = 0;
    }
#endif

    inline bool linkOpen(size_t txBuffer = 1024, size_t rxBuffer = 512)
    {
#if PIP3D_TARGET_ESP32
        using namespace detail;
        if (uart_is_driver_installed(kLinkPort))
        {
            if (txBuffer <= g_linkTx && rxBuffer <= g_linkRx)
                return true;
            uart_wait_tx_done(kLinkPort, pdMS_TO_TICKS(500));
            uart_driver_delete(kLinkPort);
        }
        if (uart_driver_install(kLinkPort, static_cast<int>(rxBuffer), static_cast<int>(txBuffer), 0, nullptr, 0) != ESP_OK)
            return false;
        g_linkTx = txBuffer;
        g_linkRx = rxBuffer;
        std::fflush(stdout);
        uart_vfs_dev_use_driver(CONFIG_ESP_CONSOLE_UART_NUM);
#else
        (void)txBuffer, (void)rxBuffer;
#endif
        return true;
    }

    template <class T>
    inline bool linkRead(T &c)
    {
#if PIP3D_TARGET_ESP32
        uint8_t b;
        if (uart_read_bytes(detail::kLinkPort, &b, 1, 0) <= 0)
            return false;
#else
        const int b = pipcore::desktop::Runtime::instance().serialRead();
        if (b < 0)
            return false;
#endif
        c = static_cast<T>(b);
        return true;
    }

    inline void linkWrite(const void *data, size_t bytes)
    {
#if PIP3D_TARGET_ESP32
        uart_write_bytes(detail::kLinkPort, data, bytes);
#else
        pipcore::desktop::Runtime::instance().serialWrite(static_cast<const char *>(data), bytes);
#endif
    }

    inline void linkFlush()
    {
#if PIP3D_TARGET_ESP32
        uart_wait_tx_done(detail::kLinkPort, pdMS_TO_TICKS(2000));
#else
        std::fflush(stdout);
#endif
    }

    inline void linkBaud(uint32_t baud)
    {
#if PIP3D_TARGET_ESP32
        uart_set_baudrate(detail::kLinkPort, baud);
#else
        (void)baud;
#endif
    }
}
