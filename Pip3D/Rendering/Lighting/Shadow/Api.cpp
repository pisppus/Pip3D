#include "Core/Display.hpp"
#include "Rendering/Lighting/Shadow/Shadow.hpp"
#include "Rendering/Renderer.hpp"
#include "Rendering/Mesh/Instance.hpp"

namespace pip3D
{
    void Renderer::setShadows(bool on)
    {
        shadowsEnabled_ = on;
        if (!on)
        {
            clearShadowQueue();
            detail::shadows::release();
        }
    }

    void Renderer::queueShadow(MeshInstance *instance)
    {
        if (!shadowsEnabled_ || !instance || !instance->isVisible() || detail::InstanceAccess::lit(*instance, lightmaps_))
            return;
        if (detail::InstanceAccess::blob(*instance))
            blobShadowQueue_.push_back(instance);
        else if (instance->mesh()->getCastShadows() && !detail::MeshAccess::cutoutEverywhere(*instance->mesh()))
            shadowQueue_.push_back(instance);
    }

    Color Renderer::shadowColor() const
    {
        if (!shadowStyle_.autoColor)
            return shadowStyle_.color;
        const Sky &sky = sky_;
        return (sky.isEnabled() ? detail::SkyAccess::horizon(sky) : rgb(40, 42, 50)).darken(200);
    }

    void Renderer::drawShadows()
    {
        if (!blobShadowQueue_.empty())
            drawBlobs();
        applyShadows();
    }

    void Renderer::prepareShadows()
    {
        if (shadowsPrepared_ || !shadowsEnabled_ || shadowQueue_.empty() || lights_.empty())
            return;
        const Light &light = lights_[0];
        if (!(light.intensity > 0.0f))
            return;

        const Camera &cam = camera_;
        detail::shadows::View view;
        view.projector = &projector_;
        view.eye = detail::CameraAccess::eye(cam);
        view.zNear = cam.zNear;
        view.zFar = cam.zFar;
        view.light = light;
        view.style = shadowStyle_;
        view.style.color = shadowColor();
        view.limit = shadowLimit_;
        detail::shadows::beginFrame(view);
        for (MeshInstance *instance : shadowQueue_)
            if (const MeshInstance *left = detail::shadows::addCaster(*instance))
                blobShadowQueue_.push_back(const_cast<MeshInstance *>(left));
        detail::shadows::endFrame();
        shadowsPrepared_ = true;
    }

    bool Renderer::castsShadow(const MeshInstance *instance) const
    {
        return shadowsPrepared_ && detail::shadows::isCaster(*instance);
    }

    void Renderer::applyShadows()
    {
        if (shadowQueue_.empty())
        {
            detail::shadows::idle();
            return;
        }
        prepareShadows();
        if (!shadowsPrepared_)
            return;
        clearPendingBandBackground();
        detail::shadows::drawBand(frameBuffer_.getBuffer(), zBuffer_.data(), g_bandOffsetY);
    }
}
