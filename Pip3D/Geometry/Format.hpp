#pragma once

#include <cstdint>

#include "Geometry/Quant.hpp"
#include "Math/Color.hpp"
#include "Math/Matrix.hpp"
#include "Math/Vector.hpp"

namespace pip3D
{
    struct alignas(16) Vertex
    {
        int16_t px, py, pz;
        PackedNormal normal;
        float tu, tv;

        constexpr Vertex() : px(0), py(0), pz(0), normal(), tu(0.0f), tv(0.0f) {}
        constexpr Vertex(int16_t x, int16_t y, int16_t z, uint16_t norm,
                         float u = 0.0f, float v = 0.0f)
            : px(x), py(y), pz(z), normal(norm), tu(u), tv(v) {}
    };
    static_assert(sizeof(Vertex) == 16);
    static_assert(alignof(Vertex) == 16);

    struct alignas(2) Face16
    {
        uint16_t v0, v1, v2;
        constexpr Face16() : v0(0), v1(0), v2(0) {}
        constexpr Face16(uint16_t a, uint16_t b, uint16_t c) : v0(a), v1(b), v2(c) {}
    };
    static_assert(sizeof(Face16) == 6);

    namespace detail
    {
        struct alignas(4) MeshChunk
        {
            int16_t minX, minY, minZ;
            int16_t maxX, maxY, maxZ;
            uint32_t dataOffset;
            uint32_t faceOffset;
            uint8_t posCount;
            uint8_t attrCount;
            uint8_t faceCount;
            uint8_t flags;
            uint16_t coneNormal;
            uint8_t coneSin;
            uint8_t posShift;
        };
        static_assert(sizeof(MeshChunk) == 28, "MeshChunk layout changed — sync with Convert.py!");

        struct Face
        {
            uint8_t p0, p1, p2;
            uint8_t a0, a1, a2;
        };
        static_assert(sizeof(Face) == 6, "Face layout changed — sync with Convert.py!");

        struct alignas(4) SubMesh
        {
            uint32_t faceOffset;
            uint32_t faceCount;
            Color color;
            uint16_t texture = 0;
        };
        static_assert(sizeof(SubMesh) == 12, "SubMesh layout changed — sync with Convert.py!");
        static_assert(alignof(SubMesh) == 4, "SubMesh alignment drift");

        struct alignas(4) MeshLod
        {
            int16_t minX, minY, minZ;
            int16_t maxX, maxY, maxZ;
            uint16_t error;
            uint16_t parent;
            uint16_t firstChunk;
            uint16_t chunkCount;
        };
        static_assert(sizeof(MeshLod) == 20, "MeshLod layout changed — sync with Convert.py!");

        enum MeshChunkFlags : uint8_t
        {
            kChunkPosDelta8 = 1u << 0,
        };

        struct ChunkPosDecode
        {
            float baseX, baseY, baseZ;
            float k;
        };

        struct ChunkXform
        {
            float m[9];
            float tx, ty, tz;
        };

        [[nodiscard]] PIP3D_FORCE_INLINE uint32_t posRecordSize(const MeshChunk &c) noexcept
        {
            return (c.flags & kChunkPosDelta8) ? 3u : 6u;
        }

        [[nodiscard]] PIP3D_FORCE_INLINE ChunkPosDecode chunkPosDecode(const MeshChunk &c, float qScale) noexcept
        {
            ChunkPosDecode d;
            d.baseX = static_cast<float>(c.minX) * qScale;
            d.baseY = static_cast<float>(c.minY) * qScale;
            d.baseZ = static_cast<float>(c.minZ) * qScale;
            d.k = qScale * static_cast<float>(1u << c.posShift);
            return d;
        }

        [[nodiscard]] PIP3D_FORCE_INLINE Vector3 chunkPosition(const MeshChunk &c,
                                                               const ChunkPosDecode &d,
                                                               const uint8_t *rec) noexcept
        {
            if (c.flags & kChunkPosDelta8)
            {
                return Vector3(d.baseX + static_cast<float>(rec[0]) * d.k,
                               d.baseY + static_cast<float>(rec[1]) * d.k,
                               d.baseZ + static_cast<float>(rec[2]) * d.k);
            }

            const uint16_t *r = reinterpret_cast<const uint16_t *>(PIP3D_ASSUME_ALIGNED(rec, 2));
            return Vector3(d.baseX + static_cast<float>(r[0]) * d.k,
                           d.baseY + static_cast<float>(r[1]) * d.k,
                           d.baseZ + static_cast<float>(r[2]) * d.k);
        }

        [[nodiscard]] PIP3D_FORCE_INLINE ChunkXform chunkXform(const MeshChunk &c, float qScale,
                                                               const AffineMatrix &world) noexcept
        {
            const ChunkPosDecode d = chunkPosDecode(c, qScale);
            ChunkXform x;
            x.m[0] = d.k * world.m[0];
            x.m[1] = d.k * world.m[1];
            x.m[2] = d.k * world.m[2];
            x.m[3] = d.k * world.m[3];
            x.m[4] = d.k * world.m[4];
            x.m[5] = d.k * world.m[5];
            x.m[6] = d.k * world.m[6];
            x.m[7] = d.k * world.m[7];
            x.m[8] = d.k * world.m[8];
            const Vector3 t = world.transformPoint(Vector3(d.baseX, d.baseY, d.baseZ));
            x.tx = t.x;
            x.ty = t.y;
            x.tz = t.z;
            return x;
        }

        PIP3D_FORCE_INLINE void chunkRecord(const uint8_t *rec, uint32_t recSize,
                                            float &qx, float &qy, float &qz) noexcept
        {
            if (recSize == 3)
            {
                qx = static_cast<float>(rec[0]);
                qy = static_cast<float>(rec[1]);
                qz = static_cast<float>(rec[2]);
            }
            else
            {
                const uint16_t *r = reinterpret_cast<const uint16_t *>(PIP3D_ASSUME_ALIGNED(rec, 2));
                qx = static_cast<float>(r[0]);
                qy = static_cast<float>(r[1]);
                qz = static_cast<float>(r[2]);
            }
        }

        [[nodiscard]] PIP3D_FORCE_INLINE Vector3 chunkPoint(const ChunkXform &x,
                                                            float qx, float qy, float qz) noexcept
        {
            return Vector3(x.m[0] * qx + x.m[3] * qy + x.m[6] * qz + x.tx,
                           x.m[1] * qx + x.m[4] * qy + x.m[7] * qz + x.ty,
                           x.m[2] * qx + x.m[5] * qy + x.m[8] * qz + x.tz);
        }

        [[nodiscard]] PIP3D_FORCE_INLINE Vector3 chunkPoint(const ChunkXform &x,
                                                            const uint8_t *rec,
                                                            uint32_t recSize) noexcept
        {
            float qx, qy, qz;
            chunkRecord(rec, recSize, qx, qy, qz);
            return chunkPoint(x, qx, qy, qz);
        }
    }
}
