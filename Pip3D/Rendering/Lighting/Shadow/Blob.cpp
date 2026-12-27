#include "Core/Display.hpp"
#include "Rendering/Renderer.hpp"
#include "Math/Shapes.hpp"
#include "Rendering/Mesh/Instance.hpp"
#include "Rendering/Lighting/Fog.hpp"

namespace pip3D
{
    void Renderer::prepareBlobs()
    {
        blobsReady_ = true;
        blobs_.clear();
        blobs_.reserve(blobShadowQueue_.size());

        const Camera &cam = camera_;
        const Vector3 camFwd = cam.forward();
        const uint16_t colour = shadowColor().rgb565;
        const float opacity = shadowStyle_.opacity;
        static constexpr float kU[4] = {-1.0f, 1.0f, 1.0f, -1.0f};
        static constexpr float kV[4] = {-1.0f, -1.0f, 1.0f, 1.0f};

        for (MeshInstance *inst : blobShadowQueue_)
        {
            const Vector3 pos = inst->position();
            const float own = detail::InstanceAccess::blobRadius(*inst);
            const float radius = own > 0.0f ? own : inst->radius();
            if (opacity <= 0.0f || radius <= 0.0f)
                continue;

            float groundY;
            RaycastHit hit;
            if (rays_ && rays_->raycast(Ray(pos, Vector3(0.0f, -1.0f, 0.0f)), hit, 30.0f))
                groundY = hit.point.y + 0.002f;
            else if (shadowStyle_.groundFn)
                groundY = shadowStyle_.groundFn(pos.x, pos.z) + 0.01f;
            else
                groundY = shadowStyle_.groundY;

            const float fade = 1.0f - maxf(pos.y - groundY, 0.0f) / (radius * 4.0f);
            if (fade <= 0.0f)
                continue;
            uint32_t alpha = static_cast<uint32_t>(opacity * fade * 255.0f);
            if (alpha == 0)
                continue;

            Rasterizer::BlobVertex q[4];
            bool ok = true;
            for (int i = 0; i < 4; ++i)
            {
                const Vector3 v(pos.x + kU[i] * radius, groundY, pos.z + kV[i] * radius);
                const float w = (v - cam.eye).dot(camFwd);
                if (w < cam.zNear + 0.02f)
                {
                    ok = false;
                    break;
                }
                const Vector3 p = projector_.project(v);
                const float rw = fastReciprocal(w);
                q[i] = {p.x, p.y, p.z, rw, kU[i] * rw, kV[i] * rw};
            }
            if (!ok)
                continue;

            alpha = Rasterizer::detail::fogShadowAlpha(alpha, q[0].z, q[1].z, q[2].z);
            if (alpha == 0)
                continue;

            Rasterizer::BlobDisc d;
            if (Rasterizer::setupBlob(d, q, colour, static_cast<uint8_t>(alpha)))
                blobs_.push_back(d);
        }
    }

    void Renderer::drawBlobs()
    {
        if (!blobsReady_)
            prepareBlobs();

        const int top = g_bandOffsetY;
        const int bottom = top + g_bandHeight;
        int area = 0;
        for (const Rasterizer::BlobDisc &d : blobs_)
            if (d.y1 >= top && d.y0 < bottom)
                area += (d.x1 - d.x0) * (std::min<int>(d.y1, bottom) - std::max<int>(d.y0, top));
        if (area == 0)
            return;

        uint16_t *frame = frameBuffer_.getBuffer();
        const uint16_t *depth = zBuffer_.data();
        auto fill = [&](const DisplayConfig &win) {
            for (const Rasterizer::BlobDisc &d : blobs_)
                if (d.y1 >= top && d.y0 < bottom)
                    Rasterizer::drawBlob(d, top, frame, depth, win);
        };

        if (area < 256)
        {
            DisplayConfig whole = frameBuffer_.getConfig();
            whole.stride = whole.width;
            fill(whole);
        }
        else
            forEachWindow([&](const DisplayConfig &win) { fill(win); });
    }
}
