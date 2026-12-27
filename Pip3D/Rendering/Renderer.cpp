#include <cstring>

#include <Display.hpp>

#include "Rendering/Renderer.hpp"
#include "Core/Logging.hpp"
#include "Rendering/Lighting/Fog.hpp"
#include "Rendering/Lighting/Shading/Kernel.hpp"
#include "Rendering/Mesh/Job.hpp"
#include "Rendering/Rasterizer/Textured/Textured.hpp"
#if PIP3D_TARGET_PC
#include <PipCore/Platforms/Desktop/Runtime.hpp>
#endif

namespace pip3D
{
    Renderer::Renderer()
    {
        lights_.push_back(directionalLight(Vector3(-0.5f, -1.0f, -0.5f), WHITE, 1.0f));
        for (uint8_t &rows : skyRows_)
            rows = SCREEN_BAND_HEIGHT;
    }

    Renderer::~Renderer()
    {
        detail::JobSystem::shutdown();
        Rasterizer::detail::freeTexState(sides_[1].tex);
        sides_[1].tex = nullptr;
        for (detail::os::Semaphore &done : flushDone_)
            done.destroy();
    }

    bool Renderer::init(const DisplayConfig &cfg)
    {
        initialized_ = false;
        if (cfg.width != SCREEN_WIDTH || cfg.height != SCREEN_HEIGHT)
        {
            LOGE(::pip3D::LOG_MODULE_RENDER, "Renderer::init: %dx%d, but the engine was built for %dx%d (menuconfig)",
                 cfg.width, cfg.height, SCREEN_WIDTH, SCREEN_HEIGHT);
            return false;
        }
        detail::JobSystem::init();
        LOGI(::pip3D::LOG_MODULE_RENDER, "Renderer::init: display %dx%d @ %dMHz (cs=%d, dc=%d, mosi=%d, sclk=%d, rst=%d, bl=%d)",
             cfg.width, cfg.height, static_cast<int>(cfg.spi_freq / 1000000), cfg.cs, cfg.dc, cfg.mosi, cfg.sclk, cfg.rst, cfg.bl);

#if PIP3D_TARGET_PC
        auto &runtime = pipcore::desktop::Runtime::instance();
        if (!runtime.configureDisplay(cfg.width, cfg.height) || !runtime.beginDisplay(0))
        {
            LOGE(::pip3D::LOG_MODULE_RENDER, "Renderer::init: pc display init failed");
            return false;
        }
        pcDisplay_ = true;
#else
        for (int i = 0; i < BAND_BUFFERS; ++i)
        {
            flushDone_[i].destroy();
            if (!flushDone_[i].create(1, 1))
                LOGE(::pip3D::LOG_MODULE_RENDER, "Renderer::init: flush semaphore %d failed", i);
        }
        pipcore::Platform *platform = pipcore::GetPlatform();
        if (!platform)
        {
            LOGE(::pip3D::LOG_MODULE_RENDER, "Renderer::init: no pipcore platform");
            return false;
        }
        pipcore::DisplayConfig panel;
        panel.mosi = cfg.mosi;
        panel.sclk = cfg.sclk;
        panel.cs = cfg.cs;
        panel.dc = cfg.dc;
        panel.rst = cfg.rst;
        panel.width = cfg.height;
        panel.height = cfg.width;
        panel.hz = cfg.spi_freq;
#if PIP3D_SIMD && (defined(CONFIG_PIPCORE_DISPLAY_ST7789) || defined(CONFIG_PIPCORE_DISPLAY_ST7796))
        panel.swap = false;
#else
        panel.swap = PIPCORE_DISPLAY_SWAP;
#endif
        if (!platform->configDisplay(panel) || !platform->beginDisplay() || !(display_ = platform->display()))
        {
            LOGE(::pip3D::LOG_MODULE_RENDER, "Renderer::init: display init failed");
            return false;
        }
#endif

        DisplayConfig band = cfg;
        band.width = SURFACE_WIDTH;
        band.height = BAND_HEIGHT;
#if PIP3D_TARGET_PC
        if (!frameBuffer_.init(band, pcDisplay_))
#else
        if (!frameBuffer_.init(band, display_))
#endif
        {
            LOGE(::pip3D::LOG_MODULE_RENDER, "Renderer::init: FrameBuffer::init failed for %dx%d", cfg.width, cfg.height);
            return false;
        }
        for (detail::mesh::RenderSide &side : sides_)
        {
            side.pool.setRanks(bandOrder_.ranks());
            side.cfg = frameBuffer_.getConfig();
            side.cfg.stride = frameBuffer_.getConfig().width;
        }
        activeSides_ = 1;
        splitX_ = static_cast<int16_t>((SCREEN_WIDTH / 2) & ~7);
        viewport_ = Viewport(0, 0, cfg.width, cfg.height);
        bandItems_.reserve(32);
        shadowQueue_.reserve(16);
        opaqueQueue_.reserve(16);
        blobShadowQueue_.reserve(16);

        LOGI(::pip3D::LOG_MODULE_RENDER, "Renderer::init OK: viewport %dx%d", cfg.width, cfg.height);
        initialized_ = true;
        return true;
    }

    void Renderer::prepareFrameState(bool newFrame)
    {
        if (newFrame)
        {
            g_frameStamp++;
            perf_.beginFrame();
            ::pip3D::detail::shading::trimTables();
            detail::mesh::LightCache::trimAll(g_frameStamp);
            detail::mesh::trimVertexCache();
            Rasterizer::detail::trimTexStates(sides_[1].tex);
            for (Light &light : lights_)
                light.prepare();
            ::pip3D::detail::shading::setScales(ambientScale_, exposureScale_);
            stats_ = {};
        }

        const bool stale = viewDirty_ || detail::CameraAccess::viewDirty(camera_) || detail::CameraAccess::projDirty(camera_);
        detail::updateProjection(camera_, viewport_, projector_, frustum_, viewDirty_, kZUnits * camera_.zNear);
        if (stale)
        {
            hfovValid_ = false;
            skyShiftValid_ = false;
            cullView_.build(camera_, viewport_);
            ++viewVersion_;
        }

        detail::mesh::BakedState &baked = detail::mesh::g_baked;
        baked.lightmaps = lightmaps_;
        baked.probes = probes_.valid() ? &probes_ : nullptr;
        const uint32_t bakedKey = static_cast<uint32_t>(baked.lightmaps) |
                                  (static_cast<uint32_t>(reinterpret_cast<uintptr_t>(baked.probes) >> 4) << 16);
        if (bakedKey != baked.key)
        {
            baked.key = bakedKey;
            ++baked.version;
        }

        g_wBufferScale = kZUnits * camera_.zNear;
        if (newFrame)
        {
            zKnee_.next();
            const uint64_t now = getSystemMicros();
            const float real = stepUs_ ? static_cast<float>(now - stepUs_) * 1e-6f : 0.0f;
            stepUs_ = now;
            const float dt = timeStep_ > 0.0f ? timeStep_ : (real > 0.25f ? 0.25f : real);
            frameStep_ = dt;
            lampClock_ += dt;
            detail::CloudAccess::drift(clouds_, dt);
            weather_.beginFrame(*this, dt);
            water_.beginFrame(*this, dt);
            if (skyEnvOn_)
                updateSkyEnv();
        }
        if (water_.submerged())
            Rasterizer::detail::buildFog(Rasterizer::detail::g_fogState, true, water_.fog_.rgb565, g_wBufferScale,
                                         Rasterizer::detail::kFogVisible / water_.sight_);
        else
        {
            const float sight = weather_.visibility();
            Rasterizer::detail::buildFog(Rasterizer::detail::g_fogState, fogEnabled_, getFogColor().rgb565, g_wBufferScale,
                                         fogDensity_ / (sight > 1e-3f ? sight : 1e-3f));
        }

        uint32_t stamp = 0x9E3779B9u;
        const auto mixIn = [&stamp](float f) {
            uint32_t u;
            memcpy(&u, &f, sizeof(u));
            stamp = (stamp ^ u) * 0x01000193u;
        };
        const int lightCount = getLightCount();
        stamp ^= static_cast<uint32_t>(lightCount) * 0x85EBCA77u;
        for (int i = 0; i < lightCount && i < 4; ++i)
        {
            const Light &l = lights_[i];
            mixIn(l.direction.x);
            mixIn(l.direction.y);
            mixIn(l.direction.z);
            mixIn(l.position.x);
            mixIn(l.position.y);
            mixIn(l.position.z);
            mixIn(l.intensity);
            mixIn(detail::LightAccess::r(l));
            mixIn(detail::LightAccess::g(l));
            mixIn(detail::LightAccess::b(l));
        }
        mixIn(ambientScale_);
        mixIn(exposureScale_);
        stamp ^= ::pip3D::detail::shading::version() * 0xC2B2AE3Du;
        lightStamp_ = stamp;
    }

    void Renderer::updateCameraView()
    {
        if (isInitialized())
            prepareFrameState(false);
    }

    void Renderer::setLight(int index, const Light &light)
    {
        if (index < 0)
            return;
        const size_t had = lights_.size();
        if (static_cast<size_t>(index) >= had)
        {
            if (!lights_.resize(static_cast<size_t>(index) + 1))
                return;
            for (size_t i = had; i < lights_.size(); ++i)
                lights_[i] = Light();
        }
        lights_[index] = light;
        lights_[index].prepare();
    }

    Light *Renderer::getLight(int index)
    {
        return index >= 0 && index < getLightCount() ? &lights_[index] : nullptr;
    }

    void Renderer::setMainDirectionalLight(const Vector3 &direction, const Color &color, float intensity)
    {
        if (lights_.empty() && !lights_.resize(1))
            return;
        lights_[0] = directionalLight(direction, color, intensity);
    }

    void Renderer::setLightTemperature(float kelvinTemp)
    {
        if (lights_.empty())
            return;
        lights_[0].color = kelvin(kelvinTemp);
        lights_[0].prepare();
    }

    void Renderer::setProbes(const ProbeGrid &grid)
    {
#if PIP3D_TARGET_PC
        if (!grid.valid())
        {
            clearProbes();
            return;
        }
        const uint32_t bricks = grid.brickCount();
        uint32_t stored = 0, colours = 1;
        for (uint32_t i = 0; i < bricks; ++i)
            if (grid.bricks[i] & 0x8000u)
                colours = colours > (grid.bricks[i] & 0xFFu) + 1u ? colours : (grid.bricks[i] & 0xFFu) + 1u;
            else
                stored = stored > grid.bricks[i] + 1u ? stored : grid.bricks[i] + 1u;
        const size_t cells = static_cast<size_t>(stored) * 64;
        for (size_t i = 0; i < cells; ++i)
            colours = colours > grid.cells[i] + 1u ? colours : grid.cells[i] + 1u;
        if (!probeCells_.resize(cells) || !probeWords_.resize(bricks + colours))
        {
            clearProbes();
            return;
        }
        memcpy(probeCells_.data(), grid.cells, cells);
        memcpy(probeWords_.data(), grid.bricks, bricks * sizeof(uint16_t));
        memcpy(probeWords_.data() + bricks, grid.palette, colours * sizeof(uint16_t));
        probes_ = grid;
        probes_.bricks = probeWords_.data();
        probes_.palette = probeWords_.data() + bricks;
        probes_.cells = probeCells_.data();
#else
        probes_ = grid;
#endif
        probes_.prepare();
    }

    void Renderer::clearProbes()
    {
#if PIP3D_TARGET_PC
        probeWords_.clear();
        probeCells_.clear();
#endif
        probes_ = ProbeGrid();
    }

    void Renderer::setMipmaps(bool on) { Rasterizer::detail::g_mipmapsEnabled = on; }
    void Renderer::setMipmapBias(float bias) { Rasterizer::detail::g_mipmapBias = clamp(bias, -2.0f, 4.0f); }
    void Renderer::setTextureFlatSize(float pixels) { Rasterizer::detail::g_texFlatSize = clamp(pixels, 0.0f, 32.0f); }
}
