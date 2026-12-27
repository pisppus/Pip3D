#pragma once

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "Core/Mem.hpp"
#include "Core/Platform.hpp"
#include "Core/Display.hpp"
#include "Geometry/Format.hpp"
#include "Math/Vector.hpp"

namespace pip3D::detail::mesh
{
    inline constexpr unsigned kBandCount = SCREEN_BAND_COUNT;
    using BandMask = std::conditional_t<(kBandCount < 16), uint16_t,
                                        std::conditional_t<(kBandCount < 32), uint32_t, uint64_t>>;
    inline constexpr BandMask kClipFace = static_cast<BandMask>(BandMask(1) << kBandCount);
    inline constexpr BandMask kAnyBand = static_cast<BandMask>(kClipFace - 1);

    PIP3D_FORCE_INLINE constexpr BandMask bandSpan(unsigned first, unsigned last) noexcept
    {
        return static_cast<BandMask>(((BandMask(2) << last) - 1) & ~((BandMask(1) << first) - 1));
    }

    enum ChunkLight : uint8_t
    {
        kChunkLitFaces = 1u << 0,
        kChunkLitVerts = 1u << 1,
    };

    struct ChunkView
    {
        Vector3 *scr = nullptr;
        BandMask *mask = nullptr;
        uint16_t *lit = nullptr;
        uint32_t *vlit = nullptr;
    };

    class ChunkPool
    {
    public:
        static constexpr uint32_t kPageBytes = 256;
        static constexpr uint16_t kNoSlot = 0xFFFFu;
        static constexpr uint32_t kMaxPages = 128;

        ChunkPool() noexcept;
        ~ChunkPool() noexcept;
        ChunkPool(const ChunkPool &) = delete;
        ChunkPool &operator=(const ChunkPool &) = delete;

        [[nodiscard]] static constexpr uint32_t bytesFor(const MeshChunk &c, uint8_t light) noexcept
        {
            return ((c.posCount * static_cast<uint32_t>(sizeof(Vector3)) + 3u) & ~3u) +
                   ((c.faceCount * static_cast<uint32_t>(sizeof(BandMask)) + 3u) & ~3u) +
                   ((light & kChunkLitFaces) ? ((c.faceCount * 2u + 3u) & ~3u) : 0u) +
                   ((light & kChunkLitVerts) ? c.attrCount * 4u : 0u);
        }

        [[nodiscard]] static uint32_t scratchHeadroom() noexcept
        {
            return s_scratchWanted > s_scratchHeld ? s_scratchWanted - s_scratchHeld : 0u;
        }

        [[nodiscard]] static ChunkView viewOf(uint8_t *mem, const MeshChunk &chunk, uint8_t light) noexcept
        {
            ChunkView v;
            uint32_t at = (chunk.posCount * sizeof(Vector3) + 3u) & ~3u;
            v.scr = reinterpret_cast<Vector3 *>(mem);
            v.mask = reinterpret_cast<BandMask *>(mem + at);
            at += (chunk.faceCount * sizeof(BandMask) + 3u) & ~3u;
            if (light & kChunkLitFaces)
            {
                v.lit = reinterpret_cast<uint16_t *>(mem + at);
                at += (chunk.faceCount * 2u + 3u) & ~3u;
            }
            if (light & kChunkLitVerts)
                v.vlit = reinterpret_cast<uint32_t *>(mem + at);
            return v;
        }

        void setRanks(const uint8_t *rankOfBand) noexcept { rank_ = rankOfBand; }
        [[nodiscard]] unsigned rankOf(unsigned band) const noexcept { return rank_ ? rank_[band] : band; }

        [[nodiscard]] unsigned lastRankOf(BandMask m) const noexcept
        {
            m = static_cast<BandMask>(m & kAnyBand);
            unsigned last = 0;
            for (unsigned band = 0; m; m >>= 1, ++band)
            {
                if (m & 1u)
                {
                    const unsigned r = rankOf(band);
                    last = r > last ? r : last;
                }
            }
            return last;
        }

        void reset() noexcept;

        void advance(unsigned rank) noexcept;

        [[nodiscard]] uint16_t alloc(uint32_t bytes, unsigned lastRank) noexcept;

        void release(uint16_t slot) noexcept;
        [[nodiscard]] uint8_t *at(uint16_t slot) noexcept { return mem_ + static_cast<size_t>(slot) * kPageBytes; }

        [[nodiscard]] uint8_t *scratch(uint32_t bytes) noexcept;
        void reserve() noexcept
        {
            memoryFailed_ = scratchFailed_ = false;
            (void)ensureMemory();
            (void)scratch(scratchBytes_ > kScratchFloor ? scratchBytes_ : kScratchFloor);
        }

        [[nodiscard]] uint32_t stamp() const noexcept { return stamp_; }

        [[nodiscard]] int band() const noexcept { return band_; }

    private:
        static constexpr uint8_t kRunHead = 0x80u;
        static_assert(kBandCount < kRunHead, "a page tag is the last rank + 1 below the run head bit");
        static constexpr uint32_t kScratchFloor = 1024u;
        static constexpr uint32_t kScratchStep = 512u;
        static constexpr uint32_t kScratchMax =
            ((((255u * sizeof(Vector3)) + 3u) & ~3u) + (((255u * sizeof(BandMask)) + 3u) & ~3u) + 512u + 1020u + 255u) & ~255u;
        static inline uint32_t s_scratchWanted = 0;
        static inline uint32_t s_scratchHeld = 0;

        bool ensureMemory() noexcept;

        uint8_t *mem_ = nullptr;
        uint8_t *scratch_ = nullptr;
        uint32_t scratchBytes_ = 0;
        uint32_t scratchWanted_ = kScratchFloor;
        bool scratchFailed_ = false;
        uint32_t pages_ = 0;
        uint32_t stamp_ = 1;
        int band_ = -1;
        bool memoryFailed_ = false;
        const uint8_t *rank_ = nullptr;
        uint8_t tag_[kMaxPages] = {};
    };
}
