#pragma once

#include "Core/Logging.hpp"
#include "Core/Mem.hpp"
#include "Geometry/Format.hpp"
#include "Geometry/Stream.hpp"

namespace pip3D::detail
{
    struct MeshTemp
    {
        Vertex *verts;
        Face16 *faces;

        MeshTemp(uint32_t vertCap, uint32_t faceCap) noexcept
            : verts(static_cast<Vertex *>(memAlloc(static_cast<size_t>(vertCap) * sizeof(Vertex), 16))),
              faces(static_cast<Face16 *>(memAlloc(static_cast<size_t>(faceCap) * sizeof(Face16), 4)))
        {
        }

        MeshTemp(const MeshTemp &) = delete;
        MeshTemp &operator=(const MeshTemp &) = delete;

        ~MeshTemp()
        {
            memFree(verts);
            memFree(faces);
        }

        [[nodiscard]] bool ok() const noexcept { return verts && faces; }
    };

    struct VertexRows
    {
        Vertex *rows;

        explicit VertexRows(uint32_t count) noexcept
            : rows(static_cast<Vertex *>(memAlloc(static_cast<size_t>(count) * sizeof(Vertex), 16)))
        {
        }

        VertexRows(const VertexRows &) = delete;
        VertexRows &operator=(const VertexRows &) = delete;

        ~VertexRows() { memFree(rows); }

        [[nodiscard]] bool ok() const noexcept { return rows != nullptr; }
    };

    template <typename Row>
    void sweepRows(MeshStream &s, Vertex *rows, uint16_t pitch, uint8_t segs, uint8_t tubeSegs, Row &&makeRow)
    {
        Vertex *cur = rows;
        Vertex *next = rows + pitch;
        makeRow(0, cur);
        for (uint8_t i = 0; i < segs; ++i)
        {
            makeRow(i + 1, next);
            for (uint8_t j = 0; j < tubeSegs; ++j)
            {
                s.tri(cur[j], next[j + 1], next[j]);
                s.tri(cur[j], cur[j + 1], next[j + 1]);
            }
            Vertex *t = cur;
            cur = next;
            next = t;
        }
    }
}
