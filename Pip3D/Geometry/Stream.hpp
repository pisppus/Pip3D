#pragma once

#include <cstdint>

#include "Geometry/Format.hpp"

namespace pip3D
{
    class Mesh;
    class MeshStream
    {
    public:
        void tri(const Vertex &a, const Vertex &b, const Vertex &c);

    private:
        friend class Mesh;

        struct Scratch
        {
            uint16_t posTable[256];
            uint16_t attrTable[256];
            int16_t pos[256 * 3];
            uint16_t attr[256 * 3];
            uint16_t posCount;
            uint16_t attrCount;
            uint16_t faceCount;
        };

        enum Phase : uint8_t
        {
            kMeasure,
            kCount,
            kWrite
        };

        void begin(Phase phase) noexcept;
        void finish();
        void flush();

        [[nodiscard]] int32_t findPos(const Vertex &v, uint8_t &slot) const noexcept;
        [[nodiscard]] int32_t findAttr(uint16_t qu, uint16_t qv, uint16_t oct, uint8_t &slot) const noexcept;
        uint16_t insertPos(const Vertex &v, int32_t found, uint8_t slot) noexcept;
        uint16_t insertAttr(uint16_t qu, uint16_t qv, uint16_t oct, int32_t found, uint8_t slot) noexcept;
        void cornerAttr(const Vertex &v, uint16_t &qu, uint16_t &qv, uint16_t &oct) const noexcept;

        Scratch *sc_ = nullptr;
        Phase phase_ = kMeasure;
        bool withUV_ = false;
        bool withNormals_ = false;
        uint32_t attrRec_ = 0;
        uint32_t faceStride_ = 3;
        uint32_t maxTris_ = 64;

        float minU_ = 1e30f, maxU_ = -1e30f, minV_ = 1e30f, maxV_ = -1e30f;
        float uvMinU_ = 0.0f, uvMinV_ = 0.0f, invKU_ = 0.0f, invKV_ = 0.0f;

        uint32_t faces_ = 0;
        uint32_t faceOut_ = 0;
        uint32_t chunkCount_ = 0;
        uint32_t streamBytes_ = 0;
        uint32_t totalPos_ = 0;
        uint32_t totalAttr_ = 0;
        uint32_t chunkDataOffset_ = 0;
        uint32_t chunkFaceOffset_ = 0;

        detail::MeshChunk *outChunks_ = nullptr;
        uint8_t *outFaces_ = nullptr;
        uint8_t *outStream_ = nullptr;
    };
}
