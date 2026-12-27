
#include "Core/Display.hpp"
#include "Core/Jobs.hpp"
#include "Core/Platform.hpp"
#include "Rendering/Effects/Post/Aberration.hpp"
#include "Rendering/Effects/Post/Bloom/Bloom.hpp"
#include "Rendering/Effects/Post/ColorGrade.hpp"
#include "Rendering/Effects/Post/Vignette.hpp"
#include "Rendering/Renderer.hpp"
#include "Rendering/Simd/Effects/MLAA.hpp"

namespace pip3D
{
    namespace
    {
        constexpr int kWidth = SURFACE_WIDTH;
        constexpr int kBlocks = kWidth / 8;
        constexpr int kRows = SCREEN_BAND_HEIGHT;

        static_assert(kRows >= 2, "the two cores each take some rows of a band");

        struct PostJob
        {
            uint16_t *band;
            int bandTop;
            const detail::ShiftRun *runs;
            uint32_t runCount;
            const detail::GradeTable *grade;
            uint32_t gain;
            detail::VignetteJob vig;
            const Weather *weather;
            const uint16_t *z;
            const detail::BloomJob *bloom;
        };

        void postPart(void *user, int part)
        {
            const PostJob &j = *static_cast<const PostJob *>(user);
            if (j.weather)
                detail::weatherRows(*j.weather, j.band, j.bandTop, j.z, part);

            for (int chunk = part; chunk < kRows / detail::kPostChunkRows; chunk += 2)
            {
                const int from = chunk * detail::kPostChunkRows;
                const int to = from + detail::kPostChunkRows;
                if (j.bloom)
                    detail::bloomChunk(*j.bloom, j.band, chunk, j.bandTop);
                if (j.runs)
                    detail::aberrationRows(j.band, from, to, j.runs, j.runCount);
                if (j.grade)
                    for (int y = from; y < to; ++y)
                        detail::gradeBlocks(j.band + static_cast<size_t>(y) * kWidth, kBlocks, *j.grade, j.bandTop + y);
                else if (j.gain)
                    for (int y = from; y < to; ++y)
                        detail::gainBlocks(j.band + static_cast<size_t>(y) * kWidth, kBlocks, j.gain, j.bandTop + y);
                if (j.vig.params.strength)
                    for (int y = from; y < to; ++y)
                        detail::vignetteRow(j.band + static_cast<size_t>(y) * kWidth, j.bandTop + y, j.vig);
            }
        }
    }

    void Renderer::applyAntialias()
    {
        if (!detail::g_aaBand)
            return;
        detail::g_aaBand(*antialias_.mem_, frameBuffer_.getBuffer(), antialias_.level_, g_bandOffsetY, zBuffer_.data());
    }

    void Renderer::applyPost()
    {
        if (antialias_.isEnabled())
            applyAntialias();
        if (lensFlare_.isEnabled())
            drawLensFlare();
        const detail::BloomJob *glowJob = nullptr;
        if (bloom_.active() || glow_.active())
            glowJob = bloom_.begin(*this, frameBuffer_.getBuffer(), g_bandOffsetY, glow_.active() ? &glow_ : nullptr);
        else
        {
            bloom_.release();
            glow_.release();
        }

        uint32_t gain = 256;
        if (exposure_.isEnabled())
        {
            if (exposure_.frame_ != g_frameStamp)
                exposure_.beginFrame();
            exposure_.measure(frameBuffer_.getBuffer(), g_bandOffsetY / SCREEN_BAND_HEIGHT);
            gain = exposure_.gain();
        }
        if (weather_.flashLevel() > 0.01f)
        {
            const uint32_t lit = (gain * (256u + static_cast<uint32_t>(weather_.flashLevel() * 230.0f))) >> 8;
            gain = lit > 900u ? 900u : lit;
        }

        const bool shifted = aberration_.active();
        const bool graded = colorGrade_.active();
        const bool vignetted = vignette_.active();
        const bool weathered = weather_.active();
        if (!shifted && !graded && !vignetted && !weathered && !glowJob && gain == 256)
            return;

        PostJob job = {};
        job.band = frameBuffer_.getBuffer();
        job.bandTop = g_bandOffsetY;
        job.bloom = glowJob;
        if (weathered)
        {
            job.weather = &weather_;
            job.z = zBuffer_.data();
        }

        if (shifted)
        {
            job.runs = aberration_.runs_;
            job.runCount = aberration_.runCount_;
        }
        if (graded)
            job.grade = &colorGrade_.table(gain);
        else if (gain != 256)
            job.gain = gain;
        if (vignetted)
            vignette_.prepare(job.vig);

        detail::JobSystem::runTwo(&postPart, &job);
    }
}
