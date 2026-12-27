#pragma once

#include "Math/Vector.hpp"
#include "Math/Quaternion.hpp"
#include "Math/Color.hpp"

namespace pip3D
{
    class Mesh;
    struct Copy
    {
        Mesh *mesh = nullptr;
        Vector3 position;
        Quaternion rotation;
        Vector3 scale{1.0f, 1.0f, 1.0f};
        Color color = WHITE;
    };

    class CopySource
    {
    public:
        virtual int copies() const = 0;
        virtual bool copy(int i, Copy &out) const = 0;

    protected:
        ~CopySource() = default;
    };
}
