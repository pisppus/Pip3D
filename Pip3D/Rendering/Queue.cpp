#include <algorithm>

#include "Rendering/Renderer.hpp"
#include "Rendering/Lighting/Gloss/Shared.hpp"
#include "Rendering/Lighting/Shading/Kernel.hpp"
#include "Rendering/Mesh/Copies.hpp"
#include "Rendering/Mesh/Face/Clip.hpp"
#include "Rendering/Mesh/Instance.hpp"
#include "Rendering/Rasterizer/Solid.hpp"
#include "Rendering/Rasterizer/Textured/Textured.hpp"
#include "Resources/Psram.hpp"

namespace pip3D
{
    namespace
    {
        float scaleOf(const PlacementSet &set, const Mesh &mesh) noexcept
        {
            const float q = detail::MeshAccess::getQScale(mesh);
            return set.scaleProps && q > 0.0f ? set.unitScale / q : 1.0f;
        }
    }

    void Renderer::draw(MeshInstance *instance)
    {
        if (unlikely(!instance || !instance->isVisible()))
            return;

        Mesh *mesh = instance->mesh();
        if (!mesh)
            return;

        queueShadow(instance);
        opaqueQueue_.push_back(instance);
        queuePlanned_ = false;
    }

    void Renderer::draw(const CopySource &copies)
    {
        if (sourceCount_ < kCopySources)
            sources_[sourceCount_++] = &copies;
    }

    void Renderer::drawPlacements(const PlacementSet &set)
    {
        if (!set.placements || set.placementCount == 0 || !set.props || set.propCount == 0)
            return;
        if (submitting_)
        {
            if (queuedSetCount_ < kQueuedSets)
                queuedSets_[queuedSetCount_++] = &set;
            return;
        }
        drawPlacementSet(set);
    }

    ScreenRect Renderer::portal(const Vector3 *corners, int count) const
    {
        const ScreenProjector &p = projector_;
        const float nearW = camera_.zNear;
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
        const auto add = [&](const Vector3 &v, float w) {
            const float k = fastReciprocal(w);
            const float x = (p.ax * v.x + p.ay * v.y + p.az * v.z + p.atx) * k + p.centerX;
            const float y = (p.bx * v.x + p.by * v.y + p.bz * v.z + p.bty) * k + p.centerY;
            x0 = minf(x0, x);
            x1 = maxf(x1, x);
            y0 = minf(y0, y);
            y1 = maxf(y1, y);
        };
        const auto depth = [&p](const Vector3 &v) { return p.wx * v.x + p.wy * v.y + p.wz * v.z + p.wtx; };
        for (int i = 0; i < count; ++i)
        {
            const Vector3 &a = corners[i], &b = corners[i + 1 < count ? i + 1 : 0];
            const float wa = depth(a), wb = depth(b);
            if (wa >= nearW)
                add(a, wa);
            if ((wa >= nearW) != (wb >= nearW))
                add(a + (b - a) * ((nearW - wa) / (wb - wa)), nearW);
        }
        ScreenRect r{1, 1, 0, 0};
        if (x1 < 0.0f || y1 < 0.0f || x0 >= static_cast<float>(SCREEN_WIDTH) || y0 >= static_cast<float>(SCREEN_HEIGHT) || x0 > x1)
            return r;
        r.x0 = static_cast<int16_t>(maxf(x0 - 1.0f, 0.0f));
        r.y0 = static_cast<int16_t>(maxf(y0 - 1.0f, 0.0f));
        r.x1 = static_cast<int16_t>(minf(x1 + 1.0f, static_cast<float>(SURFACE_WIDTH - 1)));
        r.y1 = static_cast<int16_t>(minf(y1 + 1.0f, static_cast<float>(SURFACE_HEIGHT - 1)));
        return r;
    }

    void Renderer::flushQueue()
    {
        clearPendingBandBackground(false);
        prepareShadows();
        runPass(false);
        drawShadows();
        runPass(true);
        finishSky();
    }

    void Renderer::planQueue()
    {
        using detail::InstanceAccess;
        const bool counting = firstBandOfFrame();
        const float zNear = camera_.zNear;
        MeshInstance **queue = opaqueQueue_.data();
        size_t kept = 0;
        for (size_t i = 0, n = opaqueQueue_.size(); i < n; ++i)
        {
            MeshInstance *inst = queue[i];
            if (!inst->isVisible() || !inst->mesh())
                continue;
            const detail::mesh::ChunkList::SphereTest &sc = sphereOf(inst);
            if (!sc.visible)
            {
                stats_.frustumCulled += counting;
                InstanceAccess::chunks(*inst).drop();
                continue;
            }
            if (sc.eyeZ > zNear && sc.radiusPixels < 1.0f)
                continue;
            stats_.instances += counting;
            queue[kept++] = inst;
        }
        opaqueQueue_.resize(kept);
        queuePlanned_ = true;
        if (!opaqueSort_ || kept < 2)
            return;

        struct Key
        {
            float z;
            MeshInstance *inst;
        };
        Key *keys = static_cast<Key *>(memAlloc(kept * sizeof(Key), 4));
        if (!keys)
            return;
        for (size_t i = 0; i < kept; ++i)
            keys[i] = {InstanceAccess::chunks(*queue[i]).sphere.eyeZ, queue[i]};
        std::sort(keys, keys + kept, [](const Key &a, const Key &b) { return a.z < b.z; });
        for (size_t i = 0; i < kept; ++i)
            queue[i] = keys[i].inst;
        memFree(keys);
    }

    void Renderer::runPass(bool casters)
    {
        setupSides(dual_);
        const bool dual = activeSides_ == 2;
        for (int s = 0; s < activeSides_; ++s)
            sides_[s].pool.reserve();

        if (!queuePlanned_)
            planQueue();
        bandItems_.clear();
        BandItem item;
        const float top = static_cast<float>(g_bandOffsetY), bottom = top + static_cast<float>(g_bandHeight);
        for (MeshInstance *inst : opaqueQueue_)
        {
            const detail::mesh::ChunkList::SphereTest &sc = detail::InstanceAccess::chunks(*inst).sphere;
            if (sc.maxY < top || sc.minY >= bottom || castsShadow(inst) != casters)
                continue;
            if (placeInBand(inst, sc, item))
                bandItems_.push_back(item);
        }
        if (!casters && dual && queuedSetCount_ == 0 && !shadowsPrepared_)
        {
            copiesInPass_ = sourceCount_ && scratchReady();
            if (copiesInPass_ && shadingMode_ == SHADING_PHONG)
                ::pip3D::detail::shading::prepareTables();
            if (copiesInPass_ && (firstBandOfFrame() || !reuseQueue_))
                planCopies();
            glossDone_ = beginGloss();
            if (!bandItems_.empty() || copiesInPass_ || glossDone_)
                detail::JobSystem::runTwo(&Renderer::wholePart, this);
            mergeSideStats();
            return;
        }
        drawBandItems(dual);
        if (!casters)
            for (int i = 0; i < queuedSetCount_; ++i)
                drawPlacementSet(*queuedSets_[i]);
        if (!casters && sourceCount_ && scratchReady())
        {
            if (shadingMode_ == SHADING_PHONG)
                ::pip3D::detail::shading::prepareTables();
            if (firstBandOfFrame() || !reuseQueue_)
                planCopies();
            if (dual)
                detail::JobSystem::runTwo(&Renderer::copiesPart, this);
            else
                drawCopiesOnSide(0);
            mergeSideStats();
        }
    }

    void Renderer::setupSides(bool split)
    {
        const DisplayConfig &base = frameBuffer_.getConfig();
        const int16_t fullW = static_cast<int16_t>(base.width);

        if (split && !sides_[1].tex && Rasterizer::detail::texStateInUse())
        {
            sides_[1].tex = Rasterizer::detail::newTexState();
            if (!sides_[1].tex)
                split = false;
        }

        const int16_t cut = split ? static_cast<int16_t>(splitX_ & ~7) : fullW;
        activeSides_ = split ? 2 : 1;
        for (int s = 0; s < activeSides_; ++s)
        {
            detail::mesh::RenderSide &side = sides_[s];
            const int16_t x0 = s == 0 ? static_cast<int16_t>(0) : cut;
            const int16_t w = s == 0 ? cut : static_cast<int16_t>(fullW - cut);
            if (side.x0 != x0 || side.width != w)
            {
                side.x0 = x0;
                side.width = w;
                side.pool.reset();
            }

            side.cfg = base;
            side.cfg.minX = static_cast<uint16_t>(x0);
            side.cfg.width = static_cast<uint16_t>(x0 + w);
            side.cfg.stride = base.width;
            side.zbuf.bind(zStorage_.data());
            side.zbuf.copyShadowFlag(zBuffer_);
            side.proj = projector_;
        }
    }

    void Renderer::drawBandItems(bool dual)
    {
        if (bandItems_.empty())
            return;

        if (!dual)
        {
            drawPassOnSide(0);
        }
        else
        {
            detail::JobSystem::runTwo(&Renderer::passPart, this);
        }
        mergeSideStats();
    }

    void Renderer::drawPassOnSide(int s)
    {
        detail::mesh::RenderSide &side = sides_[s];
        const uint8_t bit = static_cast<uint8_t>(1u << s);
        const uint32_t start = cpuCycles();
        const BandItem *items = bandItems_.data();
        const size_t count = bandItems_.size();
        for (size_t i = 0; i < count; ++i)
        {
            if (items[i].sides & bit)
                drawChunksOnSide(items[i].inst, side);
        }
        side.busyCycles += cpuCycles() - start;
    }

    void Renderer::passPart(void *self, int part)
    {
        static_cast<Renderer *>(self)->drawPassOnSide(part);
    }

    void Renderer::wholePart(void *self, int part)
    {
        Renderer &r = *static_cast<Renderer *>(self);
        if (r.glossDone_)
            detail::gloss::g_pass->enter(part);
        r.drawPassOnSide(part);
        if (r.copiesInPass_)
            r.drawCopiesOnSide(part);
        if (r.glossDone_)
            r.windowBusy_[part] += detail::gloss::g_pass->finish(part);
    }

    void Renderer::mergeSideStats()
    {
        for (int s = 0; s < activeSides_; ++s)
        {
            detail::mesh::RenderSide &side = sides_[s];
            stats_.triangles += side.statsTotal;
            stats_.backfaceCulled += side.statsCulled;
            stats_.occluded += side.statsOccluded;
            sideBusy_[s] += side.busyCycles;
            side.statsTotal = side.statsCulled = side.statsOccluded = side.busyCycles = 0;
        }
    }

    Renderer::Footprint Renderer::footprintOf(const detail::mesh::ChunkList::SphereTest &sc) const
    {
        constexpr Footprint kNone{1, 0, 0, 0};
        constexpr float kBottom = static_cast<float>(BAND_COUNT * BAND_HEIGHT);
        if (!sc.visible || (sc.eyeZ > camera_.zNear && sc.radiusPixels < 1.0f) || sc.maxY < 0.0f || sc.minY >= kBottom)
            return kNone;
        const int32_t xLo = static_cast<int32_t>(maxf(sc.minX, -30000.0f));
        const int32_t xHi = static_cast<int32_t>(minf(sc.maxX, 30000.0f));
        if (xHi < 0 || xLo >= SURFACE_WIDTH)
            return kNone;
        const int32_t y0 = static_cast<int32_t>(maxf(sc.minY, 0.0f));
        const int32_t y1 = static_cast<int32_t>(minf(sc.maxY, kBottom - 1.0f));
        return {static_cast<uint8_t>(y0 / BAND_HEIGHT), static_cast<uint8_t>(y1 / BAND_HEIGHT),
                static_cast<uint8_t>(xLo < 0 ? 0 : xLo >> 3), static_cast<uint8_t>((xHi < SURFACE_WIDTH ? xHi : SURFACE_WIDTH - 1) >> 3)};
    }

    bool Renderer::touches(const Footprint &f, const detail::mesh::RenderSide &side) const
    {
        const int band = g_bandOffsetY / BAND_HEIGHT;
        return band >= f.band0 && band <= f.band1 && f.col1 >= (side.x0 >> 3) && f.col0 < ((side.x0 + side.width) >> 3);
    }

    void Renderer::planHalves(void (*part)(void *, int), size_t count)
    {
        planCount_ = count;
        planSplit_ = count >= kPlanTwoCores ? (count + 1) / 2 : count;
        planSeen_[0] = planSeen_[1] = planCulled_[0] = planCulled_[1] = 0;
        if (planSplit_ < count)
            detail::JobSystem::runTwo(part, this);
        else
            part(this, 0);
        if (firstBandOfFrame())
        {
            stats_.instances += planSeen_[0] + planSeen_[1];
            stats_.frustumCulled += planCulled_[0] + planCulled_[1];
        }
    }

    bool Renderer::scratchReady()
    {
        for (MeshInstance *&inst : placementInst_)
        {
            if (!inst)
                inst = new MeshInstance();
            if (!inst)
                return false;
        }
        return true;
    }

    bool Renderer::setCopy(MeshInstance *inst, const CopySource &src, int i)
    {
        Copy c;
        if (!src.copy(i, c) || !c.mesh)
            return false;
        inst->setMesh(c.mesh);
        inst->setPosition(c.position);
        inst->setRotation(c.rotation);
        inst->setScale(c.scale);
        inst->setColor(c.color);
        return true;
    }

    void Renderer::planCopies()
    {
        size_t total = 0;
        for (int k = 0; k < sourceCount_; ++k)
        {
            const int n = sources_[k]->copies();
            total += n > 0 ? static_cast<size_t>(n) : 0u;
        }
        if (!copyPrints_.resize(total))
            copyPrints_.clear();
        planHalves(&Renderer::planCopiesPart, copyPrints_.size());
    }

    void Renderer::planCopiesPart(void *self, int part)
    {
        Renderer &r = *static_cast<Renderer *>(self);
        MeshInstance *inst = r.placementInst_[part];
        const size_t lo = part ? r.planSplit_ : 0, hi = part ? r.planCount_ : r.planSplit_;
        uint32_t seen = 0, culled = 0;
        size_t at = 0;
        for (int k = 0; k < r.sourceCount_ && at < hi; ++k)
        {
            const CopySource &src = *r.sources_[k];
            const int n = src.copies();
            for (int i = 0; i < n && at < hi; ++i, ++at)
            {
                if (at < lo)
                    continue;
                Footprint &f = r.copyPrints_[at];
                f = {1, 0, 0, 0};
                if (!r.setCopy(inst, src, i))
                    continue;
                const detail::mesh::ChunkList::SphereTest &sc = r.sphereOf(inst);
                culled += !sc.visible;
                f = r.footprintOf(sc);
                seen += f.band0 <= f.band1;
            }
        }
        r.planSeen_[part] = seen;
        r.planCulled_[part] = culled;
    }

    void Renderer::drawCopiesOnSide(int s)
    {
        MeshInstance *inst = placementInst_[s];
        detail::mesh::RenderSide &side = sides_[s];
        const uint32_t start = cpuCycles();
        const Footprint *prints = copyPrints_.data();
        const size_t planned = copyPrints_.size();
        size_t at = 0;
        for (int k = 0; k < sourceCount_ && at < planned; ++k)
        {
            const CopySource &src = *sources_[k];
            const int n = src.copies();
            for (int i = 0; i < n && at < planned; ++i, ++at)
            {
                if (touches(prints[at], side) && setCopy(inst, src, i) && prepareInstanceDraw(inst))
                    drawChunksOnSide(inst, side);
            }
        }
        side.busyCycles += cpuCycles() - start;
    }

    void Renderer::copiesPart(void *self, int part)
    {
        static_cast<Renderer *>(self)->drawCopiesOnSide(part);
    }

    void Renderer::drawPlacementSet(const PlacementSet &set)
    {
        if (!scratchReady())
            return;
        if (shadingMode_ == SHADING_PHONG)
            ::pip3D::detail::shading::prepareTables();

        placementSet_ = &set;
        placementPrints_ = planPlacements(set);
        setupSides(dual_);
        if (activeSides_ == 2)
            detail::JobSystem::runTwo(&Renderer::placementPart, this);
        else
            drawPlacementsOnSide(0);
        placementSet_ = nullptr;
        mergeSideStats();
    }

    int32_t Renderer::planPlacements(const PlacementSet &set)
    {
        if (plannedFrame_ != g_frameStamp)
        {
            plannedFrame_ = g_frameStamp;
            plannedSets_ = 0;
            propPrints_.clear();
        }
        for (int k = 0; k < plannedSets_; ++k)
            if (planned_[k].set == &set)
                return static_cast<int32_t>(planned_[k].first);
        const size_t first = propPrints_.size();
        if (plannedSets_ == kQueuedSets || !propPrints_.resize(first + set.placementCount))
            return -1;
        planned_[plannedSets_++] = {&set, static_cast<uint32_t>(first)};
        placementSet_ = &set;
        placementPrints_ = static_cast<int32_t>(first);
        planHalves(&Renderer::planPlacementsPart, set.placementCount);
        return static_cast<int32_t>(first);
    }

    void Renderer::planPlacementsPart(void *self, int part)
    {
        Renderer &r = *static_cast<Renderer *>(self);
        const PlacementSet &set = *r.placementSet_;
        Footprint *prints = r.propPrints_.data() + r.placementPrints_;
        const size_t lo = part ? r.planSplit_ : 0, hi = part ? r.planCount_ : r.planSplit_;
        const float scale = set.unitScale;
        uint32_t seen = 0, culled = 0;
        for (size_t i = lo; i < hi; ++i)
        {
            const Placement &pl = set.placements[i];
            prints[i] = {1, 0, 0, 0};
            Mesh *mesh = pl.propIndex < set.propCount ? set.props[pl.propIndex] : nullptr;
            if (!(pl.flags & kPlacementVisible) || !mesh)
                continue;
            const float propScale = scaleOf(set, *mesh);
            const Vector3 &c = mesh->center();
            const float radius = (mesh->radius() + fastSqrt(c.x * c.x + c.z * c.z)) * propScale;
            const Vector3 at(static_cast<float>(pl.x) * scale, static_cast<float>(pl.y) * scale + c.y * propScale,
                             static_cast<float>(pl.z) * scale);
            detail::mesh::ChunkList::SphereTest sc;
            r.sphereRect(at, radius, sc);
            culled += !sc.visible;
            prints[i] = r.footprintOf(sc);
            seen += prints[i].band0 <= prints[i].band1;
        }
        r.planSeen_[part] = seen;
        r.planCulled_[part] = culled;
    }

    void Renderer::drawPlacementsOnSide(int s)
    {
        const PlacementSet &set = *placementSet_;
        MeshInstance *inst = placementInst_[s];
        detail::mesh::RenderSide &side = sides_[s];
        const uint32_t start = cpuCycles();
        const Footprint *prints = placementPrints_ >= 0 ? propPrints_.data() + placementPrints_ : nullptr;
        const float scale = set.unitScale;
        const float yawToRad = kTwoPi * (1.0f / 256.0f);

        for (uint32_t i = 0; i < set.placementCount; ++i)
        {
            if (prints && !touches(prints[i], side))
                continue;
            const Placement &pl = set.placements[i];
            if (!(pl.flags & kPlacementVisible) || pl.propIndex >= set.propCount)
                continue;
            Mesh *mesh = set.props[pl.propIndex];
            if (!mesh)
                continue;

            const float propScale = scaleOf(set, *mesh);
            inst->setMesh(mesh);
            inst->setPosition(Vector3(static_cast<float>(pl.x) * scale, static_cast<float>(pl.y) * scale,
                                      static_cast<float>(pl.z) * scale));
            inst->setRotation(fromAxisAngle(Vector3(0.0f, 1.0f, 0.0f), static_cast<float>(pl.yaw) * yawToRad));
            inst->setScale(Vector3(propScale, propScale, propScale));
            inst->setColor(pl.color);

            if (prepareInstanceDraw(inst))
                drawChunksOnSide(inst, side);
        }
        side.busyCycles += cpuCycles() - start;
    }

    void Renderer::placementPart(void *self, int part)
    {
        static_cast<Renderer *>(self)->drawPlacementsOnSide(part);
    }

    bool Renderer::fillTriangle(const Vector3 &a, const Vector3 &b, const Vector3 &c, Color color)
    {
        return Rasterizer::fillTriangle(a, b, c, static_cast<float>(g_bandOffsetY), color.rgb565, frameBuffer_.getBuffer(), &zBuffer_,
                                        frameBuffer_.getConfig());
    }

    Rasterizer::TexBrush Renderer::texBrush(const Texture &texture)
    {
        return Rasterizer::TexBrush(*psramCopy(&texture), frameBuffer_.getBuffer(), &zBuffer_, frameBuffer_.getConfig(), static_cast<float>(g_bandOffsetY));
    }

    void Renderer::drawTriangle3D(const Vector3 &v0, const Vector3 &v1, const Vector3 &v2, Color color)
    {
        using namespace detail::mesh;

        const ScreenProjector &proj = projector_;
        const float nearD = camera_.zNear;
        const auto depth = [&proj](const Vector3 &v) { return proj.wx * v.x + proj.wy * v.y + proj.wz * v.z + proj.wtx; };
        const float d0 = depth(v0), d1 = depth(v1), d2 = depth(v2);
        if (d0 < nearD && d1 < nearD && d2 < nearD)
            return;

        const BandRect band{g_bandOffsetY, static_cast<int16_t>(g_bandOffsetY + g_bandHeight), static_cast<float>(g_bandOffsetY)};
        const bool front = d0 >= nearD && d1 >= nearD && d2 >= nearD;
        if (front)
        {
            const auto row = [&proj](const Vector3 &v, float d) {
                return (proj.bx * v.x + proj.by * v.y + proj.bz * v.z + proj.bty) * fastReciprocal(d) + proj.centerY;
            };
            const float y0 = row(v0, d0), y1 = row(v1, d1), y2 = row(v2, d2);
            if (maxf(maxf(y0, y1), y2) < static_cast<float>(band.top) - 1.0f ||
                minf(minf(y0, y1), y2) >= static_cast<float>(band.bottom) + 1.0f)
                return;
        }

        float baseR, baseG, baseB;
        color.toFloat(baseR, baseG, baseB);
        const DisplayConfig &config = frameBuffer_.getConfig();
        uint16_t *frame = frameBuffer_.getBuffer();
        const float width = static_cast<float>(viewport_.width);
        const auto fill = [&](const Vector3 &a, const Vector3 &b, const Vector3 &c,
                              const Vector3 &pa, const Vector3 &pb, const Vector3 &pc) -> bool {
            float lr, lg, lb;
            ::pip3D::detail::shading::lightFace(a, b, c, lights_.data(), getLightCount(),
                                                baseR, baseG, baseB, lr, lg, lb);
            return Rasterizer::fillTriangle(pa, pb, pc, band.topF, rgbF(lr, lg, lb).rgb565, frame,
                                            &zBuffer_, config);
        };

        const Vector3 p0 = proj.project(v0);
        const Vector3 p1 = proj.project(v1);
        const Vector3 p2 = proj.project(v2);
        if (front)
        {
            if (!bboxCull(p0, p1, p2, band, 0.0f, width))
                fill(v0, v1, v2, p0, p1, p2);
            return;
        }

        const ClipFlat in[3] = {{v0, d0}, {v1, d1}, {v2, d2}};
        const Vector3 inProj[3] = {p0, p1, p2};
        clipDrawNearFan<ClipFlat>(in, inProj, nearD, 0.0f, width, band, projector_,
                                  [&](const Vector3 *pts, const ClipFlat *q, int a, int b, int c) -> bool { return fill(q[a].pos, q[b].pos, q[c].pos, pts[a], pts[b], pts[c]); });
    }
}
