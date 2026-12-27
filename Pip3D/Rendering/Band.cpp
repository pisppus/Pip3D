#include <Display.hpp>

#include "Rendering/Renderer.hpp"
#include "Rendering/Mesh/Lit/Cache.hpp"

#if PIP3D_SIMD && (defined(CONFIG_PIPCORE_DISPLAY_ST7789) || defined(CONFIG_PIPCORE_DISPLAY_ST7796))
[[maybe_unused]] static constexpr bool kSelfSwap = PIPCORE_DISPLAY_SWAP;
#else
[[maybe_unused]] static constexpr bool kSelfSwap = false;
#endif

namespace pip3D
{
    namespace
    {
        void darkBand(uint16_t *__restrict__ px, uint32_t count, const DarkFix &f) noexcept
        {
            if (f.mask == 0xFFFFu)
                return;
#if PIP3D_SIMD
            Simd::darkFix(px, count >> 4, f.mask, f.key, f.target);
            px += count & ~15u;
            count &= 15u;
#endif
            for (uint32_t i = 0; i < count; ++i)
                px[i] = darkFix(px[i], f);
        }

        [[maybe_unused]] void presentBand(uint16_t *__restrict__ px, uint32_t count, const DarkFix &f) noexcept
        {
#if PIP3D_SIMD
            Simd::darkSwap(px, count >> 4, f.mask, f.key, f.target);
            px += count & ~15u;
            count &= 15u;
#endif
            for (uint32_t i = 0; i < count; ++i)
            {
                const uint16_t c = darkFix(px[i], f);
                px[i] = static_cast<uint16_t>((c << 8) | (c >> 8));
            }
        }

        constexpr uint32_t kBandPixels = static_cast<uint32_t>(SURFACE_WIDTH) * SCREEN_BAND_HEIGHT;
    }

    void Renderer::beginFrameBand(int bandIndex, bool reuseQueuedDraws)
    {
        if (!isInitialized())
            return;
        bandIndex = clamp(bandIndex, 0, BAND_COUNT - 1);
        const unsigned rank = bandOrder_.rankOf(bandIndex);
        if (rank == 0)
            lendBandBuffers();
#if !PIP3D_TARGET_PC
        const int slot = frameBuffer_.getActiveSlot();
        if (detail::JobSystem::isEnabled() && flushDone_[slot].valid() && !flushDone_[slot].tryTake())
        {
            const uint32_t t0 = static_cast<uint32_t>(getSystemMicros());
            flushDone_[slot].take();
            waitUs_ += static_cast<uint32_t>(getSystemMicros()) - t0;
        }
#endif
        bandStartUs_ = static_cast<uint32_t>(getSystemMicros());
        hudDone_ = false;

        if (rank == 0)
        {
            prepareFrameState(true);
        }
        for (int s = 0; s < detail::mesh::kRenderSides; ++s)
            sides_[s].pool.advance(rank);

        if (rank == 0)
            hud_.begin();
        if (rank == 0 || !reuseQueuedDraws || !reuseQueue_)
        {
            clearShadowQueue();
            opaqueQueue_.clear();
            queuePlanned_ = false;
            sourceCount_ = 0;
            queuedSetCount_ = 0;
        }
        if (rank == 0)
            reuseQueue_ = reuseQueuedDraws;

        g_bandOffsetY = static_cast<int16_t>(bandIndex * BAND_HEIGHT);
        g_bandHeight = BAND_HEIGHT;
        zBuffer_.clear();
        backgroundPending_ = true;

        if (rank == 0 && g_frameBeginHook)
            g_frameBeginHook();
    }

    void Renderer::endFrameBand(int bandIndex)
    {
        if (!isInitialized())
            return;
        bandIndex = clamp(bandIndex, 0, BAND_COUNT - 1);

        zKnee_.sample(zBuffer_.data());
        clearPendingBandBackground();
        if (sky_.enabled_)
            countSkyRows();
        water_.finishBand(*this, frameBuffer_.getBuffer(), g_bandOffsetY);
        flushHud();
        uint16_t *pixels = frameBuffer_.getBuffer();
        if (bandHook_)
        {
            darkBand(pixels, kBandPixels, darkFix_);
            bandHook_(bandIndex, pixels);
        }
        const int16_t bandY = static_cast<int16_t>(bandIndex * BAND_HEIGHT);
        const int16_t visW = static_cast<int16_t>(SCREEN_WIDTH);
        const int16_t visH = static_cast<int16_t>(BAND_HEIGHT < SCREEN_HEIGHT - bandY ? BAND_HEIGHT : SCREEN_HEIGHT - bandY);

#if !PIP3D_TARGET_PC
        if (detail::JobSystem::isEnabled())
        {
            const int slot = frameBuffer_.getActiveSlot();
            FlushJob &job = flushJobs_[slot];
            job.display = display_;
            job.pixels = pixels;
            job.x = 0;
            job.y = bandY;
            job.w = visW;
            job.h = visH;
            job.stride = SURFACE_WIDTH;
            job.count = kBandPixels;
            job.darkFix = darkFix_;
            job.done = &flushDone_[slot];
            if (!detail::JobSystem::submit(&Renderer::flushJob, &job))
            {
                flushJob(&job);
                if (flushDone_[slot].valid())
                    flushDone_[slot].give();
            }
            frameBuffer_.swapStagingSlot();
        }
        else if (kSelfSwap && display_)
        {
            presentBand(pixels, kBandPixels, darkFix_);
            display_->writeRect565(0, bandY, visW, visH, pixels, SURFACE_WIDTH);
            frameBuffer_.swapStagingSlot();
        }
        else
#endif
        {
            darkBand(pixels, kBandPixels, darkFix_);
            frameBuffer_.endFrameRegion(0, bandY, visW, visH);
        }

        bandOrder_.observeBand(bandIndex, static_cast<uint32_t>(getSystemMicros()) - bandStartUs_);
        if (bandOrder_.rankOf(bandIndex) != BAND_COUNT - 1)
            return;
#if !PIP3D_TARGET_PC
        uint32_t flushUs = 0;
        for (int s = 0; s < frameBuffer_.slots(); ++s)
            flushUs = flushJobs_[s].elapsedUs > flushUs ? flushJobs_[s].elapsedUs : flushUs;
        if (flushUs)
            bandOrder_.observeFlush(flushUs);
#endif
        bandOrder_.endFrame();
        trisLast_ = stats_.triangles;
        balanceSides();
        reuseQueue_ = false;
        perf_.endFrame();
    }

    void Renderer::flushJob(void *data)
    {
#if !PIP3D_TARGET_PC
        FlushJob &job = *static_cast<FlushJob *>(data);
        if (!job.pixels || !job.display)
            return;
        const uint32_t startUs = static_cast<uint32_t>(getSystemMicros());
        if (kSelfSwap)
            presentBand(job.pixels, job.count, job.darkFix);
        else
            darkBand(job.pixels, job.count, job.darkFix);
        job.display->writeRect565(job.x, job.y, job.w, job.h, job.pixels, job.stride);
        job.display->waitDMA();
        job.elapsedUs = static_cast<uint32_t>(getSystemMicros()) - startUs;
        if (job.done)
            job.done->give();
#else
        (void)data;
#endif
    }

    void Renderer::clearPendingBandBackground(bool geometryDone)
    {
        if (geometryDone)
            finishSky();
        if (!backgroundPending_)
            return;
        backgroundPending_ = false;
        frameBuffer_.clear();
    }

    void Renderer::lendBandBuffers()
    {
        if constexpr (BAND_BUFFERS > FrameBuffer::kFixedSlots)
        {
            constexpr uint16_t kCalm = 120, kCalmMax = 3840, kProbe = 30, kRest = 300, kRecheck = 120, kRecheckMax = 7680;
            constexpr size_t kMargin = 16 * 1024, kGrowRoom = 24 * 1024;
            constexpr uint16_t kGrowRetry = 240;
            const bool squeezed = memSqueezed;
            memSqueezed = false;
            const uint32_t frameUs = perf_.getFrameTime();
            if (sinceBack_ < 0xFFFFu)
                ++sinceBack_;
            const auto drain = [this]() {
#if !PIP3D_TARGET_PC
                for (int s = 0; s < frameBuffer_.slots(); ++s)
                    if (flushDone_[s].valid())
                    {
                        flushDone_[s].take();
                        flushDone_[s].give();
                    }
#endif
            };
            const auto giveBack = [&]() {
                if (memLentPieces() != 0)
                {
                    detail::mesh::LightCache::dropLent();
                    if (memLentPieces() != 0)
                        return false;
                }
                drain();
                frameBuffer_.giveSpare(static_cast<uint16_t *>(memUnlend()));
                sinceBack_ = 0;
                return true;
            };
            if (!memLent())
            {
                if (frameBuffer_.slots() < BAND_BUFFERS && frameBuffer_.slots() < mostBuffers_ && growWait_-- == 0)
                {
                    growWait_ = kGrowRetry;
                    if (memFreeInternal() >= FrameBuffer::kSlotBytes + kGrowRoom && memLargestInternal() >= FrameBuffer::kSlotBytes)
                    {
                        drain();
                        frameBuffer_.grow();
                    }
                }
                if (restFrames_)
                {
                    --restFrames_;
                    probeFrames_ = 0;
                    return;
                }
                if (!probeFrames_)
                {
                    if (!squeezed || frameBuffer_.slots() <= FrameBuffer::kFixedSlots)
                        return;
                    if (bandOrder_.slotGain(bandReorder_, frameBuffer_.slots()) < 0.95f)
                    {
                        probeFrames_ = 1;
                        probeUs_ = 0;
                    }
                    else
                        trialFrames_ = kProbe + 1;
                }
                if (probeFrames_)
                {
                    if (probeFrames_++ > 1)
                        probeUs_ += frameUs;
                    if (probeFrames_ <= kProbe + 1)
                        return;
                    probeFrames_ = 0;
                    trialFrames_ = 0;
                    trialUs_ = 0;
                }
                drain();
                memLend(frameBuffer_.takeSpare(), FrameBuffer::kSlotBytes);
                calmFrames_ = 0;
                lentFrames_ = 0;
                calmNeeded_ = sinceBack_ < 4 * kCalm ? (calmNeeded_ < kCalmMax / 2 ? calmNeeded_ * 2 : kCalmMax) : kCalm;
                return;
            }
            if (trialFrames_ <= kProbe)
            {
                if (trialFrames_++ > 0)
                    trialUs_ += frameUs;
                if (trialFrames_ <= kProbe)
                    return;
                if (static_cast<uint64_t>(trialUs_) * 100u > static_cast<uint64_t>(probeUs_) * 102u && giveBack())
                {
                    restFrames_ = kRest;
                    recheck_ = kRecheck;
                }
                probeUs_ = 0;
                lentFrames_ = 0;
                return;
            }
            if (++lentFrames_ >= recheck_)
            {
                lentFrames_ = 0;
                if (bandOrder_.slotGain(bandReorder_, frameBuffer_.slots() + 1) < 0.95f && giveBack())
                {
                    recheck_ = recheck_ < kRecheckMax / 2 ? recheck_ * 2 : kRecheckMax;
                    probeFrames_ = 1;
                    probeUs_ = 0;
                    restFrames_ = 0;
                    return;
                }
            }
            if (squeezed || ++calmFrames_ < (memLentPieces() ? calmNeeded_ : kProbe))
            {
                calmFrames_ = squeezed ? 0 : calmFrames_;
                return;
            }
            calmFrames_ = 0;
            if (memLentPieces() != 0 && memFreeInternal() < memLentBytes() + kMargin)
                return;
            giveBack();
        }
    }

    void Renderer::balanceSides()
    {
        const uint32_t work = sideBusy_[0] + sideBusy_[1] + windowBusy_[0] + windowBusy_[1];
        const uint32_t mhz = cpuMHz();
        const uint32_t kToOneCore = 3000u * mhz;
        const uint32_t kToTwoCores = 4000u * mhz;

        constexpr int16_t kMargin = SCREEN_WIDTH / 4 < 96 ? SCREEN_WIDTH / 4 : 96;
        const uint32_t windows = windowBusy_[0] + windowBusy_[1];
        if (windowDual_)
        {
            windowSplit_ = windowBalance_.update(windowSplit_, windowBusy_[0], windowBusy_[1], 1500u * mhz, kMargin,
                                                 static_cast<int16_t>(SCREEN_WIDTH - kMargin));
            windowDual_ = windows >= 300u * mhz;
        }
        else
            windowDual_ = windows > 600u * mhz;
        if (dual_)
        {
            splitX_ = sideBalance_.update(splitX_, sideBusy_[0], sideBusy_[1], 3000u * mhz, kMargin,
                                          static_cast<int16_t>(SCREEN_WIDTH - kMargin));
            if (work < kToOneCore)
                dual_ = false;
        }
        else if (work > kToTwoCores)
        {
            dual_ = true;
        }
        updateCoreLoad();
        waitUs_ = 0;
        sideBusy_[0] = sideBusy_[1] = 0;
        windowBusy_[0] = windowBusy_[1] = 0;
    }

    void Renderer::updateCoreLoad()
    {
        uint32_t load[2] = {0, 0};
        if constexpr (detail::os::kHasLoadStats)
        {
            static uint64_t lastIdle[2] = {};
            static uint64_t lastTime = 0;
            const uint64_t now = detail::os::runTime();
            const uint64_t span = now - lastTime;
            for (int i = 0; i < 2; ++i)
            {
                const uint64_t idle = detail::os::idleTime(i);
                if (lastTime && span)
                {
                    const uint32_t idlePct = static_cast<uint32_t>((idle - lastIdle[i]) * 100u / span);
                    load[i] = idlePct >= 100u ? 0u : 100u - idlePct;
                }
                lastIdle[i] = idle;
            }
            lastTime = now;
            detail::JobSystem::takeSpinCycles();
        }
        else
        {
            const uint32_t frameUs = perf_.getFrameTime();
            if (frameUs)
            {
                const uint32_t mhz = cpuMHz();
                const uint32_t waitUs = waitUs_ + detail::JobSystem::takeSpinCycles() / mhz;
                load[0] = (frameUs > waitUs ? frameUs - waitUs : 0u) * 100u / frameUs;
                load[1] = (sideBusy_[1] + windowBusy_[1]) / mhz * 100u / frameUs;
            }
        }
        for (int i = 0; i < 2; ++i)
            coreLoad_[i] = static_cast<uint8_t>((coreLoad_[i] * 3u + (load[i] > 100u ? 100u : load[i]) + 2u) >> 2);
    }

    bool Renderer::surfaceAt(int x, int y, Vector3 &point, Vector3 &normal) const
    {
        const int top = g_bandOffsetY, rows = g_bandHeight < SCREEN_HEIGHT - top ? g_bandHeight : SCREEN_HEIGHT - top;
        if (x < 0 || x >= SCREEN_WIDTH || y < top || y >= top + rows)
            return false;
        float sn, cs;
        fastSinCos(camera_.fovY * 0.5f * kDegToRad, sn, cs);
        const float perPixel = 2.0f * sn / (cs * static_cast<float>(viewport_.height));
        const float cx = static_cast<float>(viewport_.x) + 0.5f * static_cast<float>(viewport_.width);
        const float cy = static_cast<float>(viewport_.y) + 0.5f * static_cast<float>(viewport_.height);
        const Vector3 forward = camera_.forward(), right = camera_.right(), up = right.cross(forward);
        const auto at = [&](int px, int py, Vector3 &out) {
            if (px < 0 || px >= SCREEN_WIDTH || py < top || py >= top + rows)
                return 0.0f;
            const float w = zBuffer_.distanceAt(px, py - top);
            const float u = (static_cast<float>(px) + 0.5f - cx) * perPixel, v = (cy - static_cast<float>(py) - 0.5f) * perPixel;
            out = camera_.eye + (forward + right * u + up * v) * w;
            return w;
        };
        const float here = at(x, y, point);
        if (here <= 0.0f)
            return false;

        Vector3 along[2];
        for (int axis = 0; axis < 2; ++axis)
        {
            constexpr int kReach = 4;
            float best = 1e9f;
            for (const int d : {-kReach, kReach})
            {
                Vector3 p;
                const float w = at(axis ? x : x + d, axis ? y + d : y, p);
                if (w > 0.0f && absf(w - here) < best)
                {
                    best = absf(w - here);
                    along[axis] = p - point;
                }
            }
            if (best > 1e8f)
                return false;
        }
        normal = along[0].cross(along[1]);
        const float l = normal.lengthSquared();
        if (!(l > 1e-16f))
            return false;
        normal *= fastInvSqrt(l) * (normal.dot(camera_.eye - point) < 0.0f ? -1.0f : 1.0f);
        return true;
    }
}
