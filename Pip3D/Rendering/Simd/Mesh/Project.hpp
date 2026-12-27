#pragma once

#define PIP3D_PK_KX0 0
#define PIP3D_PK_KY0 4
#define PIP3D_PK_KW0 8
#define PIP3D_PK_KX1 12
#define PIP3D_PK_KY1 16
#define PIP3D_PK_KW1 20
#define PIP3D_PK_KX2 24
#define PIP3D_PK_KY2 28
#define PIP3D_PK_KW2 32
#define PIP3D_PK_KXT 36
#define PIP3D_PK_KYT 40
#define PIP3D_PK_KWT 44
#define PIP3D_PK_NEARM1 48
#define PIP3D_PK_LEFT 52
#define PIP3D_PK_RIGHTM1 56
#define PIP3D_PK_HEIGHTM1 60
#define PIP3D_PK_BANDMUL 64

#define PIP3D_CJ_FACES 0
#define PIP3D_CJ_STRIDE 4
#define PIP3D_CJ_COUNT 8
#define PIP3D_CJ_CODE 12
#define PIP3D_CJ_SCR 16
#define PIP3D_CJ_MASK 20
#define PIP3D_CJ_CULL 24
#define PIP3D_CJ_CULLED 28
#define PIP3D_CJ_REACH 32
#define PIP3D_CJ_CLIP 36

#ifndef __ASSEMBLER__

#include <cstddef>
#include <cstdint>

#include "Core/Platform.hpp"

namespace pip3D::Simd
{
    struct ProjectK
    {
        float kx0, ky0, kw0;
        float kx1, ky1, kw1;
        float kx2, ky2, kw2;
        float kxt, kyt, kwt;
        uint32_t nearM1;
        int32_t left;
        int32_t rightM1;
        int32_t heightM1;
        uint32_t bandMul;
    };
    static_assert(offsetof(ProjectK, kx0) == PIP3D_PK_KX0 && offsetof(ProjectK, ky0) == PIP3D_PK_KY0);
    static_assert(offsetof(ProjectK, kw0) == PIP3D_PK_KW0 && offsetof(ProjectK, kx1) == PIP3D_PK_KX1);
    static_assert(offsetof(ProjectK, ky1) == PIP3D_PK_KY1 && offsetof(ProjectK, kw1) == PIP3D_PK_KW1);
    static_assert(offsetof(ProjectK, kx2) == PIP3D_PK_KX2 && offsetof(ProjectK, ky2) == PIP3D_PK_KY2);
    static_assert(offsetof(ProjectK, kw2) == PIP3D_PK_KW2 && offsetof(ProjectK, kxt) == PIP3D_PK_KXT);
    static_assert(offsetof(ProjectK, kyt) == PIP3D_PK_KYT && offsetof(ProjectK, kwt) == PIP3D_PK_KWT);
    static_assert(offsetof(ProjectK, nearM1) == PIP3D_PK_NEARM1 && offsetof(ProjectK, left) == PIP3D_PK_LEFT);
    static_assert(offsetof(ProjectK, rightM1) == PIP3D_PK_RIGHTM1 && offsetof(ProjectK, heightM1) == PIP3D_PK_HEIGHTM1);
    static_assert(offsetof(ProjectK, bandMul) == PIP3D_PK_BANDMUL);

    struct ClassifyJob
    {
        const uint8_t *faces;
        uint32_t stride;
        uint32_t count;
        const uint16_t *code;
        const float *scr;
        uint16_t *mask;
        uint32_t cull;
        uint32_t culled;
        uint32_t reach;
        uint32_t clip;
    };
    inline constexpr uint16_t kClassifyClip = 0xFFFFu;
    static_assert(sizeof(void *) != 4 || (offsetof(ClassifyJob, faces) == PIP3D_CJ_FACES && offsetof(ClassifyJob, stride) == PIP3D_CJ_STRIDE &&
                                          offsetof(ClassifyJob, count) == PIP3D_CJ_COUNT && offsetof(ClassifyJob, code) == PIP3D_CJ_CODE &&
                                          offsetof(ClassifyJob, scr) == PIP3D_CJ_SCR && offsetof(ClassifyJob, mask) == PIP3D_CJ_MASK &&
                                          offsetof(ClassifyJob, cull) == PIP3D_CJ_CULL && offsetof(ClassifyJob, culled) == PIP3D_CJ_CULLED &&
                                          offsetof(ClassifyJob, reach) == PIP3D_CJ_REACH && offsetof(ClassifyJob, clip) == PIP3D_CJ_CLIP));
}

#if PIP3D_SIMD

extern "C"
{
    void pip3d_project_u8(const pip3D::Simd::ProjectK *k, const uint8_t *rec, uint32_t count, float *out,
                          uint16_t *code);
    void pip3d_project_u16(const pip3D::Simd::ProjectK *k, const uint16_t *rec, uint32_t count, float *out,
                           uint16_t *code);
    void pip3d_classify(pip3D::Simd::ClassifyJob *job);
}

namespace pip3D::Simd
{
    PIP3D_FORCE_INLINE void project(const ProjectK &k, const uint8_t *rec, uint32_t count, float *out,
                                    uint16_t *code) noexcept
    {
        pip3d_project_u8(&k, rec, count, out, code);
    }

    PIP3D_FORCE_INLINE void project(const ProjectK &k, const uint16_t *rec, uint32_t count, float *out,
                                    uint16_t *code) noexcept
    {
        pip3d_project_u16(&k, rec, count, out, code);
    }

    PIP3D_FORCE_INLINE void classify(ClassifyJob &job) noexcept
    {
        pip3d_classify(&job);
    }
}

#endif

#endif
