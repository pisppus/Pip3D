#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "Core/Mem.hpp"
#include "Core/Platform.hpp"
#include "Resources/CubeMap.hpp"
#include "Resources/Lightmap.hpp"
#include "Resources/Texture.hpp"

#if PIP3D_PSRAM
namespace pip3D::detail
{
    struct TexCopy
    {
        const Texture *source;
        Texture view;
    };

    struct CubeCopy
    {
        const CubeMap *source;
        CubeMap view;
    };

    struct LightmapCopy
    {
        const Lightmap *source;
        Lightmap view;
    };

    struct RawCopy
    {
        const void *source;
        const void *copy;
        RawCopy *next;
    };

    inline TexCopy **g_texCopies = nullptr;
    inline uint32_t g_texCopyCap = 0;
    inline uint32_t g_texCopyCount = 0;
    inline CubeCopy *g_cubeCopies[8] = {};
    inline LightmapCopy *g_lightmapCopies[16] = {};
    inline RawCopy *g_rawCopies = nullptr;
    inline bool g_texCacheEnabled = true;

    [[nodiscard]] PIP3D_FORCE_INLINE uint32_t texSlot(const Texture *t, uint32_t cap) noexcept
    {
        return (static_cast<uint32_t>(reinterpret_cast<uintptr_t>(t)) * 0x9E3779B1u >> 7) & (cap - 1u);
    }
}

namespace pip3D
{
    namespace detail
    {
        inline constexpr size_t kPsramReserve = 256 * 1024;

        inline bool wantsCopy(const void *data) noexcept
        {
            return memHasExternal() && memIsFlash(data);
        }

        inline const Texture *findTexCopy(const Texture *source) noexcept
        {
            if (!detail::g_texCopyCap)
                return nullptr;
            for (uint32_t i = detail::texSlot(source, detail::g_texCopyCap);; i = (i + 1u) & (detail::g_texCopyCap - 1u))
            {
                const detail::TexCopy *n = detail::g_texCopies[i];
                if (!n)
                    return nullptr;
                if (n->source == source)
                    return &n->view;
            }
        }

        inline bool growTexCopies() noexcept
        {
            if ((detail::g_texCopyCount + 1u) * 4u <= detail::g_texCopyCap * 3u)
                return true;
            const uint32_t cap = detail::g_texCopyCap ? detail::g_texCopyCap * 2u : 256u;
            auto **table = static_cast<detail::TexCopy **>(memAllocExternal(cap * sizeof(detail::TexCopy *), 4));
            if (!table)
                return false;
            std::memset(table, 0, cap * sizeof(detail::TexCopy *));
            for (uint32_t k = 0; k < detail::g_texCopyCap; ++k)
                if (detail::TexCopy *n = detail::g_texCopies[k])
                {
                    uint32_t i = detail::texSlot(n->source, cap);
                    while (table[i])
                        i = (i + 1u) & (cap - 1u);
                    table[i] = n;
                }
            memFree(detail::g_texCopies);
            detail::g_texCopies = table;
            detail::g_texCopyCap = cap;
            return true;
        }

        inline bool texCopySizes(const Texture &t, size_t &base, size_t &mips) noexcept
        {
            const uint8_t sv = t.vShift();
            if (t.shiftU > 15 || sv > 15)
                return false;
            base = (size_t{2} << t.shiftU) << sv;
            mips = 0;
            if (t.mipData)
                for (uint8_t level = 1; level <= t.mipCount; ++level)
                    mips += (size_t{2} << (t.shiftU > level ? t.shiftU - level : 0)) << (sv > level ? sv - level : 0);
            return true;
        }
    }

    inline const Texture *psramCopy(const Texture *source) noexcept
    {
        if (!source || !detail::g_texCacheEnabled || !source->data || !detail::wantsCopy(source->data))
            return source;
        if (const Texture *hit = detail::findTexCopy(source))
            return hit;

        size_t base = 0, mips = 0;
        if (!detail::texCopySizes(*source, base, mips) || memFreeExternal() < base + mips + detail::kPsramReserve || !detail::growTexCopies())
            return source;
        auto *node = static_cast<detail::TexCopy *>(memAllocExternal(sizeof(detail::TexCopy) + base + mips, 16));
        if (!node)
            return source;
        uint8_t *px = reinterpret_cast<uint8_t *>(node + 1);
        std::memcpy(px, source->data, base);
        if (mips)
            std::memcpy(px + base, source->mipData, mips);
        node->source = source;
        node->view = *source;
        node->view.data = reinterpret_cast<const uint16_t *>(px);
        node->view.mipData = mips ? reinterpret_cast<const uint16_t *>(px + base) : nullptr;
        uint32_t i = detail::texSlot(source, detail::g_texCopyCap);
        while (detail::g_texCopies[i])
            i = (i + 1u) & (detail::g_texCopyCap - 1u);
        detail::g_texCopies[i] = node;
        ++detail::g_texCopyCount;
        return &node->view;
    }

    inline const Texture *const *psramCopy(const Texture *const *list, uint32_t count) noexcept
    {
        if (!list || !count || !detail::g_texCacheEnabled || !memHasExternal())
            return list;
        auto *table = static_cast<const Texture **>(memAllocExternal(count * sizeof(const Texture *), 4));
        if (!table)
            return list;
        for (uint32_t i = 0; i < count; ++i)
            table[i] = psramCopy(list[i]);
        return table;
    }

    inline const CubeMap *psramCopy(const CubeMap *source) noexcept
    {
        if (!source || !detail::g_texCacheEnabled || !source->valid() || !detail::wantsCopy(source->data))
            return source;
        detail::CubeCopy **free = nullptr;
        for (detail::CubeCopy *&slot : detail::g_cubeCopies)
        {
            if (slot && slot->source == source)
                return &slot->view;
            if (!slot && !free)
                free = &slot;
        }
        const size_t bytes = (size_t{6} << (source->shift * 2u)) * sizeof(uint16_t);
        if (!free || memFreeExternal() < bytes + detail::kPsramReserve)
            return source;
        auto *node = static_cast<detail::CubeCopy *>(memAllocExternal(sizeof(detail::CubeCopy) + bytes, 16));
        if (!node)
            return source;
        std::memcpy(node + 1, source->data, bytes);
        node->source = source;
        node->view = *source;
        node->view.data = reinterpret_cast<const uint16_t *>(node + 1);
        *free = node;
        return &node->view;
    }

    inline const Lightmap *psramCopy(const Lightmap *source) noexcept
    {
        if (!source || !detail::g_texCacheEnabled || !source->valid() || !source->words || !detail::wantsCopy(source->data))
            return source;
        detail::LightmapCopy **free = nullptr;
        for (detail::LightmapCopy *&slot : detail::g_lightmapCopies)
        {
            if (slot && slot->source == source)
                return &slot->view;
            if (!slot && !free)
                free = &slot;
        }
        const size_t bytes = size_t{source->words} * 4u;
        if (!free || memFreeExternal() < bytes + detail::kPsramReserve)
            return source;
        auto *node = static_cast<detail::LightmapCopy *>(memAllocExternal(sizeof(detail::LightmapCopy) + bytes, 16));
        if (!node)
            return source;
        auto *words = reinterpret_cast<uint32_t *>(node + 1);
        std::memcpy(words, source->data, bytes);
        node->source = source;
        node->view = *source;
        node->view.data = words;
        node->view.nodes = words + (source->nodes - source->data);
        *free = node;
        return &node->view;
    }

    inline const void *psramCopy(const void *flash, size_t bytes) noexcept
    {
        if (!flash || !detail::g_texCacheEnabled || !detail::wantsCopy(flash))
            return flash;
        for (const detail::RawCopy *n = detail::g_rawCopies; n; n = n->next)
            if (n->source == flash)
                return n->copy;
        if (memFreeExternal() < bytes + detail::kPsramReserve)
            return flash;
        auto *node = static_cast<detail::RawCopy *>(memAllocExternal(sizeof(detail::RawCopy) + bytes, 16));
        if (!node)
            return flash;
        std::memcpy(node + 1, flash, bytes);
        node->source = flash;
        node->copy = node + 1;
        node->next = detail::g_rawCopies;
        detail::g_rawCopies = node;
        return node->copy;
    }

    inline void psramCopyEnable(bool on) noexcept { detail::g_texCacheEnabled = on; }
}
#else
namespace pip3D
{
    inline const Texture *psramCopy(const Texture *source) noexcept { return source; }
    inline const Texture *const *psramCopy(const Texture *const *list, uint32_t) noexcept { return list; }
    inline const CubeMap *psramCopy(const CubeMap *source) noexcept { return source; }
    inline const Lightmap *psramCopy(const Lightmap *source) noexcept { return source; }
    inline const void *psramCopy(const void *flash, size_t) noexcept { return flash; }

    inline void psramCopyEnable(bool) noexcept {}
}
#endif
