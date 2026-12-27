#pragma once

#include <cstddef>

#include "Core/Platform.hpp"

#if PIP3D_TARGET_ESP32
#include <esp_heap_caps.h>
#include <esp_memory_utils.h>
#include <esp_system.h>
#else
#include <Platform.hpp>
#endif

namespace pip3D
{
#if PIP3D_TARGET_ESP32
    inline constexpr uint32_t kMemDramCaps = MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA;
#endif

    namespace detail
    {
        inline uint8_t *g_loanBase = nullptr, *g_loanEnd = nullptr, *g_loanTop = nullptr;
        inline uint32_t g_loanLive = 0;
        inline size_t g_loanBytes = 0;

        inline void memDropPiece(size_t bytes) noexcept
        {
            __atomic_sub_fetch(&g_loanBytes, bytes, __ATOMIC_ACQ_REL);
            if (__atomic_sub_fetch(&g_loanLive, 1u, __ATOMIC_ACQ_REL) == 0)
                __atomic_store_n(&g_loanTop, g_loanBase, __ATOMIC_RELEASE);
        }

        __attribute__((noinline)) inline void memFreeLent(void *ptr) noexcept
        {
            uint32_t bytes;
            __builtin_memcpy(&bytes, static_cast<const uint8_t *>(ptr) - 4, 4);
            memDropPiece(bytes);
        }
    }

    PIP3D_FORCE_INLINE void *memAlloc(size_t bytes, size_t align = 16) noexcept
    {
#if PIP3D_TARGET_ESP32
        if (bytes == 0)
            return nullptr;
        if (align < 4)
            align = 4;

        void *ptr = heap_caps_aligned_alloc(align, bytes, kMemDramCaps);
#if PIP3D_PSRAM
        if (!ptr)
            ptr = heap_caps_aligned_alloc(align, bytes, MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
#endif
        return ptr;
#else
        return pipcore::GetPlatform()->allocAligned(bytes, align, pipcore::AllocCaps::PreferInternal);
#endif
    }

    inline void (*memOnShortage)(size_t bytes) noexcept = nullptr;
    inline volatile bool memSqueezed = false;

    PIP3D_FORCE_INLINE void memSqueeze() noexcept { memSqueezed = true; }

    inline void memLend(void *block, size_t bytes) noexcept
    {
        detail::g_loanTop = detail::g_loanBase = static_cast<uint8_t *>(block);
        detail::g_loanEnd = detail::g_loanBase + bytes;
        detail::g_loanLive = 0;
        detail::g_loanBytes = 0;
    }
    inline void *memUnlend() noexcept
    {
        void *b = detail::g_loanBase;
        detail::g_loanBase = detail::g_loanEnd = detail::g_loanTop = nullptr;
        return b;
    }
    inline bool memLent() noexcept { return detail::g_loanBase != nullptr; }
    inline uint32_t memLentPieces() noexcept { return __atomic_load_n(&detail::g_loanLive, __ATOMIC_ACQUIRE); }
    inline size_t memLentBytes() noexcept { return __atomic_load_n(&detail::g_loanBytes, __ATOMIC_ACQUIRE); }

    PIP3D_FORCE_INLINE bool memInLoan(const void *p) noexcept
    {
        return p >= static_cast<const void *>(detail::g_loanBase) && p < static_cast<const void *>(detail::g_loanEnd);
    }
    inline void *memAllocLent(size_t bytes, size_t align = 16) noexcept
    {
        if (!detail::g_loanBase)
            return nullptr;
        align = align < 4 ? 4 : align;
        __atomic_add_fetch(&detail::g_loanLive, 1u, __ATOMIC_ACQ_REL);
        uint8_t *top = __atomic_load_n(&detail::g_loanTop, __ATOMIC_ACQUIRE);
        for (;;)
        {
            uint8_t *at = reinterpret_cast<uint8_t *>((reinterpret_cast<uintptr_t>(top) + 4u + align - 1u) & ~static_cast<uintptr_t>(align - 1u));
            if (at + bytes > detail::g_loanEnd)
            {
                detail::memDropPiece(0);
                return nullptr;
            }
            if (__atomic_compare_exchange_n(&detail::g_loanTop, &top, at + bytes, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
            {
                reinterpret_cast<uint32_t *>(at)[-1] = static_cast<uint32_t>(bytes);
                __atomic_add_fetch(&detail::g_loanBytes, bytes, __ATOMIC_ACQ_REL);
                return at;
            }
        }
    }

    PIP3D_FORCE_INLINE void *memAllocHot(size_t bytes, size_t align = 16) noexcept
    {
#if PIP3D_TARGET_ESP32
        if (bytes == 0)
            return nullptr;
        if (align < 4)
            align = 4;
        void *ptr = heap_caps_aligned_alloc(align, bytes, kMemDramCaps);
        if (!ptr && memOnShortage)
        {
            memOnShortage(bytes);
            ptr = heap_caps_aligned_alloc(align, bytes, kMemDramCaps);
        }
        if (!ptr)
            memSqueeze();
        return ptr;
#else
        return memAlloc(bytes, align);
#endif
    }

    PIP3D_FORCE_INLINE void *memAllocInternal(size_t bytes, size_t align = 16) noexcept
    {
#if PIP3D_TARGET_ESP32
        if (bytes == 0)
            return nullptr;
        if (align < 4)
            align = 4;
        return heap_caps_aligned_alloc(align, bytes, kMemDramCaps);
#else
        return memAlloc(bytes, align);
#endif
    }

    PIP3D_FORCE_INLINE void *memAllocExternal(size_t bytes, size_t align = 16) noexcept
    {
#if PIP3D_PSRAM
        if (bytes == 0)
            return nullptr;
        if (align < 4)
            align = 4;
        return heap_caps_aligned_alloc(align, bytes, MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
#else
        (void)bytes;
        (void)align;
        return nullptr;
#endif
    }

    PIP3D_FORCE_INLINE void *memAllocBulk(size_t bytes, size_t align = 16) noexcept
    {
        void *ptr = memAllocExternal(bytes, align);
        return ptr ? ptr : memAllocInternal(bytes, align);
    }

    PIP3D_FORCE_INLINE void memFree(void *ptr) noexcept
    {
        if (unlikely(memInLoan(ptr)))
        {
            detail::memFreeLent(ptr);
            return;
        }
#if PIP3D_TARGET_ESP32
        if (ptr)
            heap_caps_free(ptr);
#else
        pipcore::GetPlatform()->freeAligned(ptr);
#endif
    }

    PIP3D_FORCE_INLINE bool memHasExternal() noexcept
    {
#if PIP3D_PSRAM
        static const bool has = heap_caps_get_total_size(MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM) != 0;
        return has;
#else
        return false;
#endif
    }

    PIP3D_FORCE_INLINE bool memIsExternal(const void *ptr) noexcept
    {
#if PIP3D_PSRAM
        return esp_ptr_external_ram(ptr);
#else
        (void)ptr;
        return false;
#endif
    }

    PIP3D_FORCE_INLINE void *memShrink(void *ptr, size_t bytes) noexcept
    {
#if PIP3D_TARGET_ESP32
        if (!ptr || memIsExternal(ptr))
            return ptr;
        void *shrunk = heap_caps_realloc(ptr, bytes, kMemDramCaps);
        return shrunk ? shrunk : ptr;
#else
        (void)bytes;
        return ptr;
#endif
    }

    PIP3D_FORCE_INLINE bool memIsFlash(const void *ptr) noexcept
    {
#if PIP3D_TARGET_ESP32
        return esp_ptr_in_drom(ptr);
#else
        (void)ptr;
        return false;
#endif
    }

    PIP3D_FORCE_INLINE size_t memFreeInternal() noexcept
    {
#if PIP3D_TARGET_ESP32
        return heap_caps_get_free_size(kMemDramCaps);
#else
        return pipcore::GetPlatform()->freeHeapInternal();
#endif
    }

    PIP3D_FORCE_INLINE size_t memTotalInternal() noexcept
    {
#if PIP3D_TARGET_ESP32
        return heap_caps_get_total_size(kMemDramCaps);
#else
        return 0;
#endif
    }

    PIP3D_FORCE_INLINE size_t memLargestInternal() noexcept
    {
#if PIP3D_TARGET_ESP32
        return heap_caps_get_largest_free_block(kMemDramCaps);
#else
        return pipcore::GetPlatform()->largestFreeBlock();
#endif
    }

    PIP3D_FORCE_INLINE size_t memMinFreeInternal() noexcept
    {
#if PIP3D_TARGET_ESP32
        return heap_caps_get_minimum_free_size(kMemDramCaps);
#else
        return pipcore::GetPlatform()->minFreeHeap();
#endif
    }

    PIP3D_FORCE_INLINE size_t memTotalExternal() noexcept
    {
#if PIP3D_PSRAM
        return heap_caps_get_total_size(MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
#else
        return 0;
#endif
    }

    PIP3D_FORCE_INLINE size_t memFreeExternal() noexcept
    {
#if PIP3D_PSRAM
        return heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
#else
        return 0;
#endif
    }

    PIP3D_FORCE_INLINE size_t memLargestExternal() noexcept
    {
#if PIP3D_PSRAM
        return heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
#else
        return 0;
#endif
    }

    PIP3D_FORCE_INLINE size_t memMinFreeExternal() noexcept
    {
#if PIP3D_PSRAM
        return heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
#else
        return 0;
#endif
    }

    PIP3D_FORCE_INLINE size_t memFreeHeap() noexcept
    {
#if PIP3D_TARGET_ESP32
        return esp_get_free_heap_size();
#else
        return pipcore::GetPlatform()->freeHeapTotal();
#endif
    }

    PIP3D_FORCE_INLINE size_t memLargestBlock() noexcept
    {
#if PIP3D_TARGET_ESP32
        return heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
#else
        return pipcore::GetPlatform()->largestFreeBlock();
#endif
    }

    PIP3D_FORCE_INLINE size_t memMinFreeHeap() noexcept
    {
#if PIP3D_TARGET_ESP32
        return esp_get_minimum_free_heap_size();
#else
        return pipcore::GetPlatform()->minFreeHeap();
#endif
    }

    PIP3D_FORCE_INLINE bool memFitsWithReserve(size_t bytes) noexcept
    {
        return memFreeInternal() >= bytes + static_cast<size_t>(PIP3D_HEAP_RESERVE_KB) * 1024u;
    }
}
