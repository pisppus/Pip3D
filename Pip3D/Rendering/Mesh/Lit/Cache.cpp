#include <cstring>
#include <algorithm>
#include <initializer_list>

#include "Rendering/Mesh/Lit/Cache.hpp"
#include "Core/Display.hpp"
#include "Rendering/Mesh/Chunk/Pool.hpp"

namespace pip3D::detail::mesh
{
    LightCache::LightCache() noexcept
    {
        nextCache_ = s_caches;
        s_caches = this;
        memOnShortage = &LightCache::reclaim;
    }

    LightCache::~LightCache() noexcept
    {
        release();
        for (LightCache **at = &s_caches; *at; at = &(*at)->nextCache_)
        {
            if (*at == this)
            {
                *at = nextCache_;
                break;
            }
        }
    }

    void LightCache::reclaim(size_t) noexcept
    {
        for (LightCache *c = s_caches; c; c = c->nextCache_)
        {
            for (Table *t : {&c->lit_, &c->vlit_, &c->probes_})
            {
                if (t->data && t->used != g_frameStamp && !memIsExternal(t->data))
                    freeTable(*t);
            }
        }
    }

    void LightCache::dropLent() noexcept
    {
        for (LightCache *c = s_caches; c; c = c->nextCache_)
        {
            for (Table *t : {&c->lit_, &c->vlit_, &c->probes_})
                if (memInLoan(t->data))
                    freeTable(*t);
        }
    }

    void LightCache::freeTable(Table &t) noexcept
    {
        memFree(t.data);
        t = Table{};
    }

    void LightCache::release() noexcept
    {
        freeTable(lit_);
        freeTable(vlit_);
        freeTable(probes_);
    }

    size_t LightCache::requestedBytes() const noexcept
    {
        return lit_.bytes() + vlit_.bytes() + probes_.bytes();
    }

    void LightCache::resetTable(Table &t, uint32_t key) noexcept
    {
        t.key = key;
        memset(t.flags(), 0, t.chunks);
        if (t.itemBytes == sizeof(uint16_t))
            memset(t.data, 0xFF, static_cast<size_t>(t.items) * sizeof(uint16_t));
    }

    bool LightCache::growTable(Table &t, uint16_t items, uint16_t chunks, uint32_t itemBytes,
                               uint16_t maxItems, uint32_t key) noexcept
    {
        if (items == 0 || items > maxItems || chunks == 0)
            return false;
        if (t.cooldown && --t.cooldown)
            return false;

        const size_t bytes = static_cast<size_t>(items) * itemBytes + chunks;

        uint8_t *grown = nullptr;
        if (memFitsWithReserve(bytes + ChunkPool::scratchHeadroom()))
            grown = static_cast<uint8_t *>(memAlloc(bytes, 4));
        if (!grown)
            grown = static_cast<uint8_t *>(memAllocLent(bytes, 4));
        if (unlikely(!grown))
        {
            t.cooldown = 32;
            memSqueeze();
            return false;
        }
        memFree(t.data);
        t.data = grown;
        t.items = items;
        t.chunks = chunks;
        t.itemBytes = itemBytes;
        t.cooldown = 0;
        resetTable(t, key);
        return true;
    }

#if PIP3D_PSRAM
    bool LightCache::settleBigLit(uint32_t faces, uint32_t key) noexcept
    {
        if (lit_.items != faces || lit_.key != key)
        {
            if (lit_.items != faces)
                freeTable(lit_);
            lit_.items = faces;
            lit_.key = key;
            lit_.cooldown = kSettleFrames;
            lit_.used = g_frameStamp;
            return false;
        }
        if (lit_.used == g_frameStamp)
            return false;
        lit_.used = g_frameStamp;
        if (lit_.cooldown && --lit_.cooldown)
            return false;

        const size_t bytes = static_cast<size_t>(faces) * sizeof(uint16_t);
        if (!lit_.data)
            lit_.data = static_cast<uint8_t *>(memAllocExternal(bytes, 4));
        if (!lit_.data)
        {
            lit_.cooldown = kSettleFrames;
            return false;
        }
        lit_.itemBytes = sizeof(uint16_t);
        memset(lit_.data, 0xFF, bytes);
        return true;
    }
#endif
}
