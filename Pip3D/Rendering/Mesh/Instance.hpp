#pragma once

#include <cmath>
#include <cstdint>

#include "Math/Color.hpp"
#include "Math/FastMath.hpp"
#include "Math/Vector.hpp"
#include "Math/Matrix.hpp"
#include "Math/Quaternion.hpp"
#include "Geometry/Mesh.hpp"
#include "Resources/Lightmap.hpp"
#include "Resources/CubeMap.hpp"
#include "Resources/Psram.hpp"
#include "Rendering/Mesh/Chunk/List.hpp"
#include "Rendering/Mesh/Lit/Cache.hpp"
#include "Rendering/Lighting/Shading/Shading.hpp"

namespace pip3D
{
    struct alignas(2) Placement
    {
        uint16_t propIndex;
        int16_t x, y, z;
        uint8_t yaw;
        uint8_t flags;
        Color color;
    };
    static_assert(sizeof(Placement) == 12, "Placement layout changed");

    enum PlacementFlags : uint8_t
    {
        kPlacementVisible = 1u << 0,
    };

    struct PlacementSet
    {
        const Placement *placements = nullptr;
        uint32_t placementCount = 0;
        Mesh *const *props = nullptr;
        uint32_t propCount = 0;
        float unitScale = 0.01f;

        bool scaleProps = false;
    };

    class MeshInstance;
    namespace detail
    {
        struct InstanceAccess;
    }

    class MeshInstance
    {
    public:
        explicit MeshInstance(Mesh *mesh = nullptr)
            : mesh_(mesh),
              scale_(1.0f, 1.0f, 1.0f),
              rot_(0.0f, 0.0f, 0.0f, 1.0f)
        {
            reserveChunks();
        }

        MeshInstance(const MeshInstance &) = delete;
        MeshInstance &operator=(const MeshInstance &) = delete;
        MeshInstance(MeshInstance &&) = delete;
        MeshInstance &operator=(MeshInstance &&) = delete;

        void setMesh(Mesh *mesh)
        {
            if (mesh_ == mesh)
                return;
            mesh_ = mesh;
            cache_.release();
            reserveChunks();
            ++version_;
            flags_ |= kBoundsDirty;
        }
        PIP3D_FORCE_INLINE Mesh *mesh() const { return mesh_; }

        PIP3D_FORCE_INLINE void setColor(const Color &c)
        {
            if (color_.rgb565 == c.rgb565)
                return;
            color_ = c;
            ++look_;
        }
        PIP3D_FORCE_INLINE Color color() const { return color_; }

        PIP3D_FORCE_INLINE void setVisible(bool v)
        {
            flags_ = v ? static_cast<uint8_t>(flags_ | kVisible) : static_cast<uint8_t>(flags_ & ~kVisible);
        }
        PIP3D_FORCE_INLINE bool isVisible() const { return (flags_ & kVisible) != 0 && mesh_; }

        void setPortal(const ScreenRect &r)
        {
            if (portal_ == r)
                return;
            portal_ = r;
            chunks_.viewVersion = ~chunks_.viewVersion;
        }
        PIP3D_FORCE_INLINE void clearPortal() { setPortal(ScreenRect()); }
        PIP3D_FORCE_INLINE const ScreenRect &portal() const { return portal_; }

        PIP3D_FORCE_INLINE void setBlobShadow(bool on, float radius = 0.0f)
        {
            flags_ = on ? static_cast<uint8_t>(flags_ | kBlob) : static_cast<uint8_t>(flags_ & ~kBlob);
            blobRadius_ = radius;
        }

        PIP3D_FORCE_INLINE void setEmissive(bool on, Color glow = WHITE, float intensity = 1.0f, bool lights = true)
        {
            uint8_t f = on ? static_cast<uint8_t>(flags_ | kEmissive) : static_cast<uint8_t>(flags_ & ~kEmissive);
            f = lights ? static_cast<uint8_t>(f & ~kNoLamp) : static_cast<uint8_t>(f | kNoLamp);
            if (f == flags_ && glow_.rgb565 == glow.rgb565 && glowK_ == intensity)
                return;
            flags_ = f;
            glow_ = glow;
            glowK_ = intensity;
            ++look_;
        }
        PIP3D_FORCE_INLINE bool isEmissive() const { return (flags_ & kEmissive) != 0 && mesh_ && isVisible(); }
        PIP3D_FORCE_INLINE Color emissiveColor() const { return glow_; }
        PIP3D_FORCE_INLINE float emissiveIntensity() const { return glowK_; }

        void setPosition(const Vector3 &p)
        {
            if (p.x == world_.pos.x && p.y == world_.pos.y && p.z == world_.pos.z)
                return;
            world_.pos = p;
            ++version_;
            flags_ |= kBoundsDirty;
        }
        PIP3D_FORCE_INLINE void setPosition(float x, float y, float z) { setPosition(Vector3(x, y, z)); }
        void setRotation(const Quaternion &q)
        {
            if (q.x == rot_.x && q.y == rot_.y && q.z == rot_.z && q.w == rot_.w)
                return;
            rot_ = q;
            basisChanged();
        }
        void setEuler(float pitchDeg, float yawDeg, float rollDeg)
        {
            setRotation(fromEuler(pitchDeg * kDegToRad, yawDeg * kDegToRad, rollDeg * kDegToRad));
        }
        void setScale(const Vector3 &s)
        {
            if (s.x == scale_.x && s.y == scale_.y && s.z == scale_.z)
                return;
            scale_ = s;
            maxScale_ = maxAbs(s);
            basisChanged();
        }
        PIP3D_FORCE_INLINE void setScale(float x, float y, float z) { setScale(Vector3(x, y, z)); }
        PIP3D_FORCE_INLINE void setScale(float s) { setScale(Vector3(s, s, s)); }
        void setTransform(const Vector3 &p, const Quaternion &q, const Vector3 &s)
        {
            world_.pos = p;
            rot_ = q;
            scale_ = s;
            maxScale_ = maxAbs(s);
            basisChanged();
        }

        void setWorldMatrix(const AffineMatrix &m)
        {
            bool sameBasis = true;
            for (int i = 0; i < 9; ++i)
                sameBasis = sameBasis && world_.m[i] == m.m[i];
            const bool samePos = world_.pos.x == m.pos.x && world_.pos.y == m.pos.y && world_.pos.z == m.pos.z;
            if (!(flags_ & kMatrixDirty) && sameBasis && samePos)
                return;
            world_ = m;
            if (!sameBasis)
            {
                ++basis_;
                const float sx = sqrtf(m.m[0] * m.m[0] + m.m[1] * m.m[1] + m.m[2] * m.m[2]);
                const float sy = sqrtf(m.m[3] * m.m[3] + m.m[4] * m.m[4] + m.m[5] * m.m[5]);
                const float sz = sqrtf(m.m[6] * m.m[6] + m.m[7] * m.m[7] + m.m[8] * m.m[8]);
                scale_ = Vector3(sx, sy, sz);
                maxScale_ = maxf(maxf(sx, sy), sz);
            }
            flags_ = static_cast<uint8_t>((flags_ & ~kMatrixDirty) | kBoundsDirty);
            ++version_;
        }

        void markDeformed()
        {
            ++basis_;
            ++look_;
            ++version_;
            flags_ |= kBoundsDirty;
        }

        PIP3D_FORCE_INLINE const Vector3 &position() const { return world_.pos; }
        PIP3D_FORCE_INLINE const Quaternion &rotation() const { return rot_; }
        PIP3D_FORCE_INLINE const Vector3 &scale() const { return scale_; }

        PIP3D_FORCE_INLINE const AffineMatrix &transform() const
        {
            if (unlikely(flags_ & kMatrixDirty))
                updateMatrix();
            return world_;
        }
        PIP3D_FORCE_INLINE const Vector3 &center() const
        {
            if (unlikely(flags_ & kBoundsDirty))
                updateBounds();
            return center_;
        }
        PIP3D_FORCE_INLINE float radius() const
        {
            if (unlikely(flags_ & kBoundsDirty))
                updateBounds();
            return radius_;
        }

        PIP3D_FORCE_INLINE void setShadingOverride(ShadingMode mode)
        {
            if (shading_ != static_cast<int8_t>(mode))
            {
                shading_ = static_cast<int8_t>(mode);
                ++look_;
            }
        }

        PIP3D_FORCE_INLINE void clearShadingOverride()
        {
            if (shading_ >= 0)
            {
                shading_ = -1;
                ++look_;
            }
        }

        PIP3D_FORCE_INLINE void setReflect(float amount, const CubeMap *map = nullptr)
        {
            const uint8_t q = amount <= 0.0f ? 0 : (amount >= 1.0f ? 255 : static_cast<uint8_t>(amount * 255.0f + 0.5f));
            map = psramCopy(map);
            if (q == reflect_ && map == envMap_)
                return;
            reflect_ = q;
            envMap_ = map;
            ++look_;
        }
        PIP3D_FORCE_INLINE float reflect() const { return static_cast<float>(reflect_) * (1.0f / 255.0f); }
        PIP3D_FORCE_INLINE const CubeMap *reflectMap() const { return envMap_; }

        PIP3D_FORCE_INLINE void setLightmap(const Lightmap *lightmap, const LightmapUV *uv) noexcept
        {
            lightmap = psramCopy(lightmap);
            if (atlas_ == lightmap && atlasUV_ == uv && !baked_)
                return;
            ++version_;
            baked_ = nullptr;
            atlas_ = lightmap;
            atlasUV_ = uv;
            flags_ = lightmap && uv && lightmap->valid() ? static_cast<uint8_t>(flags_ | kLightmapped)
                                                         : static_cast<uint8_t>(flags_ & ~kLightmapped);
        }
        PIP3D_FORCE_INLINE bool hasLightmap() const noexcept { return (flags_ & kLightmapped) != 0 && atlasUV_ && atlas_; }

        void setBakedTexture(const Texture *texture, const LightmapUV *uv) noexcept
        {
            texture = texture && texture->data && uv ? psramCopy(texture) : nullptr;
            if (baked_ == texture && atlasUV_ == uv)
                return;
            ++version_;
            baked_ = texture;
            atlas_ = nullptr;
            atlasUV_ = uv;
            flags_ = static_cast<uint8_t>(flags_ & ~kLightmapped);
        }
        PIP3D_FORCE_INLINE const Texture *bakedTexture() const noexcept { return baked_; }

        PIP3D_FORCE_INLINE void setProbes(bool on) noexcept
        {
            flags_ = on ? static_cast<uint8_t>(flags_ & ~kNoProbes) : static_cast<uint8_t>(flags_ | kNoProbes);
        }

    private:
        friend struct detail::InstanceAccess;

        static constexpr uint8_t kMatrixDirty = 0x01;
        static constexpr uint8_t kBoundsDirty = 0x02;
        static constexpr uint8_t kNoProbes = 0x04;
        static constexpr uint8_t kNoLamp = 0x08;
        static constexpr uint8_t kVisible = 0x10;
        static constexpr uint8_t kBlob = 0x20;
        static constexpr uint8_t kEmissive = 0x40;
        static constexpr uint8_t kLightmapped = 0x80;

        Mesh *mesh_;
        Color color_ = WHITE;
        mutable uint8_t flags_ = kMatrixDirty | kBoundsDirty | kVisible;
        int8_t shading_ = -1;
        uint8_t reflect_ = 0;
        uint32_t version_ = 1;
        uint32_t basis_ = 1;
        uint32_t look_ = 1;
        mutable float radius_ = 0.0f;
        mutable float maxScale_ = 1.0f;
        mutable Vector3 center_{0.0f, 0.0f, 0.0f};
        Vector3 scale_;
        Quaternion rot_;
        mutable AffineMatrix world_;
        detail::mesh::LightCache cache_;
        detail::mesh::ChunkList chunks_;
        float blobRadius_ = 0.0f;
        Color glow_ = WHITE;
        float glowK_ = 1.0f;
        const CubeMap *envMap_ = nullptr;
        const Lightmap *atlas_ = nullptr;
        const Texture *baked_ = nullptr;
        const LightmapUV *atlasUV_ = nullptr;
        ScreenRect portal_;

        void reserveChunks() noexcept
        {
            if (mesh_ && detail::MeshAccess::numChunks(*mesh_) <= detail::mesh::ChunkList::kReserveAll)
                (void)chunks_.ensure(static_cast<uint16_t>(detail::MeshAccess::numChunks(*mesh_)));
        }

        void basisChanged()
        {
            ++basis_;
            ++version_;
            flags_ |= kMatrixDirty | kBoundsDirty;
        }

        PIP3D_FORCE_INLINE static float maxAbs(const Vector3 &s)
        {
            return maxf(maxf(fabsf(s.x), fabsf(s.y)), fabsf(s.z));
        }

        PIP3D_HOT void updateMatrix() const
        {
            flags_ &= ~kMatrixDirty;

            const float x = rot_.x, y = rot_.y, z = rot_.z, w = rot_.w;
            const float sx = scale_.x, sy = scale_.y, sz = scale_.z;

            const float qx = x + x, qy = y + y, qz = z + z;
            const float qxx = x * qx, qyy = y * qy, qzz = z * qz;
            const float qxy = x * qy, qxz = x * qz, qyz = y * qz;
            const float qwx = w * qx, qwy = w * qy, qwz = w * qz;

            float *PIP3D_RESTRICT m = world_.m;
            m[0] = (1.0f - qyy - qzz) * sx;
            m[1] = (qxy + qwz) * sx;
            m[2] = (qxz - qwy) * sx;
            m[3] = (qxy - qwz) * sy;
            m[4] = (1.0f - qxx - qzz) * sy;
            m[5] = (qyz + qwx) * sy;
            m[6] = (qxz + qwy) * sz;
            m[7] = (qyz - qwx) * sz;
            m[8] = (1.0f - qxx - qyy) * sz;
        }

        PIP3D_COLD void updateBounds() const
        {
            flags_ &= ~kBoundsDirty;
            if (!mesh_)
            {
                center_ = world_.pos;
                radius_ = 0.0f;
                return;
            }
            if (flags_ & kMatrixDirty)
                updateMatrix();
            center_ = world_.transformPoint(mesh_->center());
            radius_ = mesh_->radius() * maxScale_;
        }
    };

    namespace detail
    {
        struct InstanceAccess
        {
            static uint32_t version(const MeshInstance &i) noexcept { return i.version_; }
            static uint32_t basis(const MeshInstance &i) noexcept { return i.basis_; }
            static uint32_t look(const MeshInstance &i) noexcept { return i.look_; }
            static mesh::LightCache &cache(MeshInstance &i) noexcept { return i.cache_; }
            static const mesh::LightCache &cache(const MeshInstance &i) noexcept { return i.cache_; }
            static mesh::ChunkList &chunks(MeshInstance &i) noexcept { return i.chunks_; }
            static const mesh::ChunkList &chunks(const MeshInstance &i) noexcept { return i.chunks_; }
            static uint8_t reflectAmount(const MeshInstance &i) noexcept { return i.reflect_; }
            static ShadingMode shading(const MeshInstance &i, ShadingMode global) noexcept
            {
                return i.shading_ >= 0 ? static_cast<ShadingMode>(i.shading_) : global;
            }
            static bool blob(const MeshInstance &i) noexcept { return (i.flags_ & MeshInstance::kBlob) != 0; }
            static float blobRadius(const MeshInstance &i) noexcept { return i.blobRadius_; }
            static bool lamp(const MeshInstance &i) noexcept { return (i.flags_ & MeshInstance::kNoLamp) == 0; }
            static bool probes(const MeshInstance &i) noexcept { return (i.flags_ & MeshInstance::kNoProbes) == 0; }
            static const Lightmap *atlas(const MeshInstance &i) noexcept { return i.atlas_; }
            static bool lit(const MeshInstance &i, bool lightmaps) noexcept
            {
                return (i.flags_ & MeshInstance::kLightmapped) != 0 && lightmaps && i.atlas_ && i.atlasUV_ && i.atlas_->valid();
            }
            static const Texture *baked(const MeshInstance &i, bool lightmaps) noexcept { return lightmaps ? i.baked_ : nullptr; }
            static const LightmapUV *bakedUV(const MeshInstance &i) noexcept { return i.atlasUV_; }
            static void lightmapUV(const MeshInstance &i, uint32_t face, int corner, float &u, float &v) noexcept
            {
                const LightmapUV &q = i.atlasUV_[face * 3 + static_cast<uint32_t>(corner)];
                const float w = static_cast<float>(i.atlas_->width), h = static_cast<float>(i.atlas_->height);
                const float fu = static_cast<float>(q.u) * w * (1.0f / 65535.0f) - 0.5f;
                const float fv = static_cast<float>(q.v) * h * (1.0f / 65535.0f) - 0.5f;
                u = fu < 0.0f ? 0.0f : (fu > w - 1.0f ? w - 1.0f : fu);
                v = fv < 0.0f ? 0.0f : (fv > h - 1.0f ? h - 1.0f : fv);
            }
        };
    }
}
