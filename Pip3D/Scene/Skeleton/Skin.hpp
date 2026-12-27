#pragma once

#include <cstdint>
#include <vector>

#include "Geometry/Mesh.hpp"
#include "Scene/Skeleton/Skeleton.hpp"

namespace pip3D
{
    class SkinBuilder;
    struct SkinRec
    {
        int16_t q[3];
        int8_t n[3];
        uint8_t b0, b1, w1;
    };
    static_assert(sizeof(SkinRec) == 12);

    class SkinMesh : public Mesh
    {
    public:
        ~SkinMesh();

        void deform(Skeleton &skeleton, bool normals = true, uint32_t hide = 0);
        SkinMesh *clone() const;

        static SkinMesh *fromTables(const Bone *bones, int boneCount, const detail::MeshChunk *chunks, int chunkCount, const detail::Face *faces,
                                    int faceCount, const detail::SubMesh *subs, int subCount, const SkinRec *recs, int recCount,
                                    float reach, const Vector3 &center, float radius);

    private:
        friend class SkinBuilder;
        friend class RigNode;

        struct Shared
        {
            uint32_t refs;
            void *block;
            SkinRec *recs;
        };
        struct Bind
        {
            Quaternion rot;
            Vector3 pos;
        };
        struct Palette;
        struct Job;

        SkinMesh(const detail::MeshChunk *chunks, uint32_t chunkCount, const uint8_t *stream, const detail::Face *faces,
                 uint32_t faceCount, const detail::SubMesh *subs, uint32_t subCount, void *block);

        static void deformPart(void *job, int part);
        void apply(const Palette &pal, uint32_t first, uint32_t step) const;
        void setup(const Bind *bind, uint8_t bones, float reach);
        size_t streamBytes() const;

        const SkinRec *recs_ = nullptr;
        Shared *shared_ = nullptr;
        uint8_t *data_ = nullptr;
        Bind *bind_ = nullptr;
        float reach_ = 1.0f;
        uint32_t split_ = 0;
        uint8_t bones_ = 0;
        bool normals_ = false;
    };

    class SkinBuilder
    {
    public:
        void group(const Color &color);
        uint16_t vertex(float x, float y, float z, uint8_t bone);

        uint16_t vertexW(float x, float y, float z, uint8_t b0, uint8_t b1, uint8_t w1);
        void triangle(uint16_t a, uint16_t b, uint16_t c);

        SkinMesh *finish(const Bone *bones, int count);

    private:
        struct Vert
        {
            float x, y, z;
            uint8_t bone, b1, w1;
            bool fixed;
        };

        std::vector<Vert> v_;
        std::vector<Face16> f_;
        std::vector<detail::SubMesh> groups_;
    };
}
