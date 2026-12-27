#pragma once

#include <cstddef>
#include <cstdint>

#include "Core/Display.hpp"
#include "Core/Mem.hpp"
#include "Core/Platform.hpp"

namespace pip3D::detail::mesh
{
    class LightCache
    {
    public:
        static void dropLent() noexcept;

        LightCache() noexcept;
        ~LightCache() noexcept;

        LightCache(const LightCache &) = delete;
        LightCache &operator=(const LightCache &) = delete;
        LightCache(LightCache &&) = delete;
        LightCache &operator=(LightCache &&) = delete;

        void release() noexcept;
        [[nodiscard]] size_t requestedBytes() const noexcept;

        struct Table
        {
            uint8_t *data = nullptr;
            uint32_t items = 0;
            uint16_t chunks = 0;
            uint16_t cooldown = 0;
            uint32_t itemBytes = 0;
            uint32_t key = 0;
            uint32_t used = 0;

            [[nodiscard]] uint8_t *flags() const noexcept { return data + items * itemBytes; }
            [[nodiscard]] size_t bytes() const noexcept
            {
                return data ? static_cast<size_t>(items) * itemBytes + chunks : 0u;
            }
        };

        bool litOk = false;
        bool vlitOk = false;
        bool probesOk = false;

        static constexpr uint16_t kMaxLitFaces = 1024;
        static constexpr uint16_t kMaxVertexLitAttrs = 1024;
        static constexpr uint16_t kMaxProbeVerts = 512;
        static constexpr uint16_t kMaxEnvVerts = 2048;

        static constexpr uint32_t kIdleFrames = 30;
#if PIP3D_PSRAM
        static constexpr uint16_t kSettleFrames = 8;
#endif

        void keep(bool lit, bool vlit, bool probes) noexcept
        {
            if (!lit && lit_.data)
                freeTable(lit_);
            if (!vlit && vlit_.data)
                freeTable(vlit_);
            if (!probes && probes_.data)
                freeTable(probes_);
        }

        static void trimAll(uint32_t frame) noexcept
        {
            if ((frame & 15u) == 0u)
                for (LightCache *c = s_caches; c; c = c->nextCache_)
                    c->trim(frame);
        }

        void trim(uint32_t frame) noexcept
        {
            trimTable(lit_, frame);
            trimTable(vlit_, frame);
            trimTable(probes_, frame);
        }

        [[nodiscard]] bool prepareLit(uint16_t faces, uint16_t chunks, uint32_t key) noexcept
        {
            lit_.used = g_frameStamp;
            return prepare(lit_, faces, chunks, sizeof(uint16_t), kMaxLitFaces, key);
        }
#if PIP3D_PSRAM
        [[nodiscard]] bool prepareBigLit(uint32_t faces, uint32_t key) noexcept
        {
            if (likely(lit_.data && !lit_.cooldown && lit_.items == faces && lit_.key == key))
            {
                lit_.used = g_frameStamp;
                return true;
            }
            return settleBigLit(faces, key);
        }
#else
        [[nodiscard]] static bool prepareBigLit(uint32_t, uint32_t) noexcept { return false; }
#endif
        [[nodiscard]] uint16_t *litColors() noexcept { return reinterpret_cast<uint16_t *>(lit_.data); }
        [[nodiscard]] uint8_t *litFlags() noexcept { return lit_.flags(); }

        [[nodiscard]] bool prepareVertexLit(uint16_t attrs, uint16_t chunks, uint32_t key) noexcept
        {
            vlit_.used = g_frameStamp;
            return prepare(vlit_, attrs, chunks, sizeof(uint32_t), kMaxVertexLitAttrs, key);
        }
        [[nodiscard]] uint32_t *vertexLit() noexcept { return reinterpret_cast<uint32_t *>(vlit_.data); }
        [[nodiscard]] uint8_t *vertexLitFlags() noexcept { return vlit_.flags(); }

        [[nodiscard]] bool prepareVertexColor(uint16_t attrs, uint16_t chunks, uint32_t key) noexcept
        {
            vlit_.used = g_frameStamp;
            return prepare(vlit_, attrs, chunks, sizeof(uint16_t), kMaxEnvVerts, key);
        }
        [[nodiscard]] uint16_t *vertexColors() noexcept { return reinterpret_cast<uint16_t *>(vlit_.data); }

        [[nodiscard]] bool prepareProbes(uint16_t verts, uint16_t chunks, uint32_t key) noexcept
        {
            probes_.used = g_frameStamp;
            return prepare(probes_, verts, chunks, 4u, kMaxProbeVerts, key);
        }
        [[nodiscard]] uint8_t *probePlanes() noexcept { return probes_.data; }
        [[nodiscard]] uint8_t *probeFlags() noexcept { return probes_.flags(); }

    private:
        [[nodiscard]] bool prepare(Table &t, uint16_t items, uint16_t chunks, uint32_t itemBytes,
                                   uint16_t maxItems, uint32_t key) noexcept
        {
            if (likely(t.data && t.items >= items && t.chunks >= chunks && t.itemBytes == itemBytes))
            {
                if (unlikely(t.key != key))
                    resetTable(t, key);
                return true;
            }
            return growTable(t, items, chunks, itemBytes, maxItems, key);
        }
        bool growTable(Table &t, uint16_t items, uint16_t chunks, uint32_t itemBytes,
                       uint16_t maxItems, uint32_t key) noexcept;
        static void resetTable(Table &t, uint32_t key) noexcept;
        static void freeTable(Table &t) noexcept;
        static void trimTable(Table &t, uint32_t frame) noexcept
        {
            if (t.data && frame - t.used > kIdleFrames && !memIsExternal(t.data))
                freeTable(t);
        }
#if PIP3D_PSRAM
        bool settleBigLit(uint32_t faces, uint32_t key) noexcept;
#endif

        LightCache *nextCache_ = nullptr;
        static inline LightCache *s_caches = nullptr;
        static void reclaim(size_t bytes) noexcept;

        Table lit_;
        Table vlit_;
        Table probes_;
    };
}
