#pragma once

#define PIP3D_LJ_REC 0
#define PIP3D_LJ_STRIDE 4
#define PIP3D_LJ_POS 8
#define PIP3D_LJ_POSREC 12
#define PIP3D_LJ_COUNT 16
#define PIP3D_LJ_OUT 20
#define PIP3D_LJ_ENV 24
#define PIP3D_LJ_NM 28
#define PIP3D_LJ_MINLEN 32
#define PIP3D_LJ_BASE 36
#define PIP3D_LJ_HEMIEPS 48
#define PIP3D_LJ_DIFFEPS 52
#define PIP3D_LJ_LUM 56
#define PIP3D_LJ_SCALE 68
#define PIP3D_LJ_OCT 80

#define PIP3D_SV_ATTR 0
#define PIP3D_SV_STRIDE 4
#define PIP3D_SV_POS 8
#define PIP3D_SV_POSREC 12
#define PIP3D_SV_PAIRS 16
#define PIP3D_SV_COUNT 20
#define PIP3D_SV_OUT 24
#define PIP3D_SV_NM 28
#define PIP3D_SV_XF 32
#define PIP3D_SV_SPEC 36
#define PIP3D_SV_LIGHTS 40
#define PIP3D_SV_LIGHTCOUNT 44
#define PIP3D_SV_CAM 48
#define PIP3D_SV_BASE 60
#define PIP3D_SV_HEMISCALE 72
#define PIP3D_SV_HEMIBASE 76
#define PIP3D_SV_AMBIENT 80
#define PIP3D_SV_WRAP 84
#define PIP3D_SV_DIFFSCALE 88
#define PIP3D_SV_INVHEMI 92
#define PIP3D_SV_INVDIFF 96
#define PIP3D_SV_HEMIEPS 100
#define PIP3D_SV_DIFFEPS 104
#define PIP3D_SV_EXPOSURE 108
#define PIP3D_SV_KNEE 112
#define PIP3D_SV_SAT 116
#define PIP3D_SV_RIM 120
#define PIP3D_SV_LUM 124
#define PIP3D_SV_OCT 136
#define PIP3D_SV_RAMP 140
#define PIP3D_SV_THREE 144
#define PIP3D_SV_HALFMIN 148
#define PIP3D_SV_TINY 152
#define PIP3D_SV_NORMMIN 156
#define PIP3D_SV_TABLEMAX 160
#define PIP3D_SV_SCALE 164

#define PIP3D_EJ_ATTR 0
#define PIP3D_EJ_STRIDE 4
#define PIP3D_EJ_POS 8
#define PIP3D_EJ_POSREC 12
#define PIP3D_EJ_PAIRS 16
#define PIP3D_EJ_COUNT 20
#define PIP3D_EJ_OUT 24
#define PIP3D_EJ_NM 28
#define PIP3D_EJ_XF 32
#define PIP3D_EJ_BOX 36
#define PIP3D_EJ_DATA 40
#define PIP3D_EJ_SHIFT 44
#define PIP3D_EJ_LAST 48
#define PIP3D_EJ_CAM 52
#define PIP3D_EJ_MUL 64
#define PIP3D_EJ_OCT 76
#define PIP3D_EJ_NORMMIN 80
#define PIP3D_EJ_EPS 84
#define PIP3D_EJ_BIG 88
#define PIP3D_EJ_BIG29 92
#define PIP3D_EJ_TINY 96
#define PIP3D_EJ_SIZE 100
#define PIP3D_EJ_FIVE 104
#define PIP3D_EJ_SIX 108
#define PIP3D_EJ_WHITE 112

#define PIP3D_SL_SIZE 40

#define PIP3D_LE_COUNT 0
#define PIP3D_LE_HEMISCALE 4
#define PIP3D_LE_HEMIBASE 8
#define PIP3D_LE_AMBIENT 12
#define PIP3D_LE_WRAP 16
#define PIP3D_LE_DIFFSCALE 20
#define PIP3D_LE_INVHEMI 24
#define PIP3D_LE_INVDIFF 28
#define PIP3D_LE_EXPOSURE 32
#define PIP3D_LE_KNEE 36
#define PIP3D_LE_SAT 40
#define PIP3D_LE_LX 44
#define PIP3D_LE_LY 60
#define PIP3D_LE_LZ 76
#define PIP3D_LE_WEIGHT 92
#define PIP3D_LE_LR 108
#define PIP3D_LE_LG 124
#define PIP3D_LE_LB 140

#ifndef __ASSEMBLER__

#include <cstddef>
#include <cstdint>

#include "Core/Platform.hpp"

#if PIP3D_SIMD

namespace pip3D::Simd
{
    struct LightJob
    {
        const uint8_t *rec;
        uint32_t stride;
        const uint8_t *pos;
        uint32_t posRec;
        uint32_t count;
        void *out;
        const void *env;
        const float *nm;
        float minLenSq;
        float base[3];
        float hemiEps, diffEps;
        float lum[3];
        float scale[3];
        float oct;
    };
}

namespace pip3D::Simd
{
    struct ShadeLight
    {
        float x, y, z;
        float weight;
        float r, g, b;
        float rangeSq, invRangeSq;
        uint32_t kind;
    };

    struct ShadeJob
    {
        const uint8_t *attr;
        uint32_t attrStride;
        const uint8_t *pos;
        uint32_t posRec;
        const uint16_t *pairs;
        uint32_t count;
        uint32_t *out;
        const float *nm;
        const float *xf;
        const float *spec;
        const ShadeLight *lights;
        uint32_t lightCount;
        float cam[3];
        float base[3];
        float hemiScale, hemiBase, ambient, wrap, diffScale, invHemiEps, invDiffEps, hemiEps, diffEps;
        float exposure, knee, sat, rim;
        float lum[3];
        float oct, ramp, three, halfMin, tiny, normMin, tableMax, scale;
    };

    struct EnvJob
    {
        const uint8_t *attr;
        uint32_t attrStride;
        const uint8_t *pos;
        uint32_t posRec;
        const uint16_t *pairs;
        uint32_t count;
        uint16_t *out;
        const float *nm;
        const float *xf;
        const float *box;
        const uint16_t *data;
        uint32_t shift, last;
        float cam[3];
        float mul[3];
        float oct, normMin, eps, big, big29, tiny, size, five, six;
        uint32_t white;
    };
}

extern "C"
{
    void pip3d_light_view(const pip3D::Simd::ShadeJob *job);
    void pip3d_env_view(const pip3D::Simd::EnvJob *job);
    void pip3d_light_faces8(const pip3D::Simd::LightJob *job);
    void pip3d_light_faces16(const pip3D::Simd::LightJob *job);
    void pip3d_light_normals(const pip3D::Simd::LightJob *job);
}

namespace pip3D::Simd
{
    static_assert(sizeof(void *) != 4 || (offsetof(LightJob, rec) == PIP3D_LJ_REC && offsetof(LightJob, stride) == PIP3D_LJ_STRIDE &&
                                          offsetof(LightJob, pos) == PIP3D_LJ_POS && offsetof(LightJob, posRec) == PIP3D_LJ_POSREC &&
                                          offsetof(LightJob, count) == PIP3D_LJ_COUNT && offsetof(LightJob, out) == PIP3D_LJ_OUT &&
                                          offsetof(LightJob, env) == PIP3D_LJ_ENV && offsetof(LightJob, nm) == PIP3D_LJ_NM &&
                                          offsetof(LightJob, minLenSq) == PIP3D_LJ_MINLEN && offsetof(LightJob, base) == PIP3D_LJ_BASE &&
                                          offsetof(LightJob, hemiEps) == PIP3D_LJ_HEMIEPS && offsetof(LightJob, diffEps) == PIP3D_LJ_DIFFEPS &&
                                          offsetof(LightJob, lum) == PIP3D_LJ_LUM && offsetof(LightJob, scale) == PIP3D_LJ_SCALE &&
                                          offsetof(LightJob, oct) == PIP3D_LJ_OCT));
    static_assert(sizeof(void *) != 4 || (offsetof(ShadeJob, attr) == PIP3D_SV_ATTR && offsetof(ShadeJob, attrStride) == PIP3D_SV_STRIDE &&
                                          offsetof(ShadeJob, pos) == PIP3D_SV_POS && offsetof(ShadeJob, posRec) == PIP3D_SV_POSREC &&
                                          offsetof(ShadeJob, pairs) == PIP3D_SV_PAIRS && offsetof(ShadeJob, count) == PIP3D_SV_COUNT &&
                                          offsetof(ShadeJob, out) == PIP3D_SV_OUT && offsetof(ShadeJob, nm) == PIP3D_SV_NM &&
                                          offsetof(ShadeJob, xf) == PIP3D_SV_XF && offsetof(ShadeJob, spec) == PIP3D_SV_SPEC &&
                                          offsetof(ShadeJob, lights) == PIP3D_SV_LIGHTS && offsetof(ShadeJob, lightCount) == PIP3D_SV_LIGHTCOUNT &&
                                          offsetof(ShadeJob, cam) == PIP3D_SV_CAM && offsetof(ShadeJob, base) == PIP3D_SV_BASE &&
                                          offsetof(ShadeJob, hemiScale) == PIP3D_SV_HEMISCALE && offsetof(ShadeJob, hemiBase) == PIP3D_SV_HEMIBASE &&
                                          offsetof(ShadeJob, ambient) == PIP3D_SV_AMBIENT && offsetof(ShadeJob, wrap) == PIP3D_SV_WRAP &&
                                          offsetof(ShadeJob, diffScale) == PIP3D_SV_DIFFSCALE && offsetof(ShadeJob, invHemiEps) == PIP3D_SV_INVHEMI &&
                                          offsetof(ShadeJob, invDiffEps) == PIP3D_SV_INVDIFF && offsetof(ShadeJob, hemiEps) == PIP3D_SV_HEMIEPS &&
                                          offsetof(ShadeJob, diffEps) == PIP3D_SV_DIFFEPS && offsetof(ShadeJob, exposure) == PIP3D_SV_EXPOSURE &&
                                          offsetof(ShadeJob, knee) == PIP3D_SV_KNEE && offsetof(ShadeJob, sat) == PIP3D_SV_SAT &&
                                          offsetof(ShadeJob, rim) == PIP3D_SV_RIM && offsetof(ShadeJob, lum) == PIP3D_SV_LUM &&
                                          offsetof(ShadeJob, oct) == PIP3D_SV_OCT && offsetof(ShadeJob, ramp) == PIP3D_SV_RAMP &&
                                          offsetof(ShadeJob, three) == PIP3D_SV_THREE && offsetof(ShadeJob, halfMin) == PIP3D_SV_HALFMIN &&
                                          offsetof(ShadeJob, tiny) == PIP3D_SV_TINY && offsetof(ShadeJob, normMin) == PIP3D_SV_NORMMIN &&
                                          offsetof(ShadeJob, tableMax) == PIP3D_SV_TABLEMAX && offsetof(ShadeJob, scale) == PIP3D_SV_SCALE));
    static_assert(sizeof(void *) != 4 || (offsetof(EnvJob, attr) == PIP3D_EJ_ATTR && offsetof(EnvJob, attrStride) == PIP3D_EJ_STRIDE &&
                                          offsetof(EnvJob, pos) == PIP3D_EJ_POS && offsetof(EnvJob, posRec) == PIP3D_EJ_POSREC &&
                                          offsetof(EnvJob, pairs) == PIP3D_EJ_PAIRS && offsetof(EnvJob, count) == PIP3D_EJ_COUNT &&
                                          offsetof(EnvJob, out) == PIP3D_EJ_OUT && offsetof(EnvJob, nm) == PIP3D_EJ_NM &&
                                          offsetof(EnvJob, xf) == PIP3D_EJ_XF && offsetof(EnvJob, box) == PIP3D_EJ_BOX &&
                                          offsetof(EnvJob, data) == PIP3D_EJ_DATA && offsetof(EnvJob, shift) == PIP3D_EJ_SHIFT &&
                                          offsetof(EnvJob, last) == PIP3D_EJ_LAST && offsetof(EnvJob, cam) == PIP3D_EJ_CAM &&
                                          offsetof(EnvJob, mul) == PIP3D_EJ_MUL && offsetof(EnvJob, oct) == PIP3D_EJ_OCT &&
                                          offsetof(EnvJob, normMin) == PIP3D_EJ_NORMMIN && offsetof(EnvJob, eps) == PIP3D_EJ_EPS &&
                                          offsetof(EnvJob, big) == PIP3D_EJ_BIG && offsetof(EnvJob, big29) == PIP3D_EJ_BIG29 &&
                                          offsetof(EnvJob, tiny) == PIP3D_EJ_TINY && offsetof(EnvJob, size) == PIP3D_EJ_SIZE &&
                                          offsetof(EnvJob, five) == PIP3D_EJ_FIVE && offsetof(EnvJob, six) == PIP3D_EJ_SIX &&
                                          offsetof(EnvJob, white) == PIP3D_EJ_WHITE));
    static_assert(sizeof(ShadeLight) == PIP3D_SL_SIZE);

    PIP3D_FORCE_INLINE void envView(const EnvJob &job) noexcept
    {
        pip3d_env_view(&job);
    }

    PIP3D_FORCE_INLINE void lightView(const ShadeJob &job) noexcept
    {
        pip3d_light_view(&job);
    }

    PIP3D_FORCE_INLINE void lightFaces(const LightJob &job) noexcept
    {
        if (job.posRec == 3)
            pip3d_light_faces8(&job);
        else
            pip3d_light_faces16(&job);
    }

    PIP3D_FORCE_INLINE void lightNormals(const LightJob &job) noexcept
    {
        pip3d_light_normals(&job);
    }
}

#endif

#endif
