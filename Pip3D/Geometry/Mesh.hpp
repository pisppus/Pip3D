#pragma once

#include <cstdint>
#include <cstring>

#include "Core/Mem.hpp"
#include "Geometry/Format.hpp"
#include "Geometry/Quant.hpp"
#include "Geometry/Stream.hpp"
#include "Math/Color.hpp"
#include "Math/Shapes.hpp"
#include "Math/Vector.hpp"
#include "Resources/Psram.hpp"

namespace pip3D
{
    struct Texture;
    class MeshBuilder;
    namespace detail
    {
        struct MeshAccess;
    }

    class Mesh
    {
    public:
        Mesh(const Mesh &) = delete;
        Mesh &operator=(const Mesh &) = delete;

        PIP3D_COLD static void destroy(Mesh *m)
        {
            if (m)
                m->deleter_(m);
        }

        [[nodiscard]] PIP3D_FORCE_INLINE uint32_t numFaces() const noexcept { return faceCount_; }
        [[nodiscard]] PIP3D_FORCE_INLINE uint32_t numVertices() const noexcept { return vertexCount_; }
        [[nodiscard]] PIP3D_FORCE_INLINE bool hasUV() const noexcept { return (flags_ & kFlagHasUV) != 0; }
        [[nodiscard]] PIP3D_FORCE_INLINE bool hasNormals() const noexcept { return (flags_ & kFlagHasNormals) != 0; }

        PIP3D_COLD void autoScale(float size)
        {
            qScale_ = size * kQScaleFactor;
            flags_ &= static_cast<uint16_t>(~(kFlagBoundsValid | kFlagBoxValid));
        }

        [[nodiscard]] PIP3D_FORCE_INLINE const Vector3 &center() const
        {
            ensureBounds();
            return boundsCenter_;
        }
        [[nodiscard]] PIP3D_FORCE_INLINE float radius() const
        {
            ensureBounds();
            return boundsRadius_;
        }
        [[nodiscard]] PIP3D_FORCE_INLINE const AABB &box() const
        {
            ensureBounds();
            if (unlikely(!(flags_ & kFlagBoxValid)))
                measureBox();
            return box_;
        }

        PIP3D_FORCE_INLINE void setTexture(const Texture *t) noexcept
        {
            meshTexture_ = psramCopy(t);
            noteCutout();
        }
        [[nodiscard]] PIP3D_FORCE_INLINE const Texture *getTexture() const noexcept { return meshTexture_; }
        PIP3D_COLD void setTextures(const Texture *const *list, uint32_t count) noexcept
        {
            if (memIsExternal(textures_))
                memFree(const_cast<const Texture **>(textures_));
            textures_ = psramCopy(list, list ? count : 0u);
            textureCount_ = list ? count : 0u;
            noteCutout();
        }

        PIP3D_FORCE_INLINE void setCastShadows(bool e) noexcept { setFlag(kFlagCastShadows, e); }
        [[nodiscard]] PIP3D_FORCE_INLINE bool getCastShadows() const noexcept { return (flags_ & kFlagCastShadows) != 0; }
        PIP3D_FORCE_INLINE void setSingleColorLighting(bool e) noexcept { setFlag(kFlagSingleColorLighting, e); }

        template <typename Fn>
        void forEachPosition(Fn &&fn) const
        {
            for (uint32_t ci = 0; ci < chunkCount_; ++ci)
            {
                const detail::MeshChunk &c = chunks_[ci];
                const detail::ChunkPosDecode d = detail::chunkPosDecode(c, qScale_);
                const uint8_t *rec = chunkPositions(c);
                const uint32_t recSize = detail::posRecordSize(c);
                for (uint32_t i = 0; i < c.posCount; ++i, rec += recSize)
                    fn(detail::chunkPosition(c, d, rec));
            }
        }

        template <typename Fn>
        void forEachFace(Fn &&fn) const
        {
            const uint32_t stride = faceStride();
            const uint8_t *PIP3D_RESTRICT fb = reinterpret_cast<const uint8_t *>(faces_);
            uint32_t posBase = 0, attrBase = 0;
            for (uint32_t ci = 0; ci < chunkCount_; ++ci)
            {
                const detail::MeshChunk &c = chunks_[ci];
                const uint8_t *f = fb + static_cast<size_t>(c.faceOffset) * stride;
                if (stride == 6)
                {
                    for (uint32_t i = 0; i < c.faceCount; ++i, f += 6)
                    {
                        fn(c.faceOffset + i,
                           posBase + f[0], posBase + f[1], posBase + f[2],
                           attrBase + f[3], attrBase + f[4], attrBase + f[5]);
                    }
                }
                else
                {
                    for (uint32_t i = 0; i < c.faceCount; ++i, f += 3)
                    {
                        fn(c.faceOffset + i,
                           posBase + f[0], posBase + f[1], posBase + f[2],
                           attrBase, attrBase, attrBase);
                    }
                }
                posBase += c.posCount;
                attrBase += c.attrCount;
            }
        }

    protected:
        Mesh(const detail::MeshChunk *chunks, uint32_t chunkCount,
             const uint8_t *stream, const detail::Face *faces, uint32_t faceCountIn,
             bool hasUV, bool hasNormals,
             bool staticStorage = true,
             const detail::SubMesh *extSubMeshes = nullptr, uint32_t subMeshCountIn = 0)
            : Mesh(baseFlags(staticStorage, hasUV, hasNormals))
        {
            chunkCount_ = chunkCount;
            faceCount_ = faceCountIn;
            chunks_ = chunks;
            faces_ = faces;
            stream_ = stream;
            subMeshes_ = extSubMeshes;
            subMeshCount_ = extSubMeshes ? subMeshCountIn : 0u;
            for (uint32_t i = 0; i < chunkCount_; ++i)
            {
                vertexCount_ += chunks_[i].posCount;
                attrCount_ += chunks_[i].attrCount;
            }
            drawChunks_ = chunkCount_;
            drawVerts_ = vertexCount_;
        }

        PIP3D_COLD explicit Mesh(bool hasUV, bool hasNormals) noexcept
            : Mesh(baseFlags(false, hasUV, hasNormals))
        {
        }

        ~Mesh() { cleanup(); }

        PIP3D_COLD void build(const Vertex *verts, uint32_t vertCount,
                              const Face16 *faces, uint32_t faceCount,
                              uint32_t maxTrisPerChunk = 64);

        template <typename Gen>
        PIP3D_COLD void buildStream(Gen &&gen, uint32_t maxTrisPerChunk = 64)
        {
            streamImpl([](void *g, MeshStream &s) { (*static_cast<Gen *>(g))(s); }, &gen, maxTrisPerChunk);
        }

        PIP3D_FORCE_INLINE void finalizeUVRange(float minU, float spanU,
                                                float minV, float spanV) noexcept
        {
            uvMinU_ = minU;
            uvKU_ = spanU * (1.0f / 65535.0f);
            uvMinV_ = minV;
            uvKV_ = spanV * (1.0f / 65535.0f);
        }

        PIP3D_FORCE_INLINE void finalizeBounds(const Vector3 &boundCenter, float boundRadius)
        {
            boundsCenter_ = boundCenter;
            boundsRadius_ = boundRadius;
            flags_ |= kFlagBoundsValid;
        }

        PIP3D_COLD void finalizeGeometry(uint32_t vCount, uint32_t fCount,
                                         const Vector3 &boundCenter, float boundRadius)
        {
            vertexCount_ = vCount;
            faceCount_ = fCount;
            finalizeBounds(boundCenter, boundRadius);
        }

        PIP3D_FORCE_INLINE void setWantsTexture(bool e) noexcept { setFlag(kFlagWantsTexture, e); }
        PIP3D_FORCE_INLINE void setQuads(bool e) noexcept { setFlag(kFlagQuads, e); }

        PIP3D_COLD void setLods(const detail::MeshLod *lods, uint32_t count, uint32_t baseChunks) noexcept
        {
            lods_ = lods;
            lodCount_ = static_cast<uint16_t>(lods ? count : 0u);
            chunkCount_ = baseChunks;
        }

        template <typename T>
        PIP3D_COLD void bindDeleter() { deleter_ = &typedDeleter<T>; }

        const detail::MeshChunk *chunks_;
        const detail::Face *faces_;
        const uint8_t *stream_;
        const detail::SubMesh *subMeshes_;
        void *heapBlock_;
        uint32_t chunkCount_;
        uint32_t subMeshCount_;
        float qScale_;
        uint32_t vertexCount_;
        uint32_t attrCount_;
        uint32_t faceCount_;
        mutable Vector3 boundsCenter_;
        mutable float boundsRadius_;
        mutable AABB box_;
        const Texture *meshTexture_;
        const Texture *const *textures_ = nullptr;
        uint32_t textureCount_ = 0;
        const detail::MeshLod *lods_ = nullptr;
        uint32_t drawChunks_ = 0;
        uint32_t drawVerts_ = 0;
        void (*deleter_)(Mesh *);

    private:
        friend class MeshBuilder;
        friend struct detail::MeshAccess;

        enum FlagBits : uint16_t
        {
            kFlagCastShadows = 1u << 0,
            kFlagSingleColorLighting = 1u << 1,
            kFlagStaticStorage = 1u << 2,
            kFlagBoundsValid = 1u << 3,
            kFlagHasUV = 1u << 4,
            kFlagWantsTexture = 1u << 5,
            kFlagHasNormals = 1u << 6,
            kFlagBoxValid = 1u << 7,
            kFlagCutout = 1u << 8,
            kFlagCutoutAll = 1u << 9,
            kFlagQuads = 1u << 10,
        };

        static constexpr float kQScaleFactor = 0.5f * (1.0f / 32767.0f);

        mutable uint16_t flags_;
        uint16_t lodCount_ = 0;

        float uvMinU_ = 0.0f, uvKU_ = 1.0f / 65535.0f;
        float uvMinV_ = 0.0f, uvKV_ = 1.0f / 65535.0f;

        PIP3D_FORCE_INLINE explicit Mesh(uint16_t flags) noexcept
            : chunks_(nullptr), faces_(nullptr), stream_(nullptr),
              subMeshes_(nullptr), heapBlock_(nullptr),
              chunkCount_(0), subMeshCount_(0),
              qScale_(1.0f), vertexCount_(0), attrCount_(0), faceCount_(0),
              boundsCenter_(0.0f, 0.0f, 0.0f), boundsRadius_(0.0f),
              meshTexture_(nullptr), deleter_(&defaultDeleter), flags_(flags)
        {
        }

        PIP3D_FORCE_INLINE static uint16_t baseFlags(bool staticStorage, bool hasUV, bool hasNormals) noexcept
        {
            return static_cast<uint16_t>(kFlagCastShadows | (staticStorage ? uint16_t{kFlagStaticStorage} : uint16_t{0}) |
                                         (hasUV ? uint16_t{kFlagHasUV} : uint16_t{0}) |
                                         (hasNormals ? uint16_t{kFlagHasNormals} : uint16_t{0}));
        }

        PIP3D_FORCE_INLINE void setFlag(uint16_t bit, bool on) noexcept
        {
            flags_ = static_cast<uint16_t>(on ? (flags_ | bit) : (flags_ & ~bit));
        }

        PIP3D_COLD void noteCutout() noexcept
        {
            bool any = meshTexture_ && meshTexture_->cutout, all = any;
            if (textureCount_ > 0 && subMeshCount_ > 0)
            {
                any = false;
                all = true;
                for (uint32_t i = 0; i < subMeshCount_; ++i)
                {
                    const uint32_t n = subMeshes_[i].texture;
                    const Texture *t = n == 0 ? meshTexture_ : (n <= textureCount_ ? textures_[n - 1] : nullptr);
                    any = any || (t && t->cutout);
                    all = all && t && t->cutout;
                }
            }
            setFlag(kFlagCutout, any);
            setFlag(kFlagCutoutAll, all);
        }

        PIP3D_FORCE_INLINE void ensureBounds() const
        {
            if (unlikely(!(flags_ & kFlagBoundsValid)))
                measureBounds();
        }

        PIP3D_COLD AABB measure() const;
        PIP3D_COLD void measureBounds() const;
        PIP3D_COLD void measureBox() const;
        PIP3D_COLD void streamImpl(void (*fn)(void *, MeshStream &), void *ctx, uint32_t maxTrisPerChunk);

        PIP3D_COLD void cleanup()
        {
            if (!(flags_ & kFlagStaticStorage) && heapBlock_)
                memFree(heapBlock_);
            if (memIsExternal(textures_))
                memFree(const_cast<const Texture **>(textures_));
            textures_ = nullptr;
            heapBlock_ = nullptr;
            chunks_ = nullptr;
            faces_ = nullptr;
            stream_ = nullptr;
            subMeshes_ = nullptr;
        }

        PIP3D_COLD static void defaultDeleter(Mesh *p) { delete p; }

        template <typename T>
        PIP3D_COLD static void typedDeleter(Mesh *p) { delete static_cast<T *>(p); }

        PIP3D_FORCE_INLINE static uint16_t load16(const uint8_t *p) noexcept
        {
            uint16_t r;
#if defined(__GNUC__)
            __builtin_memcpy(&r, PIP3D_ASSUME_ALIGNED(p, 2), 2);
#else
            std::memcpy(&r, p, 2);
#endif
            return r;
        }

        [[nodiscard]] PIP3D_FORCE_INLINE uint32_t attrRecordSize() const noexcept
        {
            return (hasUV() ? 4u : 0u) + (hasNormals() ? 2u : 0u);
        }
        [[nodiscard]] PIP3D_FORCE_INLINE uint32_t faceStride() const noexcept
        {
            return (hasUV() || hasNormals()) ? 6u : 3u;
        }
        [[nodiscard]] PIP3D_FORCE_INLINE const uint8_t *chunkPositions(const detail::MeshChunk &c) const noexcept
        {
            return stream_ + c.dataOffset;
        }
        [[nodiscard]] PIP3D_FORCE_INLINE const uint8_t *chunkAttrs(const detail::MeshChunk &c) const noexcept
        {
            const uint32_t posBytes = static_cast<uint32_t>(c.posCount) * detail::posRecordSize(c);
            return stream_ + c.dataOffset + posBytes + (posBytes & 1u);
        }
    };

    namespace detail
    {
        struct MeshAccess
        {
            [[nodiscard]] static PIP3D_FORCE_INLINE uint32_t numAttrs(const Mesh &m) noexcept { return m.attrCount_; }
            [[nodiscard]] static PIP3D_FORCE_INLINE uint32_t numChunks(const Mesh &m) noexcept { return m.chunkCount_; }
            [[nodiscard]] static PIP3D_FORCE_INLINE uint32_t drawChunks(const Mesh &m) noexcept { return m.drawChunks_; }
            [[nodiscard]] static PIP3D_FORCE_INLINE uint32_t drawVerts(const Mesh &m) noexcept { return m.drawVerts_; }
            [[nodiscard]] static PIP3D_FORCE_INLINE uint32_t drawFaces(const Mesh &m) noexcept
            {
                if (!m.drawChunks_)
                    return 0;
                const detail::MeshChunk &c = m.chunks_[m.drawChunks_ - 1];
                return c.faceOffset + c.faceCount;
            }
            [[nodiscard]] static PIP3D_FORCE_INLINE const detail::MeshLod *lods(const Mesh &m) noexcept { return m.lods_; }
            [[nodiscard]] static PIP3D_FORCE_INLINE uint32_t numLods(const Mesh &m) noexcept { return m.lodCount_; }
            [[nodiscard]] static PIP3D_FORCE_INLINE uint32_t numSubMeshes(const Mesh &m) noexcept { return m.subMeshCount_; }
            [[nodiscard]] static PIP3D_FORCE_INLINE bool hasSubMeshes(const Mesh &m) noexcept { return m.subMeshCount_ > 0; }
            [[nodiscard]] static PIP3D_FORCE_INLINE float getQScale(const Mesh &m) noexcept { return m.qScale_; }
            [[nodiscard]] static PIP3D_FORCE_INLINE const detail::MeshChunk *chunkData(const Mesh &m) noexcept { return m.chunks_; }
            [[nodiscard]] static PIP3D_FORCE_INLINE const detail::MeshChunk &getChunk(const Mesh &m, uint32_t i) noexcept { return m.chunks_[i]; }
            [[nodiscard]] static PIP3D_FORCE_INLINE const detail::Face *faceData(const Mesh &m) noexcept { return m.faces_; }
            [[nodiscard]] static PIP3D_FORCE_INLINE uint32_t attrRecordSize(const Mesh &m) noexcept { return m.attrRecordSize(); }
            [[nodiscard]] static PIP3D_FORCE_INLINE uint32_t faceStride(const Mesh &m) noexcept { return m.faceStride(); }
            [[nodiscard]] static PIP3D_FORCE_INLINE const uint8_t *chunkPositions(const Mesh &m, const detail::MeshChunk &c) noexcept
            {
                return m.chunkPositions(c);
            }
            [[nodiscard]] static PIP3D_FORCE_INLINE const uint8_t *chunkAttrs(const Mesh &m, const detail::MeshChunk &c) noexcept
            {
                return m.chunkAttrs(c);
            }
            static PIP3D_FORCE_INLINE void attrUV(const Mesh &m, const uint8_t *rec, float &u, float &v) noexcept
            {
                u = m.uvMinU_ + static_cast<float>(Mesh::load16(rec)) * m.uvKU_;
                v = m.uvMinV_ + static_cast<float>(Mesh::load16(rec + 2)) * m.uvKV_;
            }
            [[nodiscard]] static PIP3D_FORCE_INLINE PackedNormal attrPackedNormal(const Mesh &m, const uint8_t *rec) noexcept
            {
                return PackedNormal(Mesh::load16(rec + (m.hasUV() ? 4 : 0)));
            }
            [[nodiscard]] static PIP3D_FORCE_INLINE Vector3 attrNormal(const Mesh &m, const uint8_t *rec) noexcept
            {
                return attrPackedNormal(m, rec).unpack();
            }

            [[nodiscard]] static PIP3D_FORCE_INLINE uint32_t subMeshFaceEnd(const Mesh &m, uint32_t i) noexcept
            {
                return m.subMeshes_[i].faceOffset + m.subMeshes_[i].faceCount;
            }
            [[nodiscard]] static uint32_t subMeshOf(const Mesh &m, uint32_t face) noexcept
            {
                uint32_t lo = 0, hi = m.subMeshCount_;
                while (lo < hi)
                {
                    const uint32_t mid = (lo + hi) >> 1;
                    if (subMeshFaceEnd(m, mid) <= face)
                        lo = mid + 1;
                    else
                        hi = mid;
                }
                return lo;
            }
            [[nodiscard]] static PIP3D_FORCE_INLINE Color subMeshColor(const Mesh &m, uint32_t i) noexcept
            {
                return m.subMeshes_[i].color;
            }
            [[nodiscard]] static PIP3D_FORCE_INLINE const Texture *subMeshTexture(const Mesh &m, uint32_t i) noexcept
            {
                const uint32_t t = m.subMeshes_[i].texture;
                if (t == 0)
                    return m.meshTexture_;
                return t <= m.textureCount_ ? m.textures_[t - 1] : nullptr;
            }
            [[nodiscard]] static PIP3D_FORCE_INLINE bool subMeshPlain(const Mesh &m, uint32_t i) noexcept
            {
                return m.subMeshes_[i].texture == 0 && m.meshTexture_ == nullptr;
            }
            [[nodiscard]] static PIP3D_FORCE_INLINE bool quads(const Mesh &m) noexcept { return (m.flags_ & Mesh::kFlagQuads) != 0; }
            [[nodiscard]] static PIP3D_FORCE_INLINE bool multiTextured(const Mesh &m) noexcept
            {
                return m.textureCount_ > 0 && m.subMeshCount_ > 0;
            }
            [[nodiscard]] static PIP3D_FORCE_INLINE bool isTextured(const Mesh &m) noexcept
            {
                return m.meshTexture_ != nullptr || m.textureCount_ > 0;
            }
            [[nodiscard]] static PIP3D_FORCE_INLINE bool cutoutEverywhere(const Mesh &m) noexcept
            {
                return (m.flags_ & Mesh::kFlagCutoutAll) != 0;
            }
            [[nodiscard]] static PIP3D_FORCE_INLINE bool cutoutIn(const Mesh &m, uint32_t first, uint32_t count) noexcept
            {
                if (likely(!(m.flags_ & Mesh::kFlagCutout)))
                    return false;
                if (!multiTextured(m))
                    return true;
                for (uint32_t s = subMeshOf(m, first); s < m.subMeshCount_; ++s)
                {
                    const Texture *t = subMeshTexture(m, s);
                    if (t && t->cutout)
                        return true;
                    if (subMeshFaceEnd(m, s) >= first + count)
                        break;
                }
                return false;
            }
            [[nodiscard]] static PIP3D_FORCE_INLINE bool wantsTexture(const Mesh &m) noexcept
            {
                return (m.flags_ & Mesh::kFlagWantsTexture) != 0;
            }
            [[nodiscard]] static PIP3D_FORCE_INLINE bool getSingleColorLighting(const Mesh &m) noexcept
            {
                return (m.flags_ & Mesh::kFlagSingleColorLighting) != 0;
            }
        };
    }
}
