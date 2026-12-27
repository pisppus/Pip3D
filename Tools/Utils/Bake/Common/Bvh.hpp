#pragma once

#include <cstdint>
#include <vector>

#include <Pip3D.hpp>

namespace pip3D
{
    namespace Bake
    {
        uint32_t packNormal(const Vector3 &n);
        void tangentBasis(const Vector3 &n, Vector3 &t, Vector3 &b);

        struct BakeTri
        {
            Vector3 v0, e1, e2;
            Vector3 flat;
            Vector3 normal[3];
            float uv[6] = {};
            uint32_t material = 0;

            bool set(const Vector3 &a, const Vector3 &b, const Vector3 &c);
        };

        struct BakeHit
        {
            uint32_t tri = 0;
            float distance = 0.0f;
        };

        class BakeBVH
        {
        public:
            struct Node
            {
                Vector3 lo, hi;
                uint32_t left = 0, right = 0;
                uint32_t first = 0, count = 0;
            };

            explicit BakeBVH(const std::vector<BakeTri> &tris);

            const std::vector<uint32_t> &order() const { return order_; }
            const std::vector<Node> &nodes() const { return nodes_; }

            bool trace(const Vector3 &from, const Vector3 &dir, float far, BakeHit &hit) const;
            bool occluded(const Vector3 &from, const Vector3 &dir, float far) const;

        private:
            uint32_t split(uint32_t first, uint32_t count);

            const std::vector<BakeTri> &tris_;
            std::vector<Vector3> centers_;
            std::vector<uint32_t> order_;
            std::vector<Node> nodes_;
        };
    }
}
