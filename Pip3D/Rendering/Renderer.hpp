#pragma once

#include <cstdint>

#include "Core/Platform.hpp"
#include "Core/Display.hpp"
#include "Core/Os.hpp"
#include "Core/List.hpp"
#include "Core/Timing.hpp"
#include "Core/Jobs.hpp"

#include "Math/Color.hpp"
#include "Math/Dither.hpp"
#include "Math/Vector.hpp"

#include "Camera/Camera.hpp"
#include "Camera/Frustum.hpp"
#include "Camera/Culling.hpp"

#include "Resources/Lightmap.hpp"

#include "Rendering/Buffers/FrameBuffer.hpp"
#include "Rendering/Buffers/ZBuffer.hpp"

#include "Rendering/Frame/BandOrder.hpp"
#include "Rendering/Frame/Projection.hpp"

#include "Rendering/Mesh/Chunk/List.hpp"
#include "Rendering/Mesh/Side.hpp"

#include "Rendering/Environment/EnvMap.hpp"
#include "Rendering/Environment/Sky.hpp"
#include "Rendering/Environment/Clouds/Layer.hpp"
#include "Rendering/Environment/Water/Water.hpp"
#include "Rendering/Environment/Weather.hpp"

#include "Rendering/Lighting/Light.hpp"
#include "Rendering/Lighting/Gloss/Gloss.hpp"
#include "Rendering/Lighting/Lamps/Lamps.hpp"
#include "Rendering/Lighting/Shading/Shading.hpp"
#include "Rendering/Lighting/Shadow/Shadow.hpp"
#include "Rendering/Lighting/Shadow/Blob.hpp"
#include "Rendering/Lighting/Shafts/Shafts.hpp"

#include "Rendering/Effects/FX/Glow/Glow.hpp"
#include "Rendering/Effects/FX/LensFlare.hpp"
#include "Rendering/Effects/Post/Exposure.hpp"
#include "Rendering/Effects/Post/Bloom/Bloom.hpp"
#include "Rendering/Effects/Post/Vignette.hpp"
#include "Rendering/Effects/Post/ColorGrade.hpp"
#include "Rendering/Effects/Post/Aberration.hpp"
#include "Rendering/Effects/Post/MLAA/MLAA.hpp"

#include "Rendering/UI/Hud.hpp"
#include "Rendering/UI/Text.hpp"

namespace pipcore
{
    class Display;
}

namespace pip3D
{
    class MeshInstance;
    class CopySource;
    class Decals;
    struct PlacementSet;
    struct RayCaster;
    struct Texture;

    namespace Rasterizer
    {
        class TexBrush;
    }

    namespace detail
    {
        namespace mesh
        {
            struct Look;
        }
    }

    struct FrameStats
    {
        uint32_t triangles;
        uint32_t backfaceCulled;
        uint32_t instances;
        uint32_t frustumCulled;
        uint32_t occluded;
    };

    class Renderer
    {
    public:
        Renderer();
        ~Renderer();

        bool init(const DisplayConfig &cfg);
        bool isInitialized() const { return initialized_; }

        template <typename Submit, typename Overlay>
        void drawFrame(Submit &&submit, Overlay &&overlay)
        {
            orderBands();
            for (int i = 0; i < BAND_COUNT; ++i)
            {
                const int band = bandAt(i);
                beginFrameBand(band, true);
                drawSky();
                if (i == 0)
                {
                    submitting_ = true;
                    submit(*this);
                    submitting_ = false;
                }
                flushQueue();
                applyGloss();
                applyDecals();
                applyLamps();
                applyShafts();
                overlay(*this, band);
                endFrameBand(band);
            }
        }
        template <typename Submit>
        void drawFrame(Submit &&submit)
        {
            drawFrame(static_cast<Submit &&>(submit), [](Renderer &, int) {});
        }

        void beginFrameBand(int bandIndex, bool reuseQueuedDraws = false);
        void endFrameBand(int bandIndex);
        void orderBands() { bandOrder_.choose(bandReorder_, frameBuffer_.slots()); }
        int bandAt(int i) const { return bandOrder_.bandAt(i); }
        bool bandIsFirst(int band) const { return bandOrder_.rankOf(band) == 0; }
        void bandReorder(bool enabled) { bandReorder_ = enabled; }
        bool bandReorder() const { return bandReorder_; }
        uint8_t bandBuffers() const { return frameBuffer_.slots(); }
        void bandBuffers(uint8_t most) { mostBuffers_ = most; }
        void drawSky();
        void flushQueue();
        void applyGloss();
        void applyDecals();
        void applyLamps();
        void applyShafts();
        void applyPost();
        void setTimeStep(float seconds) { timeStep_ = seconds > 0.0f ? seconds : 0.0f; }
        void captureBands(void (*fn)(int band, const uint16_t *pixels)) { bandHook_ = fn; }

        template <typename Fn>
        void forEachWindow(Fn &&fn)
        {
            struct Run
            {
                Fn *fn;
                DisplayConfig win[2];
                uint32_t done[2];
            };
            Run run;
            run.fn = &fn;
            const DisplayConfig base = frameBuffer_.getConfig();
            if (!windowDual_)
            {
                DisplayConfig whole = base;
                whole.stride = base.width;
                const uint32_t t0 = cpuCycles();
                fn(whole);
                windowBusy_[0] += cpuCycles() - t0;
                return;
            }
            const int16_t cut = windowSplit_;
            for (int s = 0; s < 2; ++s)
            {
                run.win[s] = base;
                run.win[s].stride = base.width;
            }
            run.win[0].minX = 0;
            run.win[0].width = static_cast<uint16_t>(cut);
            run.win[1].minX = static_cast<uint16_t>(cut);
            run.win[1].width = base.width;
            run.done[0] = run.done[1] = 0;
            auto part = [](void *user, int index) {
                Run &r = *static_cast<Run *>(user);
                const uint32_t t0 = cpuCycles();
                if (r.win[index].minX < r.win[index].width)
                    (*r.fn)(r.win[index]);
                r.done[index] = cpuCycles() - t0;
            };
            detail::JobSystem::runTwo(part, &run);
            windowBusy_[0] += run.done[0];
            windowBusy_[1] += run.done[1];
        }

        void draw(MeshInstance *instance);
        void draw(const CopySource &copies);
        void drawPlacements(const PlacementSet &set);
        void drawWater(MeshInstance *surface, int detail = 2);
        void drawTriangle3D(const Vector3 &v0, const Vector3 &v1, const Vector3 &v2, Color color);
        bool fillTriangle(const Vector3 &a, const Vector3 &b, const Vector3 &c, Color color);
        Rasterizer::TexBrush texBrush(const Texture &texture);

        Camera &getCamera() { return camera_; }
        void updateCameraView();
        Vector3 project(const Vector3 &v) const { return projector_.project(v); }
        ScreenRect portal(const Vector3 *corners, int count) const;
        bool surfaceAt(int x, int y, Vector3 &point, Vector3 &normal) const;
        const Viewport &getViewport() const { return viewport_; }
        const Frustum &getFrustum() const { return frustum_; }
        const ScreenProjector &getProjector() const { return projector_; }
        const Culling::CullView &getCullView() const { return cullView_; }
        void cullBackfaces(bool on)
        {
            viewVersion_ += on != cullBackfaces_;
            cullBackfaces_ = on;
        }
        bool cullBackfaces() const { return cullBackfaces_; }
        void cullFrustum(bool on)
        {
            viewVersion_ += on != cullFrustum_;
            cullFrustum_ = on;
        }
        bool cullFrustum() const { return cullFrustum_; }
        void cullOcclusion(bool on) { cullOcclusion_ = on; }
        bool cullOcclusion() const { return cullOcclusion_; }
        void setOpaqueSort(bool on) { opaqueSort_ = on; }
        void setLod(float pixels)
        {
            pixels = pixels > 0.0f ? pixels : 0.0f;
            viewVersion_ += pixels != lodPixels_;
            lodPixels_ = pixels;
        }
        float getLod() const { return lodPixels_; }
        void setAutoDepth(bool on) { zKnee_.setAuto(on); }
        void setDepthKnee(float distance) { zKnee_.fix(kZUnits * camera_.zNear / (distance > camera_.zNear ? distance : camera_.zNear)); }

        void setLight(int index, const Light &light);
        Light *getLight(int index);
        const Light *getLights() const { return lights_.data(); }
        int getLightCount() const { return static_cast<int>(lights_.size()); }
        void clearLights() { lights_.clear(); }
        void setMainDirectionalLight(const Vector3 &direction, const Color &color, float intensity = 1.0f);
        void setShadingMode(ShadingMode mode) { shadingMode_ = mode; }
        ShadingMode getShadingMode() const { return shadingMode_; }
        void setAmbientScale(float s) { ambientScale_ = clamp(s, 0.0f, 2.0f); }
        float getAmbientScale() const { return ambientScale_; }
        void setExposureScale(float s) { exposureScale_ = clamp(s, 0.05f, 2.0f); }
        float getExposureScale() const { return exposureScale_; }
        void setLightmaps(bool on) { lightmaps_ = on; }
        void setProbes(const ProbeGrid &grid);
        void clearProbes();
        const ProbeGrid &getProbes() const { return probes_; }

        int addLamp(const Vector3 &pos, const Color &color, float range, float intensity = 1.0f);
        int addSpot(const Vector3 &pos, const Vector3 &dir, const Color &color, float range,
                    float angleDeg, float intensity = 1.0f, float beam = 0.0f);
        int addWindow(const Vector3 &corner, const Vector3 &sideA, const Vector3 &sideB, const Vector3 &dir,
                      const Color &color, float range, float intensity = 1.0f, float beam = 0.0f);
        Lamp *getLamp(int id);
        void removeLamp(int id);
        void clearLamps();
        int getLampCount() const { return static_cast<int>(lamps_.size()); }
        void setLampAlbedo(float a) { lampAlbedo_ = clamp(a, 0.0f, 1.0f); }
        void setLamps(bool on);
        bool isLamps() const { return lampsEnabled_; }

        void setShadows(bool on);
        void setShadowLimit(int count) { shadowLimit_ = clamp(count, 1, detail::shadows::kMax); }
        int getShadowLimit() const { return shadowLimit_; }
        void setShadowOpacity(float opacity) { shadowStyle_.opacity = clamp(opacity, 0.0f, 1.0f); }
        void setShadowSoftness(float softness) { shadowStyle_.softness = clamp(softness, 0.0f, 1.0f); }
        void setShadowColor(const Color &color)
        {
            shadowStyle_.color = color;
            shadowStyle_.autoColor = false;
        }
        void setShadowColorAuto() { shadowStyle_.autoColor = true; }
        void setShadowPlaneY(float y) { shadowStyle_.groundY = y; }
        void setShadowGround(float (*groundAt)(float x, float z)) { shadowStyle_.groundFn = groundAt; }
        void setPhysicsWorld(const RayCaster *world) { rays_ = world; }
        void setDecals(Decals *decals) { decals_ = decals; }
        Decals *getDecals() const { return decals_; }

        void setClearColor(Color color) { frameBuffer_.setClearColor(color); }
        void setSky(SkyType type);
        void setSky(bool on) { sky_.enabled_ = on; }
        Sky &sky() { return sky_; }
        const Sky &sky() const { return sky_; }
        CloudLayer &clouds() { return clouds_; }
        const CloudLayer &clouds() const { return clouds_; }
        void setSun(bool on) { sunEnabled_ = on; }
        bool isSun() const { return sunEnabled_; }
        void setSun(const Vector3 &toSun, Color color, float intensity = 1.0f);
        const Vector3 &getSunDir() const { return sunDir_; }

        void setFog(float density)
        {
            fogDensity_ = density > 1e-6f ? density : 1e-6f;
            fogEnabled_ = true;
        }
        void setFog(float density, const Color &color)
        {
            setFog(density);
            setFogColor(color);
        }
        void setFog(bool on) { fogEnabled_ = on; }
        void setFogColor(const Color &color)
        {
            fogColor_ = color;
            fogColorAuto_ = false;
        }
        void setFogColorAuto() { fogColorAuto_ = true; }
        Color getFogColor() const { return (fogColorAuto_ && sky_.enabled_) ? sky_.shown(1) : fogColor_; }
        float getFogDensity() const { return fogDensity_; }

        void setEnvMap(const CubeMap *map);
        bool reflectSky(bool on = true, uint8_t shift = 0);
        void setMipmaps(bool on);
        void setMipmapBias(float bias);
        void setTextureFlatSize(float pixels);
        void setDarkNeutral(bool on) { darkFix_ = on ? kDarkNeutral : kDarkPlain; }
        bool darkNeutral() const { return darkFix_.mask != kDarkPlain.mask; }

        Weather &weather() { return weather_; }
        const Weather &weather() const { return weather_; }
        Water &water() { return water_; }
        const Water &water() const { return water_; }
        Glow &glow() { return glow_; }
        const Glow &glow() const { return glow_; }
        LensFlare &lensFlare() { return lensFlare_; }
        const LensFlare &lensFlare() const { return lensFlare_; }
        Exposure &exposure() { return exposure_; }
        const Exposure &exposure() const { return exposure_; }
        Bloom &bloom() { return bloom_; }
        const Bloom &bloom() const { return bloom_; }
        Vignette &vignette() { return vignette_; }
        const Vignette &vignette() const { return vignette_; }
        ColorGrade &colorGrade() { return colorGrade_; }
        const ColorGrade &colorGrade() const { return colorGrade_; }
        Aberration &aberration() { return aberration_; }
        const Aberration &aberration() const { return aberration_; }
        Antialias &antialias() { return antialias_; }
        const Antialias &antialias() const { return antialias_; }
        Gloss &gloss() { return gloss_; }
        const Gloss &gloss() const { return gloss_; }
        Shafts &shafts() { return shafts_; }
        const Shafts &shafts() const { return shafts_; }

        void drawText(int16_t x, int16_t y, const char *text, Color color = WHITE,
                      Align align = Align::Left, uint8_t alpha = 255);
        void drawTextf(int16_t x, int16_t y, Color color, const char *fmt, ...)
            __attribute__((format(printf, 5, 6)));
        void drawTextAuto(int16_t x, int16_t y, const char *text, Align align = Align::Left);
        void drawRect(int16_t x, int16_t y, int16_t w, int16_t h, Color color, uint8_t alpha = 255);
        void drawImage(int16_t x, int16_t y, const Texture &image, Blend blend = Blend::Opaque, uint16_t key = 0xF81F,
                       uint8_t alpha = 255);
        void beginPanel(uint8_t alpha = 160);
        void endPanel();
        void drawStats(Stat items = Stat::Basic, int16_t x = 8, int16_t y = 8,
                       Align align = Align::Left, uint8_t panel = 160);
        void flushHud();
        void setFont(const ui::Font *font = nullptr) { font_ = font; }
        const ui::Font &font() const { return font_ ? *font_ : ui::defaultFont(); }
        int16_t getTextWidth(const char *text) const { return ui::textWidth(text, font()); }
        int16_t getTextHeight() const { return ui::textHeight(font()); }

        float getFPS() const { return perf_.getFPS(); }
        float getAverageFPS() const { return perf_.getAverageFPS(); }
        uint32_t getFrameTime() const { return perf_.getFrameTime(); }
        uint8_t getCoreLoad(int core) const { return coreLoad_[core & 1]; }
        const FrameStats &stats() const { return stats_; }
        uint16_t *getFrameBuffer() const { return const_cast<uint16_t *>(frameBuffer_.getBuffer()); }
        ZBuffer &getZBuffer() { return zBuffer_; }
        const ZBuffer &getZBuffer() const { return zBuffer_; }

    private:
        friend class Glow;
        friend class Bloom;
        friend class Weather;
        friend class Water;
        friend class Emitter;

        static constexpr int BAND_COUNT = SCREEN_BAND_COUNT;
        static constexpr int BAND_HEIGHT = SCREEN_BAND_HEIGHT;

        struct FlushJob
        {
            pipcore::Display *display;
            uint16_t *pixels;
            int16_t x, y, w, h;
            int32_t stride;
            uint32_t count;
            DarkFix darkFix;
            detail::os::Semaphore *done;
            volatile uint32_t elapsedUs;
        };

        bool initialized_ = false;
#if PIP3D_TARGET_PC
        bool pcDisplay_ = false;
#else
        pipcore::Display *display_ = nullptr;
#endif
        FrameBuffer frameBuffer_;
        ZBufferStorage zStorage_;
        ZBuffer zBuffer_{zStorage_.data()};
        ZKnee zKnee_;
        FlushJob flushJobs_[BAND_BUFFERS];
        detail::os::Semaphore flushDone_[BAND_BUFFERS];
        void (*bandHook_)(int band, const uint16_t *pixels) = nullptr;
        DarkFix darkFix_ = kDarkNeutral;
        BandOrder bandOrder_;
        bool bandReorder_ = (PIP3D_BAND_REORDER != 0);
        bool backgroundPending_ = false;
        uint32_t bandStartUs_ = 0;
        uint32_t waitUs_ = 0;
        PerfCounter perf_;
        FrameStats stats_ = {};
        uint32_t trisLast_ = 0;
        uint64_t stepUs_ = 0;
        float timeStep_ = 0.0f;
        float frameStep_ = 1.0f / 30.0f;

        uint16_t calmFrames_ = 0, calmNeeded_ = 120, sinceBack_ = 0xFFFFu, growWait_ = 0;
        uint8_t mostBuffers_ = BAND_BUFFERS;
        uint16_t probeFrames_ = 0, trialFrames_ = 0, restFrames_ = 0;
        uint16_t lentFrames_ = 0, recheck_ = 120;
        uint32_t probeUs_ = 0, trialUs_ = 0;

        detail::mesh::RenderSide sides_[detail::mesh::kRenderSides];
        int activeSides_ = 1;
        bool dual_ = true, windowDual_ = true;
        int16_t splitX_ = SCREEN_WIDTH / 2, windowSplit_ = SCREEN_WIDTH / 2;
        SplitBalance sideBalance_, windowBalance_;
        uint32_t sideBusy_[detail::mesh::kRenderSides] = {}, windowBusy_[2] = {};
        uint8_t coreLoad_[2] = {};

        static void flushJob(void *job);
        void lendBandBuffers();
        void clearPendingBandBackground(bool geometryDone = true);
        void balanceSides();
        void updateCoreLoad();
        bool firstBandOfFrame() const { return bandOrder_.rankOf(g_bandOffsetY / BAND_HEIGHT) == 0; }
        void prepareFrameState(bool newFrame);
        void applyAntialias();

        Camera camera_;
        Viewport viewport_;
        Frustum frustum_;
        ScreenProjector projector_;
        Culling::CullView cullView_;
        bool viewDirty_ = true;
        uint32_t viewVersion_ = 1;
        bool cullBackfaces_ = true, cullFrustum_ = true, cullOcclusion_ = true;
        bool opaqueSort_ = true;
        float lodPixels_ = 1.0f;
        uint32_t getViewProjVersion() const { return viewVersion_; }

        struct BandItem
        {
            MeshInstance *inst;
            uint8_t sides;
        };
        struct Footprint
        {
            uint8_t band0, band1, col0, col1;
        };
        static_assert(SCREEN_BAND_COUNT <= 256 && SURFACE_WIDTH / 8 <= 256, "Footprint holds bands and columns in bytes");
        struct PlannedSet
        {
            const PlacementSet *set;
            uint32_t first;
        };
        static constexpr int kCopySources = 24;
        static constexpr int kQueuedSets = 4;
        static constexpr size_t kPlanTwoCores = 32;

        detail::List<MeshInstance *> opaqueQueue_;
        detail::List<BandItem> bandItems_;
        bool queuePlanned_ = false;
        bool reuseQueue_ = false;
        bool submitting_ = false;
        const CopySource *sources_[kCopySources] = {};
        uint8_t sourceCount_ = 0;
        const PlacementSet *queuedSets_[kQueuedSets] = {};
        uint8_t queuedSetCount_ = 0;
        detail::List<Footprint> copyPrints_, propPrints_;
        PlannedSet planned_[kQueuedSets] = {};
        uint8_t plannedSets_ = 0;
        uint32_t plannedFrame_ = 0;
        size_t planCount_ = 0, planSplit_ = 0;
        uint32_t planSeen_[2] = {}, planCulled_[2] = {};
        MeshInstance *placementInst_[2] = {};
        const PlacementSet *placementSet_ = nullptr;
        int32_t placementPrints_ = -1;

        void planQueue();
        void runPass(bool casters);
        void setupSides(bool split);
        void drawBandItems(bool dual);
        void drawPassOnSide(int side);
        static void passPart(void *self, int part);
        static void wholePart(void *self, int part);
        bool beginGloss();
        void mergeSideStats();
        bool scratchReady();
        bool transientInstance(const MeshInstance *instance) const
        {
            return instance == placementInst_[0] || instance == placementInst_[1];
        }
        bool setCopy(MeshInstance *inst, const CopySource &src, int i);
        Footprint footprintOf(const detail::mesh::ChunkList::SphereTest &sc) const;
        bool touches(const Footprint &f, const detail::mesh::RenderSide &side) const;
        void planHalves(void (*part)(void *, int), size_t count);
        void planCopies();
        static void planCopiesPart(void *self, int part);
        void drawCopiesOnSide(int side);
        static void copiesPart(void *self, int part);
        int32_t planPlacements(const PlacementSet &set);
        static void planPlacementsPart(void *self, int part);
        void drawPlacementSet(const PlacementSet &set);
        void drawPlacementsOnSide(int side);
        static void placementPart(void *self, int part);

        const detail::mesh::ChunkList::SphereTest &sphereOf(MeshInstance *instance);
        void sphereRect(const Vector3 &center, float radius, detail::mesh::ChunkList::SphereTest &sc) const;
        bool placeInBand(MeshInstance *instance, const detail::mesh::ChunkList::SphereTest &sc, BandItem &out);
        bool prepareInstanceDraw(MeshInstance *instance);
        void drawChunksOnSide(MeshInstance *instance, detail::mesh::RenderSide &side);
        const CubeMap *reflectionOf(const MeshInstance *instance) const noexcept;
        detail::mesh::Look lookOf(const MeshInstance &instance) const noexcept;

        detail::List<Light> lights_;
        uint32_t lightStamp_ = 0;
        ShadingMode shadingMode_ = SHADING_FLAT;
        float ambientScale_ = 1.0f, exposureScale_ = 1.0f;
        bool lightmaps_ = false;
        ProbeGrid probes_;
#if PIP3D_TARGET_PC
        detail::List<uint16_t> probeWords_;
        detail::List<uint8_t> probeCells_;
#endif
        detail::List<Lamp> lamps_;
        bool lampsEnabled_ = false;
        float lampAlbedo_ = 0.85f;
        float lampClock_ = 0.0f;
        void setLightTemperature(float kelvinTemp);

        detail::List<MeshInstance *> shadowQueue_, blobShadowQueue_;
        detail::List<Rasterizer::BlobDisc> blobs_;
        detail::shadows::Style shadowStyle_;
        bool shadowsEnabled_ = true, shadowsPrepared_ = false, blobsReady_ = false;
        int shadowLimit_ = 10;
        const RayCaster *rays_ = nullptr;
        void queueShadow(MeshInstance *instance);
        void prepareShadows();
        bool castsShadow(const MeshInstance *instance) const;
        void applyShadows();
        void drawShadows();
        void prepareBlobs();
        void drawBlobs();
        void clearShadowQueue()
        {
            shadowQueue_.clear();
            blobShadowQueue_.clear();
            blobs_.clear();
            blobsReady_ = false;
            shadowsPrepared_ = false;
        }
        Color shadowColor() const;

        Sky sky_;
        CloudLayer clouds_;
        bool sunEnabled_ = true;
        Color sunColor_ = WHITE;
        float sunIntensity_ = 0.0f;
        Vector3 sunDir_ = Vector3(0.0f, 1.0f, 0.0f);
        bool skyDeferred_ = false;
        bool skyCounted_ = false;
        uint8_t skyRows_[SCREEN_BAND_COUNT];
        float hfov_ = 0.0f;
        bool hfovValid_ = false;
        float skyShiftRows_ = 0.0f;
        bool skyShiftValid_ = false;
        const CubeMap *envMap_ = nullptr;
        EnvMap skyEnv_;
        bool skyEnvOn_ = false;
        uint8_t skyEnvLeft_ = 0;
        uint32_t skyEnvKey_ = 0;
        bool fogEnabled_ = false, fogColorAuto_ = true;
        Color fogColor_ = rgb(140, 160, 175);
        float fogDensity_ = 0.03f;
        void finishSky();
        void countSkyRows();
        float skyShiftRows();
        float hfov();
        void fillBackground(float pitchShiftRows);
        void drawSkyLayers(uint16_t *buf, int rowTop, int rows);
        void updateSkyEnv();
        Vector3 sunWorldPosition() const;
        float sunDiskScreenRadius() const;

        Weather weather_;
        Water water_;
        Glow glow_;
        LensFlare lensFlare_;
        Exposure exposure_;
        Gloss gloss_;
        bool glossDone_ = false, copiesInPass_ = false;
        Shafts shafts_;
        Bloom bloom_;
        Vignette vignette_;
        ColorGrade colorGrade_;
        Aberration aberration_;
        Antialias antialias_;
        Decals *decals_ = nullptr;
        void drawLensFlare();
        bool flareScreen(const FlareSource &src, Vector3 &screen, float &diskRadius);

        ui::Hud hud_;
        const ui::Font *font_ = nullptr;
        bool hudDone_ = false;
        bool hudRecording() const { return firstBandOfFrame(); }
    };
}
