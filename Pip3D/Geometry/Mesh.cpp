#include <algorithm>
#include <cmath>
#include <cstring>

#include "Geometry/Mesh.hpp"
#include "Core/Logging.hpp"

namespace pip3D
{
    PIP3D_COLD AABB Mesh::measure() const
    {
        Vector3 lo(1e30f, 1e30f, 1e30f), hi(-1e30f, -1e30f, -1e30f);
        forEachPosition([&](const Vector3 &p) {
            lo.x = p.x < lo.x ? p.x : lo.x;
            lo.y = p.y < lo.y ? p.y : lo.y;
            lo.z = p.z < lo.z ? p.z : lo.z;
            hi.x = p.x > hi.x ? p.x : hi.x;
            hi.y = p.y > hi.y ? p.y : hi.y;
            hi.z = p.z > hi.z ? p.z : hi.z; });
        return AABB(lo, hi);
    }

    PIP3D_COLD void Mesh::measureBounds() const
    {
        if (unlikely(!chunks_ || chunkCount_ == 0 || vertexCount_ == 0))
        {
            boundsCenter_ = Vector3(0.0f, 0.0f, 0.0f);
            boundsRadius_ = 0.0f;
            box_ = AABB();
            flags_ |= kFlagBoundsValid | kFlagBoxValid;
            return;
        }

        box_ = measure();
        const Vector3 c = (box_.min + box_.max) * 0.5f;
        float maxDistSq = 0.0f;
        forEachPosition([&](const Vector3 &p) {
            const float dSq = p.distanceSquared(c);
            maxDistSq = dSq > maxDistSq ? dSq : maxDistSq; });

        boundsCenter_ = c;
        boundsRadius_ = sqrtf(maxDistSq);
        flags_ |= kFlagBoundsValid | kFlagBoxValid;
    }

    PIP3D_COLD void Mesh::measureBox() const
    {
        box_ = (chunks_ && chunkCount_ && vertexCount_) ? measure() : AABB();
        flags_ |= kFlagBoxValid;
    }

    namespace
    {
        PIP3D_FORCE_INLINE uint8_t mix3(uint32_t a, uint32_t b, uint32_t c) noexcept
        {
            uint32_t h = a * 0x9E3779B1u;
            h ^= b * 0x85EBCA77u;
            h ^= c * 0xC2B2AE3Du;
            h ^= h >> 16;
            h *= 0x7FEB352Du;
            h ^= h >> 15;
            return static_cast<uint8_t>(h);
        }
    }

    void MeshStream::begin(Phase phase) noexcept
    {
        phase_ = phase;
        faceOut_ = 0;
        chunkCount_ = 0;
        streamBytes_ = 0;
        totalPos_ = 0;
        totalAttr_ = 0;
        chunkDataOffset_ = 0;
        chunkFaceOffset_ = 0;
        if (phase == kMeasure)
        {
            minU_ = minV_ = 1e30f;
            maxU_ = maxV_ = -1e30f;
            return;
        }
        sc_->posCount = 0;
        sc_->attrCount = 0;
        sc_->faceCount = 0;
        memset(sc_->posTable, 0, sizeof(sc_->posTable));
        memset(sc_->attrTable, 0, sizeof(sc_->attrTable));
    }

    void MeshStream::finish()
    {
        if (phase_ != kMeasure)
            flush();
    }

    void MeshStream::flush()
    {
        if (sc_->faceCount == 0)
            return;

        int32_t minX = 32767, minY = 32767, minZ = 32767;
        int32_t maxX = -32768, maxY = -32768, maxZ = -32768;
        for (uint32_t i = 0; i < sc_->posCount; ++i)
        {
            const int16_t *p = sc_->pos + static_cast<size_t>(i) * 3;
            if (p[0] < minX)
                minX = p[0];
            if (p[0] > maxX)
                maxX = p[0];
            if (p[1] < minY)
                minY = p[1];
            if (p[1] > maxY)
                maxY = p[1];
            if (p[2] < minZ)
                minZ = p[2];
            if (p[2] > maxZ)
                maxZ = p[2];
        }

        const bool delta8 = (maxX - minX) <= 255 && (maxY - minY) <= 255 && (maxZ - minZ) <= 255;
        const uint32_t posRec = delta8 ? 3u : 6u;
        const uint32_t posBytes = static_cast<uint32_t>(sc_->posCount) * posRec;
        const uint32_t chunkStream = posBytes + (posBytes & 1u) + static_cast<uint32_t>(sc_->attrCount) * attrRec_;

        if (phase_ == kWrite)
        {
            detail::MeshChunk &ch = outChunks_[chunkCount_];
            ch.minX = static_cast<int16_t>(minX);
            ch.minY = static_cast<int16_t>(minY);
            ch.minZ = static_cast<int16_t>(minZ);
            ch.maxX = static_cast<int16_t>(maxX);
            ch.maxY = static_cast<int16_t>(maxY);
            ch.maxZ = static_cast<int16_t>(maxZ);
            ch.dataOffset = chunkDataOffset_;
            ch.faceOffset = chunkFaceOffset_;
            ch.posCount = static_cast<uint8_t>(sc_->posCount);
            ch.attrCount = static_cast<uint8_t>(sc_->attrCount);
            ch.faceCount = static_cast<uint8_t>(sc_->faceCount);
            ch.flags = delta8 ? detail::kChunkPosDelta8 : 0;
            ch.coneNormal = 0;
            ch.coneSin = 0;
            ch.posShift = 0;

            uint8_t *out = outStream_ + chunkDataOffset_;
            for (uint32_t i = 0; i < sc_->posCount; ++i)
            {
                const int16_t *p = sc_->pos + static_cast<size_t>(i) * 3;
                if (delta8)
                {
                    out[0] = static_cast<uint8_t>(p[0] - minX);
                    out[1] = static_cast<uint8_t>(p[1] - minY);
                    out[2] = static_cast<uint8_t>(p[2] - minZ);
                    out += 3;
                }
                else
                {
                    const uint16_t rx = static_cast<uint16_t>(p[0] - minX);
                    const uint16_t ry = static_cast<uint16_t>(p[1] - minY);
                    const uint16_t rz = static_cast<uint16_t>(p[2] - minZ);
                    memcpy(out, &rx, 2);
                    memcpy(out + 2, &ry, 2);
                    memcpy(out + 4, &rz, 2);
                    out += 6;
                }
            }
            if (posBytes & 1u)
                *out++ = 0;

            for (uint32_t i = 0; i < sc_->attrCount; ++i)
            {
                const uint16_t *a = sc_->attr + static_cast<size_t>(i) * 3;
                if (withUV_)
                {
                    memcpy(out, a, 2);
                    memcpy(out + 2, a + 1, 2);
                    out += 4;
                }
                if (withNormals_)
                {
                    memcpy(out, a + 2, 2);
                    out += 2;
                }
            }
        }

        const uint32_t padded = chunkStream + ((4 - (chunkStream & 3)) & 3);
        chunkDataOffset_ += padded;
        chunkFaceOffset_ += sc_->faceCount;
        totalPos_ += sc_->posCount;
        totalAttr_ += sc_->attrCount;
        streamBytes_ += padded;
        ++chunkCount_;
        sc_->posCount = 0;
        sc_->attrCount = 0;
        sc_->faceCount = 0;
        memset(sc_->posTable, 0, sizeof(sc_->posTable));
        memset(sc_->attrTable, 0, sizeof(sc_->attrTable));
    }

    int32_t MeshStream::findPos(const Vertex &v, uint8_t &slot) const noexcept
    {
        slot = mix3(static_cast<uint16_t>(v.px), static_cast<uint16_t>(v.py), static_cast<uint16_t>(v.pz));
        while (sc_->posTable[slot] != 0)
        {
            const uint16_t s = static_cast<uint16_t>(sc_->posTable[slot] - 1);
            const int16_t *p = sc_->pos + static_cast<size_t>(s) * 3;
            if (p[0] == v.px && p[1] == v.py && p[2] == v.pz)
                return s;
            slot = static_cast<uint8_t>(slot + 1);
        }
        return -1;
    }

    int32_t MeshStream::findAttr(uint16_t qu, uint16_t qv, uint16_t oct, uint8_t &slot) const noexcept
    {
        slot = mix3(qu, qv, oct);
        while (sc_->attrTable[slot] != 0)
        {
            const uint16_t s = static_cast<uint16_t>(sc_->attrTable[slot] - 1);
            const uint16_t *a = sc_->attr + static_cast<size_t>(s) * 3;
            if (a[0] == qu && a[1] == qv && a[2] == oct)
                return s;
            slot = static_cast<uint8_t>(slot + 1);
        }
        return -1;
    }

    uint16_t MeshStream::insertPos(const Vertex &v, int32_t found, uint8_t slot) noexcept
    {
        if (found >= 0)
            return static_cast<uint16_t>(found);
        int16_t *dst = sc_->pos + static_cast<size_t>(sc_->posCount) * 3;
        dst[0] = v.px;
        dst[1] = v.py;
        dst[2] = v.pz;
        sc_->posTable[slot] = static_cast<uint16_t>(sc_->posCount + 1);
        return sc_->posCount++;
    }

    uint16_t MeshStream::insertAttr(uint16_t qu, uint16_t qv, uint16_t oct, int32_t found, uint8_t slot) noexcept
    {
        if (found >= 0)
            return static_cast<uint16_t>(found);
        uint16_t *dst = sc_->attr + static_cast<size_t>(sc_->attrCount) * 3;
        dst[0] = qu;
        dst[1] = qv;
        dst[2] = oct;
        sc_->attrTable[slot] = static_cast<uint16_t>(sc_->attrCount + 1);
        return sc_->attrCount++;
    }

    void MeshStream::cornerAttr(const Vertex &v, uint16_t &qu, uint16_t &qv, uint16_t &oct) const noexcept
    {
        if (withUV_)
        {
            float q = (v.tu - uvMinU_) * invKU_ + 0.5f;
            qu = static_cast<uint16_t>(q < 0.0f ? 0.0f : (q > 65535.0f ? 65535.0f : q));
            q = (v.tv - uvMinV_) * invKV_ + 0.5f;
            qv = static_cast<uint16_t>(q < 0.0f ? 0.0f : (q > 65535.0f ? 65535.0f : q));
        }
        else
        {
            qu = 0;
            qv = 0;
        }
        oct = withNormals_ ? v.normal.data : uint16_t{0};
    }

    void MeshStream::tri(const Vertex &a, const Vertex &b, const Vertex &c)
    {
        const Vertex *corner[3] = {&a, &b, &c};

        if (phase_ == kMeasure)
        {
            for (const Vertex *v : corner)
            {
                minU_ = v->tu < minU_ ? v->tu : minU_;
                maxU_ = v->tu > maxU_ ? v->tu : maxU_;
                minV_ = v->tv < minV_ ? v->tv : minV_;
                maxV_ = v->tv > maxV_ ? v->tv : maxV_;
            }
            ++faceOut_;
            return;
        }
        if (unlikely(faceOut_ >= faces_))
            return;

        if (sc_->faceCount >= maxTris_)
            flush();

        uint16_t posIdx[3], attrIdx[3];
        uint8_t posSlot[3], attrSlot[3];
        int32_t posFound[3], attrFound[3];
        uint16_t qU[3], qV[3], qOct[3];
        uint32_t newPos = 0, newAttr = 0;

        for (int k = 0; k < 3; ++k)
        {
            const Vertex &v = *corner[k];
            posFound[k] = findPos(v, posSlot[k]);
            if (posFound[k] < 0)
                ++newPos;
            cornerAttr(v, qU[k], qV[k], qOct[k]);
            attrFound[k] = findAttr(qU[k], qV[k], qOct[k], attrSlot[k]);
            if (attrFound[k] < 0)
                ++newAttr;
        }

        if (sc_->posCount + newPos > 255 || sc_->attrCount + newAttr > 255)
        {
            flush();
            for (int k = 0; k < 3; ++k)
            {
                posFound[k] = -1;
                attrFound[k] = -1;
            }
        }

        for (int k = 0; k < 3; ++k)
        {
            posIdx[k] = insertPos(*corner[k], posFound[k], posSlot[k]);
            attrIdx[k] = insertAttr(qU[k], qV[k], qOct[k], attrFound[k], attrSlot[k]);
        }

        if (phase_ == kWrite)
        {
            uint8_t *f = outFaces_ + static_cast<size_t>(faceOut_) * faceStride_;
            f[0] = static_cast<uint8_t>(posIdx[0]);
            f[1] = static_cast<uint8_t>(posIdx[1]);
            f[2] = static_cast<uint8_t>(posIdx[2]);
            if (faceStride_ == 6)
            {
                f[3] = static_cast<uint8_t>(attrIdx[0]);
                f[4] = static_cast<uint8_t>(attrIdx[1]);
                f[5] = static_cast<uint8_t>(attrIdx[2]);
            }
        }
        ++faceOut_;
        ++sc_->faceCount;
    }

    PIP3D_COLD void Mesh::streamImpl(void (*fn)(void *, MeshStream &), void *ctx, uint32_t maxTrisPerChunk)
    {
        if (maxTrisPerChunk == 0 || maxTrisPerChunk > 85)
            maxTrisPerChunk = 85;

        const bool withUV = hasUV();
        const bool withNormals = hasNormals();
        const uint32_t attrRecSize = (withUV ? 4u : 0u) + (withNormals ? 2u : 0u);
        const uint32_t packedFaceStride = (withUV || withNormals) ? 6u : 3u;

        struct ScratchGuard
        {
            MeshStream::Scratch *mem;
            ~ScratchGuard() { memFree(mem); }
        } scratch{static_cast<MeshStream::Scratch *>(memAlloc(sizeof(MeshStream::Scratch), 4))};
        if (unlikely(!scratch.mem))
        {
            LOGE(::pip3D::LOG_MODULE_RESOURCES, "Mesh build: scratch alloc failed");
            return;
        }

        MeshStream s;
        s.sc_ = scratch.mem;
        s.withUV_ = withUV;
        s.withNormals_ = withNormals;
        s.attrRec_ = attrRecSize;
        s.faceStride_ = packedFaceStride;
        s.maxTris_ = maxTrisPerChunk;

        s.begin(MeshStream::kMeasure);
        fn(ctx, s);
        const uint32_t faceCount = s.faceOut_;
        if (unlikely(faceCount == 0))
            return;
        s.faces_ = faceCount;

        if (withUV)
        {
            const float spanU = (s.maxU_ - s.minU_) > 1e-9f ? (s.maxU_ - s.minU_) : 1.0f;
            const float spanV = (s.maxV_ - s.minV_) > 1e-9f ? (s.maxV_ - s.minV_) : 1.0f;
            finalizeUVRange(s.minU_, spanU, s.minV_, spanV);
            s.uvMinU_ = uvMinU_;
            s.uvMinV_ = uvMinV_;
            s.invKU_ = (uvKU_ > 0.0f) ? 1.0f / uvKU_ : 0.0f;
            s.invKV_ = (uvKV_ > 0.0f) ? 1.0f / uvKV_ : 0.0f;
        }

        const auto fill = [&](MeshStream::Phase phase) {
            s.begin(phase);
            fn(ctx, s);
            s.finish();
        };

        const uint32_t maxChunks = (faceCount + maxTrisPerChunk - 1) / maxTrisPerChunk;
        const size_t chunksBytesWorst = static_cast<size_t>(maxChunks) * sizeof(detail::MeshChunk);
        const size_t facesBytes = static_cast<size_t>(faceCount) * packedFaceStride;
        const size_t streamPadWorst = (4 - ((chunksBytesWorst + facesBytes) & 3)) & 3;
        const size_t maxUnique = 3u * maxTrisPerChunk;
        const size_t worstStreamPerChunk = maxUnique * 6u + 1u + maxUnique * attrRecSize + 3u;
        const size_t worstTotal = chunksBytesWorst + facesBytes + streamPadWorst + worstStreamPerChunk * maxChunks;

        bool filled = false;
        constexpr size_t kSinglePassSlack = 48u * 1024u;
        if (worstTotal + kSinglePassSlack <= memLargestInternal())
        {
            uint8_t *block = static_cast<uint8_t *>(memAlloc(worstTotal, 16));
            if (block)
            {
                s.outChunks_ = reinterpret_cast<detail::MeshChunk *>(block);
                s.outFaces_ = block + chunksBytesWorst;
                s.outStream_ = block + chunksBytesWorst + facesBytes + streamPadWorst;
                fill(MeshStream::kWrite);

                const size_t usedTotal = chunksBytesWorst + facesBytes + streamPadWorst + s.chunkDataOffset_;
                if (usedTotal < worstTotal)
                    block = static_cast<uint8_t *>(memShrink(block, usedTotal));
                s.outChunks_ = reinterpret_cast<detail::MeshChunk *>(block);
                s.outFaces_ = block + chunksBytesWorst;
                s.outStream_ = block + chunksBytesWorst + facesBytes + streamPadWorst;
                heapBlock_ = block;
                filled = true;
            }
        }

        if (!filled)
        {
            fill(MeshStream::kCount);
            const size_t chunksBytes = static_cast<size_t>(s.chunkCount_) * sizeof(detail::MeshChunk);
            const size_t streamPad = (4 - ((chunksBytes + facesBytes) & 3)) & 3;
            const size_t totalBytes = chunksBytes + facesBytes + streamPad + s.streamBytes_;

            uint8_t *block = static_cast<uint8_t *>(memAlloc(totalBytes, 16));
            if (unlikely(!block))
            {
                LOGE(::pip3D::LOG_MODULE_RESOURCES, "Mesh build: final alloc failed (%u tris, %u bytes)", (unsigned)faceCount, (unsigned)totalBytes);
                return;
            }
            s.outChunks_ = reinterpret_cast<detail::MeshChunk *>(block);
            s.outFaces_ = block + chunksBytes;
            s.outStream_ = block + chunksBytes + facesBytes + streamPad;
            heapBlock_ = block;
            fill(MeshStream::kWrite);
        }

        chunks_ = s.outChunks_;
        faces_ = reinterpret_cast<const detail::Face *>(s.outFaces_);
        stream_ = s.outStream_;
        subMeshes_ = nullptr;
        chunkCount_ = s.chunkCount_;
        drawChunks_ = s.chunkCount_;
        subMeshCount_ = 0;
        vertexCount_ = s.totalPos_;
        drawVerts_ = s.totalPos_;
        attrCount_ = s.totalAttr_;
        faceCount_ = faceCount;

        constexpr uint16_t kKeepMask = kFlagCastShadows | kFlagSingleColorLighting | kFlagWantsTexture | kFlagStaticStorage;
        flags_ = static_cast<uint16_t>((flags_ & kKeepMask) | (withUV ? uint16_t{kFlagHasUV} : uint16_t{0}) |
                                       (withNormals ? uint16_t{kFlagHasNormals} : uint16_t{0}));
    }

    PIP3D_COLD void Mesh::build(const Vertex *verts, uint32_t vertCount, const Face16 *faces, uint32_t faceCount, uint32_t maxTrisPerChunk)
    {
        if (maxTrisPerChunk == 0 || maxTrisPerChunk > 85)
            maxTrisPerChunk = 85;
        if (unlikely(!verts || !faces || faceCount == 0 || vertCount == 0))
            return;

        struct OrderGuard
        {
            uint32_t *keys = nullptr;
            ~OrderGuard() { memFree(keys); }
        } order;
        if (faceCount > maxTrisPerChunk && faceCount <= 2048)
        {
            order.keys = static_cast<uint32_t *>(memAlloc(static_cast<size_t>(faceCount) * 4u, 4));
            if (uint32_t *key = order.keys)
            {
                const auto spread = [](uint32_t v) -> uint32_t {
                    v &= 0x7Fu;
                    v = (v | (v << 8)) & 0x0000F00Fu;
                    v = (v | (v << 4)) & 0x000C30C3u;
                    v = (v | (v << 2)) & 0x00249249u;
                    return v;
                };
                for (uint32_t fi = 0; fi < faceCount; ++fi)
                {
                    const Vertex &a = verts[faces[fi].v0];
                    const Vertex &b = verts[faces[fi].v1];
                    const Vertex &c = verts[faces[fi].v2];
                    const int32_t cx = (a.px + b.px + c.px) / 3 + 32768;
                    const int32_t cy = (a.py + b.py + c.py) / 3 + 32768;
                    const int32_t cz = (a.pz + b.pz + c.pz) / 3 + 32768;
                    const uint32_t morton = spread(static_cast<uint32_t>(cx) >> 9) | (spread(static_cast<uint32_t>(cy) >> 9) << 1) |
                                            (spread(static_cast<uint32_t>(cz) >> 9) << 2);
                    key[fi] = (morton << 11) | fi;
                }
                std::sort(key, key + faceCount);
            }
        }

        struct Source
        {
            const Vertex *verts;
            const Face16 *faces;
            const uint32_t *keys;
            uint32_t count;
        } src{verts, faces, order.keys, faceCount};

        streamImpl(
            [](void *ctx, MeshStream &s) {
                const Source &in = *static_cast<const Source *>(ctx);
                for (uint32_t fi = 0; fi < in.count; ++fi)
                {
                    const Face16 &f = in.faces[in.keys ? (in.keys[fi] & 0x7FFu) : fi];
                    s.tri(in.verts[f.v0], in.verts[f.v1], in.verts[f.v2]);
                }
            },
            &src, maxTrisPerChunk);
    }
}
