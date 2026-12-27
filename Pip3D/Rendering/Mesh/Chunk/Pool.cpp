#include <cstring>

#include "Rendering/Mesh/Chunk/Pool.hpp"
#include "Core/Config.hpp"

namespace pip3D::detail::mesh
{
    namespace
    {
        constexpr uint32_t kPoolPages = (PIP3D_MESH_POOL_KB * 1024u) / ChunkPool::kPageBytes;
        static_assert(kPoolPages >= 16 && kPoolPages <= ChunkPool::kMaxPages,
                      "PIP3D_MESH_POOL_KB must be 4..32");

        PIP3D_FORCE_INLINE constexpr uint32_t pagesFor(uint32_t bytes) noexcept
        {
            return (bytes + ChunkPool::kPageBytes - 1u) / ChunkPool::kPageBytes;
        }
    }

    ChunkPool::ChunkPool() noexcept
    {
        s_scratchWanted += scratchWanted_;
    }

    ChunkPool::~ChunkPool() noexcept
    {
        memFree(mem_);
        memFree(scratch_);
        s_scratchWanted -= scratchWanted_;
        s_scratchHeld -= scratchBytes_;
    }

    bool ChunkPool::ensureMemory() noexcept
    {
        if (mem_)
            return true;
        if (memoryFailed_)
            return false;
        mem_ = static_cast<uint8_t *>(memAlloc(static_cast<size_t>(kPoolPages) * kPageBytes, 16));
        if (!mem_)
        {
            memoryFailed_ = true;
            return false;
        }
        pages_ = kPoolPages;
        return true;
    }

    void ChunkPool::reset() noexcept
    {
        if (++stamp_ == 0)
            stamp_ = 1;
        band_ = -1;
        memset(tag_, 0, sizeof(tag_));
    }

    void ChunkPool::advance(unsigned rank) noexcept
    {
        if (static_cast<int>(rank) <= band_)
            reset();
        band_ = static_cast<int>(rank);
        if (!mem_)
            return;
        for (uint32_t i = 0; i < pages_; ++i)
        {
            if (tag_[i] && static_cast<unsigned>(tag_[i] & ~kRunHead) <= rank)
                tag_[i] = 0;
        }
    }

    PIP3D_IRAM_TEX __attribute__((optimize("Os"))) uint16_t ChunkPool::alloc(uint32_t bytes, unsigned lastRank) noexcept
    {
        if (!ensureMemory())
            return kNoSlot;
        const uint32_t need = pagesFor(bytes);
        if (need == 0 || need > pages_)
            return kNoSlot;

        uint32_t run = 0;
        for (uint32_t i = 0; i < pages_; ++i)
        {
            run = tag_[i] ? 0u : run + 1u;
            if (run == need)
            {
                const uint32_t first = i + 1u - need;
                memset(&tag_[first], static_cast<int>(lastRank + 1u), need);
                tag_[first] |= kRunHead;
                return static_cast<uint16_t>(first);
            }
        }
        return kNoSlot;
    }

    void ChunkPool::release(uint16_t slot) noexcept
    {
        if (slot == kNoSlot || !mem_ || !(tag_[slot] & kRunHead))
            return;
        uint32_t i = slot;
        do
            tag_[i++] = 0;
        while (i < pages_ && tag_[i] && !(tag_[i] & kRunHead));
    }

    uint8_t *ChunkPool::scratch(uint32_t bytes) noexcept
    {
        if (bytes > kScratchMax)
            return nullptr;
        if (bytes > scratchBytes_ && !scratchFailed_)
        {
            const uint32_t want = (bytes + kScratchStep - 1u) & ~(kScratchStep - 1u);
            if (want > scratchWanted_)
            {
                s_scratchWanted += want - scratchWanted_;
                scratchWanted_ = want;
            }
            uint8_t *grown = static_cast<uint8_t *>(memAlloc(want, 16));
            if (grown)
            {
                memFree(scratch_);
                scratch_ = grown;
                s_scratchHeld += want - scratchBytes_;
                scratchBytes_ = want;
            }
            else
                scratchFailed_ = true;
        }
        return bytes <= scratchBytes_ ? scratch_ : nullptr;
    }
}
