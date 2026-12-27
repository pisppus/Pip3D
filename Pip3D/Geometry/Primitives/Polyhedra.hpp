#pragma once

#include "Geometry/Mesh.hpp"
#include "Geometry/Quant.hpp"
#include "Math/FastMath.hpp"

namespace pip3D
{
    namespace detail
    {
        inline constexpr MeshChunk s_cubeChunks[1] = {
            {-32767, -32767, -32767, 32767, 32767, 32767, 0u, 0u, 8, 20, 12, 0, 0, 0, 0},
        };

        inline constexpr Face s_cubeFaces[12] = {
            {0, 1, 2, 0, 1, 2},
            {0, 3, 1, 0, 3, 1},
            {4, 5, 6, 4, 5, 6},
            {4, 7, 5, 4, 7, 5},
            {3, 7, 1, 8, 9, 10},
            {3, 5, 7, 8, 11, 9},
            {6, 2, 4, 12, 13, 14},
            {6, 0, 2, 12, 15, 13},
            {2, 7, 4, 0, 1, 2},
            {2, 1, 7, 0, 3, 1},
            {6, 3, 0, 16, 17, 18},
            {6, 5, 3, 16, 19, 17},
        };

        alignas(16) inline constexpr uint8_t s_cubeData[168] = {
            0x00,0x00,0x00,0x00,0x00,0x00,0xFE,0xFF,0xFE,0xFF,0x00,0x00,0xFE,0xFF,0x00,0x00,
            0x00,0x00,0x00,0x00,0xFE,0xFF,0x00,0x00,0xFE,0xFF,0x00,0x00,0xFE,0xFF,0x00,0x00,
            0xFE,0xFF,0xFE,0xFF,0x00,0x00,0x00,0x00,0xFE,0xFF,0xFE,0xFF,0xFE,0xFF,0xFE,0xFF,
            0x00,0x00,0xFF,0xFF,0x7F,0xFF,0xFF,0xFF,0x00,0x00,0x7F,0xFF,0xFF,0xFF,0xFF,0xFF,
            0x7F,0xFF,0x00,0x00,0x00,0x00,0x7F,0xFF,0x00,0x00,0xFF,0xFF,0x7F,0x7F,0xFF,0xFF,
            0x00,0x00,0x7F,0x7F,0xFF,0xFF,0xFF,0xFF,0x7F,0x7F,0x00,0x00,0x00,0x00,0x7F,0x7F,
            0x00,0x00,0x00,0x00,0xFF,0x7F,0xFF,0xFF,0xFF,0xFF,0xFF,0x7F,0xFF,0xFF,0x00,0x00,
            0xFF,0x7F,0x00,0x00,0xFF,0xFF,0xFF,0x7F,0x00,0x00,0x00,0x00,0x00,0x7F,0xFF,0xFF,
            0xFF,0xFF,0x00,0x7F,0xFF,0xFF,0x00,0x00,0x00,0x7F,0x00,0x00,0xFF,0xFF,0x00,0x7F,
            0x00,0x00,0xFF,0xFF,0x7F,0x00,0xFF,0xFF,0x00,0x00,0x7F,0x00,0xFF,0xFF,0xFF,0xFF,
            0x7F,0x00,0x00,0x00,0x00,0x00,0x7F,0x00,
        };

        inline constexpr MeshChunk s_pyramidChunks[1] = {
            {-32767, -32767, -32767, 32767, 32767, 32767, 0u, 0u, 5, 13, 6, 0, 0, 0, 0},
        };

        inline constexpr Face s_pyramidFaces[6] = {
            {0, 1, 2, 0, 1, 2},
            {0, 3, 1, 0, 1, 2},
            {0, 4, 3, 3, 4, 5},
            {0, 2, 4, 6, 7, 8},
            {2, 1, 3, 9, 10, 11},
            {2, 3, 4, 9, 11, 12},
        };

        alignas(16) inline constexpr uint8_t s_pyramidData[108] = {
            0xFF,0x7F,0xFE,0xFF,0xFF,0x7F,0xFE,0xFF,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
            0x00,0x00,0xFE,0xFF,0x00,0x00,0xFE,0xFF,0x00,0x00,0x00,0x00,0xFE,0xFF,0x00,0x80,
            0xFF,0xFF,0xAA,0xD4,0xFF,0xFF,0x00,0x00,0xAA,0xD4,0x00,0x00,0x00,0x00,0xAA,0xD4,
            0x00,0x80,0xFF,0xFF,0xAA,0x7F,0xFF,0xFF,0x00,0x00,0xAA,0x7F,0x00,0x00,0x00,0x00,
            0xAA,0x7F,0x00,0x80,0xFF,0xFF,0xAA,0x2A,0xFF,0xFF,0x00,0x00,0xAA,0x2A,0x00,0x00,
            0x00,0x00,0xAA,0x2A,0x00,0x00,0x00,0x00,0x00,0x7F,0xFF,0xFF,0x00,0x00,0x00,0x7F,
            0xFF,0xFF,0xFF,0xFF,0x00,0x7F,0x00,0x00,0xFF,0xFF,0x00,0x7F,
        };

        inline constexpr MeshChunk s_octaChunks[1] = {
            {-32767, -32767, -32767, 32767, 32767, 32767, 0u, 0u, 6, 24, 8, 0, 0, 0, 0},
        };

        inline constexpr Face s_octaFaces[8] = {
            {0, 1, 2, 0, 1, 2},
            {2, 1, 3, 3, 4, 5},
            {3, 1, 4, 6, 7, 8},
            {4, 1, 0, 9, 10, 11},
            {2, 5, 0, 12, 13, 14},
            {3, 5, 2, 15, 16, 17},
            {4, 5, 3, 18, 19, 20},
            {0, 5, 4, 21, 22, 23},
        };

        alignas(16) inline constexpr uint8_t s_octaData[180] = {
            0xFE,0xFF,0xFF,0x7F,0xFF,0x7F,0xFF,0x7F,0xFE,0xFF,0xFF,0x7F,0xFF,0x7F,0xFF,0x7F,
            0xFE,0xFF,0x00,0x00,0xFF,0x7F,0xFF,0x7F,0xFF,0x7F,0xFF,0x7F,0x00,0x00,0xFF,0x7F,
            0x00,0x00,0xFF,0x7F,0x00,0x00,0x00,0x00,0xAA,0xAA,0xFF,0xFF,0x00,0x00,0xAA,0xAA,
            0x00,0x80,0xFF,0xFF,0xAA,0xAA,0x00,0x00,0x00,0x00,0xAA,0x55,0xFF,0xFF,0x00,0x00,
            0xAA,0x55,0x00,0x80,0xFF,0xFF,0xAA,0x55,0x00,0x00,0x00,0x00,0xAA,0x2A,0xFF,0xFF,
            0x00,0x00,0xAA,0x2A,0x00,0x80,0xFF,0xFF,0xAA,0x2A,0x00,0x00,0x00,0x00,0xAA,0xD4,
            0xFF,0xFF,0x00,0x00,0xAA,0xD4,0x00,0x80,0xFF,0xFF,0xAA,0xD4,0x00,0x00,0x00,0x00,
            0x55,0xAA,0xFF,0xFF,0x00,0x00,0x55,0xAA,0x00,0x80,0xFF,0xFF,0x55,0xAA,0x00,0x00,
            0x00,0x00,0x55,0x55,0xFF,0xFF,0x00,0x00,0x55,0x55,0x00,0x80,0xFF,0xFF,0x55,0x55,
            0x00,0x00,0x00,0x00,0x55,0x2A,0xFF,0xFF,0x00,0x00,0x55,0x2A,0x00,0x80,0xFF,0xFF,
            0x55,0x2A,0x00,0x00,0x00,0x00,0x55,0xD4,0xFF,0xFF,0x00,0x00,0x55,0xD4,0x00,0x80,
            0xFF,0xFF,0x55,0xD4,
        };
    }

    class Cube : public Mesh
    {
    public:
        explicit Cube(float size = 1.0f)
            : Mesh(detail::s_cubeChunks, 1, detail::s_cubeData, detail::s_cubeFaces, 12, true, true, true)
        {
            autoScale(size);
            finalizeBounds(Vector3(0.0f, 0.0f, 0.0f), size * 0.8660254f);
            bindDeleter<Cube>();
        }
    };

    class Box : public Mesh
    {
    public:
        Box(float width = 1.0f, float height = 1.0f, float depth = 1.0f)
            : Mesh(true, true)
        {
            const float size = maxf(maxf(width, height), depth);
            autoScale(size);

            const float halfSize = size * 0.5f;
            const float invHalfSize = fastReciprocal(halfSize);
            const float qx = (width * 0.5f * invHalfSize) * 32767.0f;
            const float qy = (height * 0.5f * invHalfSize) * 32767.0f;
            const float qz = (depth * 0.5f * invHalfSize) * 32767.0f;

            const int16_t X = static_cast<int16_t>(detail::quantRoundF(qx));
            const int16_t Y = static_cast<int16_t>(detail::quantRoundF(qy));
            const int16_t Z = static_cast<int16_t>(detail::quantRoundF(qz));

            constexpr uint16_t nNegZ = detail::packNormal(0.0f, 0.0f, -1.0f);
            constexpr uint16_t nPosZ = detail::packNormal(0.0f, 0.0f, 1.0f);
            constexpr uint16_t nPosY = detail::packNormal(0.0f, 1.0f, 0.0f);
            constexpr uint16_t nNegY = detail::packNormal(0.0f, -1.0f, 0.0f);
            constexpr uint16_t nPosX = detail::packNormal(1.0f, 0.0f, 0.0f);
            constexpr uint16_t nNegX = detail::packNormal(-1.0f, 0.0f, 0.0f);

            Vertex verts[24];
            Vertex *PIP3D_RESTRICT vPtr = verts;

            *vPtr++ = Vertex(-X, -Y, -Z, nNegZ, 0.0f, 1.0f);
            *vPtr++ = Vertex(X, -Y, -Z, nNegZ, 1.0f, 1.0f);
            *vPtr++ = Vertex(X, Y, -Z, nNegZ, 1.0f, 0.0f);
            *vPtr++ = Vertex(-X, Y, -Z, nNegZ, 0.0f, 0.0f);

            *vPtr++ = Vertex(X, -Y, Z, nPosZ, 0.0f, 1.0f);
            *vPtr++ = Vertex(-X, -Y, Z, nPosZ, 1.0f, 1.0f);
            *vPtr++ = Vertex(-X, Y, Z, nPosZ, 1.0f, 0.0f);
            *vPtr++ = Vertex(X, Y, Z, nPosZ, 0.0f, 0.0f);

            *vPtr++ = Vertex(-X, Y, -Z, nPosY, 0.0f, 0.0f);
            *vPtr++ = Vertex(X, Y, -Z, nPosY, 1.0f, 0.0f);
            *vPtr++ = Vertex(X, Y, Z, nPosY, 1.0f, 1.0f);
            *vPtr++ = Vertex(-X, Y, Z, nPosY, 0.0f, 1.0f);

            *vPtr++ = Vertex(-X, -Y, Z, nNegY, 0.0f, 0.0f);
            *vPtr++ = Vertex(X, -Y, Z, nNegY, 1.0f, 0.0f);
            *vPtr++ = Vertex(X, -Y, -Z, nNegY, 1.0f, 1.0f);
            *vPtr++ = Vertex(-X, -Y, -Z, nNegY, 0.0f, 1.0f);

            *vPtr++ = Vertex(X, -Y, -Z, nPosX, 0.0f, 1.0f);
            *vPtr++ = Vertex(X, -Y, Z, nPosX, 1.0f, 1.0f);
            *vPtr++ = Vertex(X, Y, Z, nPosX, 1.0f, 0.0f);
            *vPtr++ = Vertex(X, Y, -Z, nPosX, 0.0f, 0.0f);

            *vPtr++ = Vertex(-X, -Y, Z, nNegX, 0.0f, 1.0f);
            *vPtr++ = Vertex(-X, -Y, -Z, nNegX, 1.0f, 1.0f);
            *vPtr++ = Vertex(-X, Y, -Z, nNegX, 1.0f, 0.0f);
            *vPtr++ = Vertex(-X, Y, Z, nNegX, 0.0f, 0.0f);

            Face16 faces[12];
            Face16 *PIP3D_RESTRICT fPtr = faces;
            fPtr[0] = Face16(0, 2, 1);
            fPtr[1] = Face16(0, 3, 2);
            fPtr[2] = Face16(4, 6, 5);
            fPtr[3] = Face16(4, 7, 6);
            fPtr[4] = Face16(8, 10, 9);
            fPtr[5] = Face16(8, 11, 10);
            fPtr[6] = Face16(12, 14, 13);
            fPtr[7] = Face16(12, 15, 14);
            fPtr[8] = Face16(16, 18, 17);
            fPtr[9] = Face16(16, 19, 18);
            fPtr[10] = Face16(20, 22, 21);
            fPtr[11] = Face16(20, 23, 22);

            build(verts, 24, faces, 12);

            const float diagSq = width * width + height * height + depth * depth;
            const float diag = diagSq * fastInvSqrt(diagSq);
            finalizeBounds(Vector3(0.0f, 0.0f, 0.0f), diag * 0.5f);
            bindDeleter<Box>();
        }
    };

    class Pyramid : public Mesh
    {
    public:
        explicit Pyramid(float size = 1.0f)
            : Mesh(detail::s_pyramidChunks, 1, detail::s_pyramidData, detail::s_pyramidFaces, 6, true, true, true)
        {
            autoScale(size);
            finalizeBounds(Vector3(0.0f, -size * 0.25f, 0.0f), size * 0.75f);
            bindDeleter<Pyramid>();
        }
    };

    class Octahedron : public Mesh
    {
    public:
        explicit Octahedron(float size = 1.0f)
            : Mesh(detail::s_octaChunks, 1, detail::s_octaData, detail::s_octaFaces, 8, true, true, true)
        {
            autoScale(size);
            finalizeBounds(Vector3(0.0f, 0.0f, 0.0f), size * 0.5f);
            bindDeleter<Octahedron>();
        }
    };
}
