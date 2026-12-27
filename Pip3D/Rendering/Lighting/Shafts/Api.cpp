#include "Core/Display.hpp"
#include "Rendering/Lighting/Shafts/Shafts.hpp"
#include "Rendering/Renderer.hpp"

namespace pip3D
{
    namespace detail
    {
        ShaftsDraw g_shaftsDraw = nullptr;
    }

    void Shafts::setEnabled(bool on)
    {
        if (on)
            detail::g_shaftsDraw = &detail::drawShafts;
        if (enabled_ && !on)
            detail::releaseShafts();
        enabled_ = on;
    }

    void Renderer::applyShafts()
    {
        if (!shafts_.isEnabled() || !detail::g_shaftsDraw || (shafts_.n_ == 0 && lamps_.empty()))
            return;

        clearPendingBandBackground();
        const detail::ShaftFrame frame = {frameBuffer_.getBuffer(), zBuffer_.data(), &projector_, camera_.zNear,
                                          shafts_.list_, shafts_.n_, lamps_.data(),
                                          static_cast<int>(lamps_.size()), lampClock_, shafts_.getDensity(),
                                          shafts_.getGlare()};
        detail::g_shaftsDraw(frame);
    }
}
