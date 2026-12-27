#pragma once

#include <cstdint>
#include <sys/types.h>

#include "Geometry/Mesh.hpp"

#ifdef quad
#undef quad
#endif

namespace pip3D
{
    class MeshBuilder
    {
    public:
        PIP3D_COLD explicit MeshBuilder(bool hasUV = false, bool hasNormals = true) noexcept;
        PIP3D_COLD ~MeshBuilder();
        MeshBuilder(const MeshBuilder &) = delete;
        MeshBuilder &operator=(const MeshBuilder &) = delete;

        PIP3D_COLD bool reserve(uint16_t vertices, uint16_t faces);

        PIP3D_COLD uint16_t vertex(float x, float y, float z, float u = 0.0f, float v = 0.0f);
        PIP3D_COLD void normal(float x, float y, float z);
        PIP3D_COLD void triangle(uint16_t a, uint16_t b, uint16_t c);
        PIP3D_COLD void quad(uint16_t a, uint16_t b, uint16_t c, uint16_t d);

        [[nodiscard]] uint16_t vertexCount() const noexcept { return vCount_; }
        [[nodiscard]] uint16_t faceCount() const noexcept { return fCount_; }

        PIP3D_COLD Mesh *finish(float worldSize = 0.0f);

    private:
        struct FloatVert
        {
            float x, y, z;
            uint16_t n;
            bool hasN;
        };
        static_assert(sizeof(FloatVert) == sizeof(Vertex), "finish() packs the vertices in place");

        PIP3D_COLD bool growVerts(uint32_t want);
        PIP3D_COLD bool growFaces(uint32_t want);

        FloatVert *verts_;
        float *uv_;
        Face16 *faces_;
        uint16_t vCount_, fCount_;
        uint16_t vCap_, fCap_;
        bool hasUV_, hasNormals_;
        uint16_t armedN_;
        bool armed_;
        uint16_t explicitCount_;
        uint32_t lost_;
    };
}
