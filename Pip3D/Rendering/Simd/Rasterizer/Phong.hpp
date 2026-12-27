#pragma once

#define PIP3D_PB_NX 0
#define PIP3D_PB_NY 16
#define PIP3D_PB_NZ 32
#define PIP3D_PB_DITH 48
#define PIP3D_PB_DEPTH 64
#define PIP3D_PB_ZP 80
#define PIP3D_PB_FP 112
#define PIP3D_PB_K 144
#define PIP3D_PB_IDX 160
#define PIP3D_PB_AMB 176
#define PIP3D_PB_DF 192
#define PIP3D_PB_IR 208
#define PIP3D_PB_IG 224
#define PIP3D_PB_IB 240
#define PIP3D_PB_TR 256
#define PIP3D_PB_TG 272
#define PIP3D_PB_TB 288
#define PIP3D_PB_OUT 304
#define PIP3D_PB_KC 320
#define PIP3D_PB_VK 324
#define PIP3D_PB_GK 328
#define PIP3D_PB_COUNT 332
#define PIP3D_PB_FKEEP 336
#define PIP3D_PB_FR 352
#define PIP3D_PB_FG 368
#define PIP3D_PB_FB 384
#define PIP3D_PB_FOG 400

#define PIP3D_PC_AMB 0
#define PIP3D_PC_DIFF 4
#define PIP3D_PC_TONE 8
#define PIP3D_PC_COUNT 12
#define PIP3D_PC_BR 16
#define PIP3D_PC_SAT 22
#define PIP3D_PC_LIGHT 32

#define PIP3D_PV_4096 0
#define PIP3D_PV_12288 16
#define PIP3D_PV_256 32
#define PIP3D_PV_512 48
#define PIP3D_PV_1535 64
#define PIP3D_PV_16384 80
#define PIP3D_PV_7936 96
#define PIP3D_PV_16128 112
#define PIP3D_PV_4899 128
#define PIP3D_PV_9617 144
#define PIP3D_PV_1868 160
#define PIP3D_PV_8192 176
#define PIP3D_PV_1024 192
#define PIP3D_PV_8 208
#define PIP3D_PV_1 224

#define PIP3D_FB_IDX 0
#define PIP3D_FB_AMB 16
#define PIP3D_FB_DF 32
#define PIP3D_FB_RIM 48
#define PIP3D_FB_SNV 64
#define PIP3D_FB_S0 80
#define PIP3D_FB_S1 96
#define PIP3D_FB_IR 112
#define PIP3D_FB_IG 128
#define PIP3D_FB_IB 144
#define PIP3D_FB_TR 160
#define PIP3D_FB_TG 176
#define PIP3D_FB_TB 192
#define PIP3D_FB_OUT 208
#define PIP3D_FB_K 224
#define PIP3D_FB_ACR 240
#define PIP3D_FB_ACG 256
#define PIP3D_FB_ACB 272
#define PIP3D_FB_SR 288
#define PIP3D_FB_SG 304
#define PIP3D_FB_SB 320
#define PIP3D_FB_DITH 336
#define PIP3D_FB_DEPTH 352
#define PIP3D_FB_NX 368
#define PIP3D_FB_NY 384
#define PIP3D_FB_NZ 400
#define PIP3D_FB_LIGHT 416
#define PIP3D_FB_LSTRIDE 112
#define PIP3D_FB_VX 640
#define PIP3D_FB_VY 656
#define PIP3D_FB_VZ 672
#define PIP3D_FB_TA 688
#define PIP3D_FB_TD 704
#define PIP3D_FB_ZP 720
#define PIP3D_FB_FP 752
#define PIP3D_FB_KC 784
#define PIP3D_FB_VK 788
#define PIP3D_FB_GK 792
#define PIP3D_FB_COUNT 796
#define PIP3D_FB_SPEC 800
#define PIP3D_FB_REC 816

#define PIP3D_PT_Q 0
#define PIP3D_PT_GX 96
#define PIP3D_PT_GY 192
#define PIP3D_PT_ZROW 288
#define PIP3D_PT_ZX 292
#define PIP3D_PT_ZY 296
#define PIP3D_PT_XL 300
#define PIP3D_PT_XR 304
#define PIP3D_PT_DXL 308
#define PIP3D_PT_DXR 312
#define PIP3D_PT_ROWS 316
#define PIP3D_PT_XL2 320
#define PIP3D_PT_XR2 324
#define PIP3D_PT_DXL2 328
#define PIP3D_PT_DXR2 332
#define PIP3D_PT_ROWS2 336
#define PIP3D_PT_MINX 340
#define PIP3D_PT_MAXX 344
#define PIP3D_PT_ZROWP 348
#define PIP3D_PT_DELTA 352
#define PIP3D_PT_ROWBYTES 356
#define PIP3D_PT_XCUR 360
#define PIP3D_PT_BAYER 364
#define PIP3D_PT_BAYERP 368
#define PIP3D_PT_BATCH 372
#define PIP3D_PT_SPEC 376
#define PIP3D_PT_COUNT 380
#define PIP3D_PT_X 384

#define PIP3D_FC_AMB 0
#define PIP3D_FC_DIFF 4
#define PIP3D_FC_TONE 8
#define PIP3D_FC_RIM 12
#define PIP3D_FC_SNV 16
#define PIP3D_FC_SPEC 20
#define PIP3D_FC_COUNT 24
#define PIP3D_FC_SPECON 28
#define PIP3D_FC_BR 32
#define PIP3D_FC_SAT 38
#define PIP3D_FC_LIGHT 48

#ifndef __ASSEMBLER__

#include <cstddef>
#include <cstdint>

#include "Core/Platform.hpp"

namespace pip3D::Simd
{
    struct alignas(16) PhongConst
    {
        const uint16_t *amb;
        const uint16_t *diff;
        const uint16_t *tone;
        int32_t count;
        int16_t br, bg, bb, sat;
        int16_t pad[4];
        int16_t light[4][8];
    };

    struct alignas(16) PhongBatch
    {
        int16_t nx[8];
        int16_t ny[8];
        int16_t nz[8];
        int16_t dith[8];
        int16_t depth[8];
        int32_t zp[8];
        int32_t fp[8];
        int16_t k[8];
        int16_t idx[8];
        int16_t amb[8];
        int16_t df[8];
        int16_t ir[8];
        int16_t ig[8];
        int16_t ib[8];
        int16_t tr[8];
        int16_t tg[8];
        int16_t tb[8];
        int16_t out[8];
        const PhongConst *kc;
        const void *vk;
        const void *gk;
        int32_t count;
        int16_t fkeep[8];
        int16_t fr[8];
        int16_t fg[8];
        int16_t fb[8];
        int32_t fog = 0;
    };

    struct alignas(16) PhongVec
    {
        int16_t c4096[8], c12288[8], c256[8], c512[8], c1535[8], c16384[8], c7936[8], c16128[8], c4899[8], c9617[8],
            c1868[8], c8192[8], c1024[8], c8[8], c1[8];

        constexpr PhongVec() : c4096(), c12288(), c256(), c512(), c1535(), c16384(), c7936(), c16128(), c4899(), c9617(), c1868(), c8192(), c1024(), c8(), c1()
        {
            for (int i = 0; i < 8; ++i)
            {
                c4096[i] = 4096;
                c12288[i] = 12288;
                c256[i] = 256;
                c512[i] = 512;
                c1535[i] = 1535;
                c16384[i] = 16384;
                c7936[i] = 7936;
                c16128[i] = 16128;
                c4899[i] = 4899;
                c9617[i] = 9617;
                c1868[i] = 1868;
                c8192[i] = 8192;
                c1024[i] = 1024;
                c8[i] = 8;
                c1[i] = 1;
            }
        }
    };

    struct alignas(16) PhongFullConst
    {
        const uint16_t *amb;
        const uint16_t *diff;
        const uint16_t *tone;
        const uint16_t *rim;
        const uint16_t *snv;
        const uint16_t *spec;
        int32_t count;
        int32_t specOn;
        int16_t br, bg, bb, sat;
        int16_t pad[4];
        int16_t light[2][8];
    };

    struct PhongLane
    {
        int16_t lx[8], ly[8], lz[8], a[8], hx[8], hy[8], hz[8];
    };

    struct alignas(16) PhongFullBatch
    {
        int16_t idx[8], amb[8], df[8], rim[8], snv[8], s0[8], s1[8];
        int16_t ir[8], ig[8], ib[8], tr[8], tg[8], tb[8], out[8], k[8];
        int16_t acr[8], acg[8], acb[8], sr[8], sg[8], sb[8];
        int16_t dith[8], depth[8];
        int16_t nx[8], ny[8], nz[8];
        PhongLane light[2];
        int16_t vx[8], vy[8], vz[8];
        int16_t ta[8], td[8];
        int32_t zp[8], fp[8];
        const PhongFullConst *kc;
        const void *vk;
        const void *gk;
        int32_t count;
        int32_t spec;
        alignas(16) int16_t rec[8][24];
    };

    struct alignas(16) PhongTri
    {
        int32_t q[24];
        int32_t gx[24];
        int32_t gy[24];
        int32_t zrow, zx, zy;
        int32_t xl, xr, dxl, dxr, rows;
        int32_t xl2, xr2, dxl2, dxr2, rows2;
        int32_t minX, maxX;
        uint16_t *zrowp;
        int32_t delta;
        int32_t rowBytes;
        int32_t xcur;
        const uint16_t *bayer;
        const uint16_t *bayerp;
        PhongFullBatch *batch;
        int32_t spec;
        int32_t count;
        int32_t x;
    };

#if PIP3D_SIMD
    static_assert(offsetof(PhongBatch, nx) == PIP3D_PB_NX && offsetof(PhongBatch, ny) == PIP3D_PB_NY &&
                  offsetof(PhongBatch, nz) == PIP3D_PB_NZ && offsetof(PhongBatch, dith) == PIP3D_PB_DITH &&
                  offsetof(PhongBatch, depth) == PIP3D_PB_DEPTH && offsetof(PhongBatch, zp) == PIP3D_PB_ZP &&
                  offsetof(PhongBatch, fp) == PIP3D_PB_FP && offsetof(PhongBatch, k) == PIP3D_PB_K &&
                  offsetof(PhongBatch, idx) == PIP3D_PB_IDX && offsetof(PhongBatch, amb) == PIP3D_PB_AMB &&
                  offsetof(PhongBatch, df) == PIP3D_PB_DF && offsetof(PhongBatch, ir) == PIP3D_PB_IR &&
                  offsetof(PhongBatch, ig) == PIP3D_PB_IG && offsetof(PhongBatch, ib) == PIP3D_PB_IB &&
                  offsetof(PhongBatch, tr) == PIP3D_PB_TR && offsetof(PhongBatch, tg) == PIP3D_PB_TG &&
                  offsetof(PhongBatch, tb) == PIP3D_PB_TB && offsetof(PhongBatch, out) == PIP3D_PB_OUT &&
                  offsetof(PhongBatch, kc) == PIP3D_PB_KC && offsetof(PhongBatch, vk) == PIP3D_PB_VK &&
                  offsetof(PhongBatch, gk) == PIP3D_PB_GK && offsetof(PhongBatch, count) == PIP3D_PB_COUNT &&
                  offsetof(PhongBatch, fkeep) == PIP3D_PB_FKEEP && offsetof(PhongBatch, fr) == PIP3D_PB_FR &&
                  offsetof(PhongBatch, fg) == PIP3D_PB_FG && offsetof(PhongBatch, fb) == PIP3D_PB_FB &&
                  offsetof(PhongBatch, fog) == PIP3D_PB_FOG);
    static_assert(offsetof(PhongConst, amb) == PIP3D_PC_AMB && offsetof(PhongConst, diff) == PIP3D_PC_DIFF &&
                  offsetof(PhongConst, tone) == PIP3D_PC_TONE && offsetof(PhongConst, count) == PIP3D_PC_COUNT &&
                  offsetof(PhongConst, br) == PIP3D_PC_BR && offsetof(PhongConst, sat) == PIP3D_PC_SAT &&
                  offsetof(PhongConst, light) == PIP3D_PC_LIGHT);
    static_assert(offsetof(PhongVec, c4096) == PIP3D_PV_4096 && offsetof(PhongVec, c1868) == PIP3D_PV_1868 &&
                  offsetof(PhongVec, c8192) == PIP3D_PV_8192 && offsetof(PhongVec, c1) == PIP3D_PV_1);
    static_assert(offsetof(PhongFullBatch, idx) == PIP3D_FB_IDX && offsetof(PhongFullBatch, rim) == PIP3D_FB_RIM &&
                  offsetof(PhongFullBatch, s0) == PIP3D_FB_S0 && offsetof(PhongFullBatch, tb) == PIP3D_FB_TB &&
                  offsetof(PhongFullBatch, out) == PIP3D_FB_OUT && offsetof(PhongFullBatch, k) == PIP3D_FB_K &&
                  offsetof(PhongFullBatch, acr) == PIP3D_FB_ACR && offsetof(PhongFullBatch, sr) == PIP3D_FB_SR &&
                  offsetof(PhongFullBatch, dith) == PIP3D_FB_DITH && offsetof(PhongFullBatch, depth) == PIP3D_FB_DEPTH &&
                  offsetof(PhongFullBatch, nx) == PIP3D_FB_NX && offsetof(PhongFullBatch, vx) == PIP3D_FB_VX &&
                  offsetof(PhongFullBatch, light) == PIP3D_FB_LIGHT && sizeof(PhongLane) == PIP3D_FB_LSTRIDE &&
                  offsetof(PhongFullBatch, ta) == PIP3D_FB_TA && offsetof(PhongFullBatch, td) == PIP3D_FB_TD &&
                  offsetof(PhongFullBatch, zp) == PIP3D_FB_ZP && offsetof(PhongFullBatch, fp) == PIP3D_FB_FP &&
                  offsetof(PhongFullBatch, kc) == PIP3D_FB_KC && offsetof(PhongFullBatch, vk) == PIP3D_FB_VK &&
                  offsetof(PhongFullBatch, gk) == PIP3D_FB_GK && offsetof(PhongFullBatch, count) == PIP3D_FB_COUNT &&
                  offsetof(PhongFullBatch, rec) == PIP3D_FB_REC && offsetof(PhongFullBatch, spec) == PIP3D_FB_SPEC && offsetof(PhongFullBatch, vy) == PIP3D_FB_VY &&
                  offsetof(PhongFullBatch, vz) == PIP3D_FB_VZ && offsetof(PhongFullBatch, ny) == PIP3D_FB_NY &&
                  offsetof(PhongFullBatch, nz) == PIP3D_FB_NZ);
    static_assert(PIP3D_FB_VZ == PIP3D_FB_NX + 16 * 19 && sizeof(PhongLane) * 2 == 224);
    static_assert(offsetof(PhongTri, gx) == PIP3D_PT_GX && offsetof(PhongTri, gy) == PIP3D_PT_GY &&
                  offsetof(PhongTri, zrow) == PIP3D_PT_ZROW && offsetof(PhongTri, rows2) == PIP3D_PT_ROWS2 &&
                  offsetof(PhongTri, zrowp) == PIP3D_PT_ZROWP && offsetof(PhongTri, xcur) == PIP3D_PT_XCUR &&
                  offsetof(PhongTri, bayerp) == PIP3D_PT_BAYERP && offsetof(PhongTri, batch) == PIP3D_PT_BATCH &&
                  offsetof(PhongTri, spec) == PIP3D_PT_SPEC && offsetof(PhongTri, x) == PIP3D_PT_X);
    static_assert(offsetof(PhongFullConst, rim) == PIP3D_FC_RIM && offsetof(PhongFullConst, spec) == PIP3D_FC_SPEC &&
                  offsetof(PhongFullConst, count) == PIP3D_FC_COUNT && offsetof(PhongFullConst, specOn) == PIP3D_FC_SPECON &&
                  offsetof(PhongFullConst, br) == PIP3D_FC_BR && offsetof(PhongFullConst, sat) == PIP3D_FC_SAT &&
                  offsetof(PhongFullConst, light) == PIP3D_FC_LIGHT);
#endif
}

#if PIP3D_SIMD

extern "C" void pip3d_phong_batch(void *batch);
extern "C" void pip3d_phong_full(void *batch);
extern "C" void pip3d_phong_tri(void *tri);

namespace pip3D::Simd
{
    inline const PhongVec phongVec PIP3D_FAST_DATA{};

    PIP3D_FORCE_INLINE void phongBatch(PhongBatch &b) noexcept
    {
        pip3d_phong_batch(&b);
        b.fog = 0;
    }

    PIP3D_FORCE_INLINE void phongFull(PhongFullBatch &b) noexcept
    {
        pip3d_phong_full(&b);
    }

    PIP3D_FORCE_INLINE void phongTri(PhongTri &t) noexcept
    {
        pip3d_phong_tri(&t);
    }
}

#endif

#endif
