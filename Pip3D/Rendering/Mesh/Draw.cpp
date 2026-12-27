#include <cmath>
#include <cstring>

#include "Core/Display.hpp"
#include "Rendering/Frame/Projection.hpp"
#include "Rendering/Renderer.hpp"
#include "Rendering/Mesh/Job.hpp"
#include "Resources/Missing.hpp"

namespace pip3D
{
    using Inst = detail::InstanceAccess;
    namespace
    {
        PIP3D_FORCE_INLINE bool usesProbes(const MeshInstance *inst) noexcept
        {
            return inst && !inst->hasLightmap() && !inst->bakedTexture() && Inst::probes(*inst) &&
                   detail::mesh::g_baked.probes && detail::mesh::g_baked.probes->valid() &&
                   detail::mesh::g_baked.lightmaps;
        }

        PIP3D_FORCE_INLINE uint32_t mix(uint32_t key, uint32_t version, uint32_t prime) noexcept
        {
            return key ^ (version * prime);
        }

        constexpr float kFarX = 1.0e9f;
    }

    const CubeMap *Renderer::reflectionOf(const MeshInstance *instance) const noexcept
    {
        if (!Inst::reflectAmount(*instance))
            return nullptr;
        const CubeMap *map = instance->reflectMap() ? instance->reflectMap() : envMap_;
        return map && map->valid() ? map : nullptr;
    }

    detail::mesh::Look Renderer::lookOf(const MeshInstance &instance) const noexcept
    {
        detail::mesh::Look k;
        k.emissive = instance.isEmissive();
        k.mode = k.emissive ? SHADING_FLAT : Inst::shading(instance, shadingMode_);
        if (k.mode == SHADING_PHONG)
        {
            const Mesh &m = *instance.mesh();
            if (m.getTexture() || detail::MeshAccess::wantsTexture(m) || detail::MeshAccess::multiTextured(m))
                k.mode = SHADING_GOURAUD;
        }
        k.env = reflectionOf(&instance);
        k.envFull = k.env && Inst::reflectAmount(instance) == 255;
        k.lightmap = !k.env && Inst::lit(instance, lightmaps_);
        k.probes = !k.envFull && usesProbes(&instance);
        k.uniform = !k.lightmap && (detail::MeshAccess::getSingleColorLighting(*instance.mesh()) || k.emissive) &&
                    k.mode == SHADING_FLAT;
        k.baked = Inst::baked(instance, lightmaps_);
        if (k.baked)
        {
            k.mode = SHADING_FLAT;
            k.env = nullptr;
            k.envFull = k.lightmap = k.probes = false;
            k.emissive = k.uniform = true;
        }
        for (const Light &light : lights_)
        {
            if (light.type != LIGHT_DIRECTIONAL || light.range > 0.0f)
            {
                k.sunOnly = false;
                break;
            }
        }
        const ShadingParams &params = getShading();
        k.viewLight = params.specularStrength > 0.0f || params.rimStrength > 0.0f;
        return k;
    }

    const detail::mesh::ChunkList::SphereTest &Renderer::sphereOf(MeshInstance *instance)
    {
        const uint32_t viewVersion = viewVersion_;
        const uint32_t instanceVersion = Inst::version(*instance);
        detail::mesh::ChunkList::SphereTest &sc = Inst::chunks(*instance).sphere;
        if (sc.valid && sc.viewVersion == viewVersion && sc.instanceVersion == instanceVersion &&
            sc.frustumOn == cullFrustum_)
            return sc;
        sphereRect(instance->center(), instance->radius(), sc);
        sc.viewVersion = viewVersion;
        sc.instanceVersion = instanceVersion;
        sc.frustumOn = cullFrustum_;
        sc.valid = true;
        return sc;
    }

    void Renderer::sphereRect(const Vector3 &center, float radius, detail::mesh::ChunkList::SphereTest &sc) const
    {
        Culling::CullView::SphereHit hit{true, false, 0.0f};
        if (cullFrustum_)
            hit = cullView_.testSphere(center, radius);
        else
            hit.eyeZ = cullView_.eyeZ(center);

        sc.visible = hit.visible;
        sc.eyeZ = hit.eyeZ;
        sc.radiusPixels = 0.0f;
        sc.minX = -kFarX;
        sc.maxX = kFarX;
        sc.minY = static_cast<float>(viewport_.y);
        sc.maxY = static_cast<float>(viewport_.y + viewport_.height);
        const float zNear = camera_.zNear;
        if (!hit.visible || hit.eyeZ <= zNear)
            return;
        sc.radiusPixels = cullView_.screenRadius(radius, hit.eyeZ);
        const float nearDepth = hit.eyeZ - radius;
        if (nearDepth <= zNear)
            return;

        const float farDepth = hit.eyeZ + radius;
        const float rx = center.x - cullView_.pos.x;
        const float ry = center.y - cullView_.pos.y;
        const float rz = center.z - cullView_.pos.z;
        const float y = rx * cullView_.up.x + ry * cullView_.up.y + rz * cullView_.up.z;
        const float x = rx * cullView_.right.x + ry * cullView_.right.y + rz * cullView_.right.z;
        const float invNear = fastReciprocal(nearDepth);
        const float invFar = fastReciprocal(farDepth);
        const float centerY = projector_.centerY;
        const float centerX = projector_.centerX;
        const float scale = cullView_.projScale;
        const float s0 = centerY - scale * (y - radius) * invNear;
        const float s1 = centerY - scale * (y - radius) * invFar;
        const float s2 = centerY - scale * (y + radius) * invNear;
        const float s3 = centerY - scale * (y + radius) * invFar;
        sc.minY = minf(minf(s0, s1), minf(s2, s3));
        sc.maxY = maxf(maxf(s0, s1), maxf(s2, s3));

        const float t0 = (x - radius) * invNear, t1 = (x - radius) * invFar;
        const float t2 = (x + radius) * invNear, t3 = (x + radius) * invFar;
        sc.minX = centerX + scale * minf(minf(t0, t1), minf(t2, t3)) - 1.0f;
        sc.maxX = centerX + scale * maxf(maxf(t0, t1), maxf(t2, t3)) + 1.0f;
    }

    bool Renderer::placeInBand(MeshInstance *instance, const detail::mesh::ChunkList::SphereTest &sc, BandItem &out)
    {
        if (sc.eyeZ > camera_.zNear && sc.radiusPixels < 1.0f)
            return false;

        const float bandTop = static_cast<float>(g_bandOffsetY);
        const float bandBottom = bandTop + static_cast<float>(g_bandHeight);
        if (sc.maxY < bandTop || sc.minY >= bandBottom)
            return false;

        uint8_t sides = 0;
        const int32_t xLo = static_cast<int32_t>(maxf(sc.minX, -30000.0f));
        const int32_t xHi = static_cast<int32_t>(minf(sc.maxX, 30000.0f));
        for (int s = 0; s < activeSides_; ++s)
        {
            if (sides_[s].reaches(xLo, xHi))
                sides = static_cast<uint8_t>(sides | (1u << s));
        }
        if (!sides || !prepareInstanceDraw(instance))
            return false;

        out.inst = instance;
        out.sides = sides;
        return true;
    }

    bool Renderer::prepareInstanceDraw(MeshInstance *instance)
    {
        using namespace detail::mesh;

        Mesh *mesh = instance->mesh();
        const uint32_t chunkCount = detail::MeshAccess::drawChunks(*mesh);
        if (chunkCount == 0 || !detail::MeshAccess::chunkData(*mesh))
            return false;

        const Look look = lookOf(*instance);
        const ShadingMode mode = look.mode;
        if (mode == SHADING_PHONG)
            ::pip3D::detail::shading::prepareTables();
        const CubeMap *const env = look.env;
        const bool lightmap = look.lightmap;
        const bool probes = look.probes;
        const bool uniform = look.uniform;
        const bool envFull = look.envFull;
        const uint32_t viewVersion = viewVersion_;
        const uint32_t instanceVersion = Inst::version(*instance);
        const uint32_t faceCount = detail::MeshAccess::drawFaces(*mesh);
        const uint32_t attrCount = detail::MeshAccess::numAttrs(*mesh);
        const uint32_t vertTotal = detail::MeshAccess::drawVerts(*mesh);

        const bool directionalOnly = look.sunOnly;
        const bool viewDependent = look.viewLight;
        const uint16_t chunks16 = static_cast<uint16_t>(chunkCount <= 0xFFFFu ? chunkCount : 0u);
        LightCache &cache = Inst::cache(*instance);
        cache.trim(g_frameStamp);

        uint8_t chunkLight = 0;
        const bool transient = transientInstance(instance);
        cache.litOk = false;
        const bool flatLit = !uniform && !envFull && mode == SHADING_FLAT && !lightmap && faceCount > 0;
        const bool bigLit = memHasExternal() && faceCount > LightCache::kMaxLitFaces && !env && !probes;
        if (flatLit)
        {
            if ((faceCount <= LightCache::kMaxLitFaces || bigLit) && !transient)
            {
                const uint32_t version = directionalOnly && !probes ? Inst::basis(*instance) : instanceVersion;
                uint32_t key = mix(mix(lightStamp_, version, 0x9E3779B1u), Inst::look(*instance), 0x85EBCA77u);
                if (probes)
                    key = mix(key, detail::mesh::g_baked.version, 0x165667B1u);
                cache.litOk = bigLit ? cache.prepareBigLit(faceCount, key)
                                     : cache.prepareLit(static_cast<uint16_t>(faceCount), chunks16, key);
            }
            if (!cache.litOk && !env && !probes)
                chunkLight |= kChunkLitFaces;
        }

        const bool vertexLitPositionFree = directionalOnly && !viewDependent;
        cache.vlitOk = false;
        bool wantVlit = false;
        if (env && !detail::MeshAccess::hasSubMeshes(*mesh) && mesh->hasNormals())
        {
            wantVlit = true;
            uint32_t key = mix(mix(viewVersion, instanceVersion, 0x9E3779B1u), Inst::look(*instance), 0x85EBCA77u);
            key = mix(key, (static_cast<uint32_t>(reinterpret_cast<uintptr_t>(env) >> 2) << 16) | env->stamp, 0x27D4EB2Fu);
            if (!envFull)
                key = mix(key, lightStamp_, 0x165667B1u);
            cache.vlitOk = attrCount <= LightCache::kMaxEnvVerts &&
                           cache.prepareVertexColor(static_cast<uint16_t>(attrCount), chunks16, key);
        }
        else if (mode == SHADING_GOURAUD && !lightmap && !detail::MeshAccess::hasSubMeshes(*mesh) && mesh->hasNormals())
        {
            wantVlit = attrCount <= LightCache::kMaxVertexLitAttrs;
            const uint32_t version = vertexLitPositionFree && !probes ? Inst::basis(*instance) : instanceVersion;
            uint32_t key = mix(mix(lightStamp_, version, 0x9E3779B1u), Inst::look(*instance), 0x85EBCA77u);
            if (viewDependent)
                key = mix(key, viewVersion, 0x27D4EB2Fu);
            if (probes)
                key = mix(key, detail::mesh::g_baked.version, 0x165667B1u);
            cache.vlitOk = attrCount <= LightCache::kMaxVertexLitAttrs && !transient &&
                           cache.prepareVertexLit(static_cast<uint16_t>(attrCount), chunks16, key);
            if (!cache.vlitOk)
                chunkLight |= kChunkLitVerts;
        }

        cache.probesOk = false;
        const bool wantProbes = probes && mode == SHADING_GOURAUD && vertTotal > 0 &&
                                (detail::MeshAccess::hasSubMeshes(*mesh) || !mesh->hasNormals());
        if (wantProbes)
        {
            const uint32_t key = mix(mix(0u, instanceVersion, 0x9E3779B1u), detail::mesh::g_baked.version, 0x85EBCA77u);
            cache.probesOk = vertTotal <= LightCache::kMaxProbeVerts &&
                             cache.prepareProbes(static_cast<uint16_t>(vertTotal), chunks16, key);
        }
        cache.keep(flatLit && (faceCount <= LightCache::kMaxLitFaces || bigLit), wantVlit, wantProbes);

        ChunkList &list = Inst::chunks(*instance);
        if (list.viewVersion != viewVersion || list.instanceVersion != instanceVersion || list.light != chunkLight)
        {
            const CameraView view{&cullView_, &projector_, static_cast<float>(viewport_.width),
                                  lodPixels_, cullFrustum_, cullBackfaces_};
            ChunkPool *pools[kRenderSides];
            for (int s = 0; s < kRenderSides; ++s)
                pools[s] = &sides_[s].pool;
            const bool okList = buildChunkList(*instance, list, pools, view, viewVersion);
            if (!okList)
                list.count = 0;
            list.instanceVersion = instanceVersion;
            list.light = chunkLight;
        }
        return list.count > 0;
    }

    PIP3D_IRAM_TEX __attribute__((optimize("Os"))) void Renderer::drawChunksOnSide(MeshInstance *instance, detail::mesh::RenderSide &side)
    {
        using namespace detail::mesh;

        Mesh *mesh = instance->mesh();
        const int s = static_cast<int>(&side - sides_);
        const detail::MeshChunk *chunks = detail::MeshAccess::chunkData(*mesh);
        ChunkList &list = Inst::chunks(*instance);

        side.resetOcclusion();
        const bool occlusion = cullOcclusion_;
        if (occlusion && list.depth != ChunkRef::kNoDepth && list.count &&
            side.hidden(list.xMin, list.xMax, list.yMin, list.yMax, static_cast<uint16_t>(zCode(static_cast<float>(list.depth)))))
        {
            side.statsOccluded += list.count;
            return;
        }

        if (list.poolStamp[s] != side.pool.stamp())
        {
            for (uint16_t i = 0; i < list.count; ++i)
                list.refs[i].resetSide(s);
            list.poolStamp[s] = side.pool.stamp();
        }

        const Camera &cam = camera_;
        const AffineMatrix &world = instance->transform();
        const NormalMatrix normals(world);
        const Look look = lookOf(*instance);
        const ShadingMode mode = look.mode;
        const CubeMap *const env = look.env;
        const bool envFull = look.envFull;
        const bool lightmap = look.lightmap;
        const bool probes = look.probes;

        InstanceJob j;
        j.instance = instance;
        j.mesh = mesh;
        j.world = &world;
        j.nm = &normals;
        j.proj = &side.proj;

        j.dst.frame = frameBuffer_.getBuffer();
        j.dst.zbuf = &side.zbuf;
        j.dst.cfg = &side.cfg;
        j.dst.bandTop = static_cast<float>(g_bandOffsetY);
        j.dst.tex = s ? &side.tex : nullptr;
        j.bandTop = g_bandOffsetY;
        j.bandBottom = static_cast<int16_t>(g_bandOffsetY + g_bandHeight);
        const int32_t bandIndex = clamp(static_cast<int32_t>(g_bandOffsetY) / static_cast<int32_t>(SCREEN_BAND_HEIGHT),
                                        0, static_cast<int32_t>(SCREEN_BAND_COUNT) - 1);
        j.bandBit = static_cast<BandMask>(BandMask(1) << bandIndex);
        j.winL = static_cast<float>(side.x0);
        j.winR = static_cast<float>(side.x0 + side.width);
        j.countFrom = side.x0 > 0 ? j.winL : -1.0e30f;

        BandMask earlier = 0;
        const bool transient = transientInstance(instance);
        if (transient)
        {
            const unsigned rank = bandOrder_.rankOf(static_cast<unsigned>(bandIndex));
            for (unsigned b = 0; b < kBandCount; ++b)
                if (bandOrder_.rankOf(b) < rank)
                    earlier = static_cast<BandMask>(earlier | (BandMask(1) << b));
        }

        j.camPos = cam.eye;
        j.camFwd = cam.forward();
        constexpr float kNearEps = 1e-4f;
        j.nearClip = cam.zNear + kNearEps;
        j.nearZ = g_wBufferScale * fastReciprocal(j.nearClip);
        j.cull = cullBackfaces_;

        j.mode = mode;
        j.hasUV = mesh->hasUV();
        j.bakedUV = nullptr;
        j.multiTex = detail::MeshAccess::multiTextured(*mesh);
        j.tex = mesh->getTexture();
        if ((!j.tex && (detail::MeshAccess::wantsTexture(*mesh) || j.multiTex)) || (j.tex && !j.tex->data))
            j.tex = &g_missingTexture;
        j.textured = (j.tex != nullptr);
        j.lightmap = lightmap;
        j.atlas = lightmap ? Inst::atlas(*instance) : nullptr;
        j.env = env;
        j.envK = static_cast<float>(Inst::reflectAmount(*instance)) * (1.0f / 255.0f);
        j.probes = probes;
        const uint16_t color565 = instance->color().rgb565;
        Color(color565).toFloat(j.r, j.g, j.b);
        j.hasSub = detail::MeshAccess::hasSubMeshes(*mesh);
        j.subCount = detail::MeshAccess::numSubMeshes(*mesh);
        if (look.baked)
        {
            j.tex = look.baked;
            j.textured = j.hasUV = true;
            j.multiTex = j.hasSub = false;
            j.bakedUV = Inst::bakedUV(*instance);
        }

        j.faces = reinterpret_cast<const uint8_t *>(detail::MeshAccess::faceData(*mesh));
        j.faceStride = detail::MeshAccess::faceStride(*mesh);
        j.attrRec = detail::MeshAccess::attrRecordSize(*mesh);
        j.qScale = detail::MeshAccess::getQScale(*mesh);
        j.total = &side.statsTotal;
        j.culled = &side.statsCulled;

        alignas(Light) unsigned char lightStorage[sizeof(Light) * 4];
        Light *const localLights = reinterpret_cast<Light *>(lightStorage);
        j.lights = localLights;
        j.lightCount = (lightmap || envFull) ? 0
                                             : pickLights(instance->center(), instance->radius(), lights_.data(),
                                                          getLightCount(), localLights, 4);

        j.uniform = look.uniform;
        if (j.uniform)
            j.uniformColor = look.baked ? uint16_t(0xFFFF) : look.emissive ? color565
                                                                           : uniformLight(j);

        LightCache &cache = Inst::cache(*instance);

        if (cache.litOk)
            j.lit = cache.litColors();
        const bool bigLit = memHasExternal() && detail::MeshAccess::drawFaces(*mesh) > LightCache::kMaxLitFaces;
        const ::pip3D::detail::shading::LambertEnv lambert = ::pip3D::detail::shading::env(j.lights, j.lightCount);
        j.lambert = &lambert;
        side.litMemo.clear();
        j.memo = &side.litMemo;

        j.vlitFree = look.sunOnly && !look.viewLight && !probes;
        if (cache.vlitOk)
        {
            if (j.env)
                j.venv = cache.vertexColors();
            else
                j.vlit = cache.vertexLit();
        }

        uint8_t *probePlanes = cache.probesOk ? cache.probePlanes() : nullptr;
        ProbeTable probeTable;
        if (probes)
        {
            if (const ProbeGrid *grid = detail::mesh::g_baked.probes)
                probeTable.tint = grid->tint;
        }

        ScreenProjector instanceProj;
        bool projReady = false;
        const uint8_t chunkLight = list.light;

        for (uint16_t k = 0; k < list.count; ++k)
        {
            ChunkRef &ref = list.refs[k];
            if (!(ref.bands[s] & j.bandBit) || !side.reaches(ref.xMin(), ref.xMax()))
                continue;

            if (occlusion && ref.depth != ChunkRef::kNoDepth &&
                side.hidden(ref.xMin(), ref.xMax(), ref.yMin(), ref.yMax(),
                            static_cast<uint16_t>(zCode(static_cast<float>(ref.depth)))))
            {
                ++side.statsOccluded;
                continue;
            }

            const detail::MeshChunk &chunk = chunks[ref.chunk];

            ChunkJob c;
            c.zFar = ref.depth != ChunkRef::kNoDepth && static_cast<float>(ref.depth) <= g_zCurve.knee;
            c.chunk = &chunk;
            c.faceBase = chunk.faceOffset;
            c.faces = j.faces + static_cast<size_t>(chunk.faceOffset) * j.faceStride;
            c.pos = detail::MeshAccess::chunkPositions(*mesh, chunk);
            c.attr = detail::MeshAccess::chunkAttrs(*mesh, chunk);
            c.posRec = detail::posRecordSize(chunk);
            c.posBase = ref.posBase;
            c.attrBase = ref.attrBase;
            c.sub = j.hasSub ? detail::MeshAccess::subMeshOf(*mesh, chunk.faceOffset) : 0u;
            c.fEnd = chunk.faceCount;

            uint8_t *mem;
            uint8_t light = chunkLight;
            if (ref.slot[s] != ChunkRef::kNoSlot)
            {
                mem = side.pool.at(ref.slot[s]);
            }
            else
            {
                uint32_t bytes = ChunkPool::bytesFor(chunk, light);
                mem = side.pool.scratch(bytes);
                if (!mem && light)
                {
                    light = 0;
                    bytes = ChunkPool::bytesFor(chunk, light);
                    mem = side.pool.scratch(bytes);
                }
                if (!mem)
                    continue;
                if (!projReady)
                {
                    ScreenProjector::compose(side.proj, world, instanceProj);
                    projReady = true;
                }
                const ChunkView fresh = ChunkPool::viewOf(mem, chunk, light);
                j.cull = cullBackfaces_ && !detail::MeshAccess::cutoutIn(*mesh, chunk.faceOffset, chunk.faceCount);
                const uint8_t sideBit = static_cast<uint8_t>(1u << s);
                const BandMask reach = projectChunk(j, instanceProj, chunk, c.pos, fresh,
                                                    !(ref.culledCounted & sideBit) && (!transient || (ref.span() & earlier) == 0));
                ref.culledCounted = static_cast<uint8_t>(ref.culledCounted | sideBit);
                ref.bands[s] = static_cast<RefBands>(reach & kAnyBand);
                if (ref.bands[s] && fresh.lit)
                    memset(fresh.lit, 0xFF, chunk.faceCount * sizeof(uint16_t));
                if (ref.bands[s] && fresh.vlit)
                    memset(fresh.vlit, 0xFF, chunk.attrCount * sizeof(uint32_t));

                const unsigned lastNeeded = side.pool.lastRankOf(reach);
                if (light == chunkLight && lastNeeded > side.pool.rankOf(static_cast<unsigned>(bandIndex)))
                {
                    const uint16_t slot = side.pool.alloc(bytes, lastNeeded);
                    if (slot != ChunkPool::kNoSlot)
                    {
                        memcpy(side.pool.at(slot), mem, bytes);
                        mem = side.pool.at(slot);
                        ref.slot[s] = static_cast<uint8_t>(slot);
                    }
                }
                if (!(ref.bands[s] & j.bandBit))
                    continue;
            }
            const ChunkView view = ChunkPool::viewOf(mem, chunk, light);
            c.scr = view.scr;
            c.mask = view.mask;

            if (view.lit)
            {
                c.lit = view.lit;
                c.litLazy = true;
            }
            else if (j.lit)
            {
                c.lit = j.lit + c.faceBase;
                if (bigLit)
                    c.litLazy = true;
                else if (!cache.litFlags()[ref.chunk])
                {
                    fillLit(j, c, j.lit + c.faceBase);
                    __sync_synchronize();
                    cache.litFlags()[ref.chunk] = 1;
                }
            }
            if (view.vlit)
            {
                c.vlit = view.vlit;
                c.vlitLazy = true;
            }
            else if (j.vlit)
            {
                c.vlit = j.vlit + c.attrBase;
                if (!cache.vertexLitFlags()[ref.chunk])
                {
                    fillVertexLit(j, c, c.vlit);
                    __sync_synchronize();
                    cache.vertexLitFlags()[ref.chunk] = 1;
                }
            }
            if (probePlanes)
            {
                uint8_t *planes = probePlanes + static_cast<size_t>(c.posBase) * 4u;
                if (!cache.probeFlags()[ref.chunk])
                {
                    sampleProbes(j, c, planes);
                    __sync_synchronize();
                    cache.probeFlags()[ref.chunk] = 1;
                }
                c.probes = probeTable;
                c.probes.data = planes;
            }

            c.drawn = transient ? earlier : ref.drawn[s];
            drawChunk(j, c);
            ref.drawn[s] = static_cast<RefBands>(ref.drawn[s] | j.bandBit);
            side.touched(ref.xMin(), ref.xMax(), ref.yMin(), ref.yMax());
        }
    }
}
