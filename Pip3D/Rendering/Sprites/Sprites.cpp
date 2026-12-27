#include <algorithm>
#include <cmath>

#include "Rendering/Sprites/Sprites.hpp"
#include "Core/Display.hpp"
#include "Core/Mem.hpp"
#include "Resources/Psram.hpp"
#include "Rendering/Lighting/Shading/Kernel.hpp"
#include "Rendering/Renderer.hpp"

namespace pip3D
{
    namespace
    {
        constexpr float kNear = 0.05f;
        constexpr float kRectTol = 0.2f;
        constexpr float kRectDepth = 1e-3f;

        PIP3D_FORCE_INLINE uint16_t toMul(float v) noexcept
        {
            v = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
            return static_cast<uint16_t>(v * 256.0f + 0.5f);
        }
    }

    Sprites::Sprites(uint16_t capacity)
    {
        if (capacity == 0)
            return;
        quads_ = static_cast<Quad *>(memAlloc(sizeof(Quad) * capacity, 16));
        order_ = static_cast<uint16_t *>(memAlloc(sizeof(uint16_t) * capacity, 4));
        if (quads_ && order_)
            capacity_ = capacity;
    }

    Sprites::~Sprites()
    {
        memFree(quads_);
        memFree(order_);
    }

    void Sprites::begin(Renderer &r)
    {
        const Camera &cam = r.getCamera();
        const Viewport &vp = r.getViewport();
        pos_ = cam.eye;
        fwd_ = cam.forward();
        right_ = cam.right();

        const Vector3 &camUp = cam.up;
        Vector3 up = camUp - fwd_ * camUp.dot(fwd_);
        const float lenSq = up.lengthSquared();
        up_ = up * (lenSq > 1e-8f ? fastInvSqrt(lenSq) : 0.0f);

        Vector3 flat(right_.x, 0.0f, right_.z);
        float flatSq = flat.lengthSquared();
        if (unlikely(flatSq < 1e-6f))
        {
            flat = Vector3(fwd_.x, 0.0f, fwd_.z);
            flatSq = flat.lengthSquared();
        }
        rightXZ_ = flat * (flatSq > 1e-8f ? fastInvSqrt(flatSq) : 0.0f);

        const float scale = fastReciprocal(tanf(cam.fovY * kDegToRad * 0.5f));
        unit_ = fastReciprocal(scale * static_cast<float>(vp.height) * 0.5f);
        viewW_ = static_cast<int16_t>(vp.width);
        proj_ = &r.getProjector();
        frustum_ = &r.getFrustum();
        count_ = 0;
        sorted_ = false;
    }

    bool Sprites::add(const Sprite &s)
    {
        if (count_ >= capacity_ || !s.tex || !proj_)
            return false;

        const Vector3 toObj = s.pos - pos_;
        const float depth = toObj.dot(fwd_);
        if (depth <= kNear || toObj.lengthSquared() < 1e-6f)
            return false;

        float halfW = s.w * 0.5f, halfH = s.h * 0.5f;
        if (s.pixels)
        {
            halfW *= depth * unit_;
            halfH *= depth * unit_;
        }

        Vector3 right, up;
        switch (s.facing)
        {
        case Facing::Billboard:
            right = right_;
            up = up_;
            break;
        case Facing::Upright:
            right = rightXZ_;
            up = Vector3(0.0f, 1.0f, 0.0f);
            break;
        case Facing::Yaw:
        case Facing::Floor: {
            float sn, cs;
            fastSinCos(s.yaw * kDegToRad, sn, cs);
            right = Vector3(cs, 0.0f, -sn);
            up = s.facing == Facing::Yaw ? Vector3(0.0f, 1.0f, 0.0f) : Vector3(sn, 0.0f, cs);
            break;
        }
        default:
            return false;
        }

        if (unlikely(!frustum_->testSphere(s.pos, fastSqrt(halfW * halfW + halfH * halfH))))
            return false;

        const Vector3 ex = right * halfW, ey = up * halfH;
        const Vector3 corner[4] = {s.pos - ex - ey, s.pos + ex - ey, s.pos + ex + ey, s.pos - ex + ey};

        Quad &q = quads_[count_];
        bool anyDepth = false;
        const bool facingCamera = s.facing == Facing::Billboard;
        for (int i = 0; i < 4; i += facingCamera ? 2 : 1)
        {
            const float cw = (corner[i] - pos_).dot(fwd_);
            if (cw < kNear)
                return false;
            const Vector3 sp = proj_->project(corner[i]);
            if (!std::isfinite(sp.x) || !std::isfinite(sp.y) || !std::isfinite(sp.z))
                return false;
            q.x[i] = sp.x;
            q.y[i] = sp.y;
            q.z[i] = sp.z;
            q.w[i] = facingCamera ? depth : cw;
            anyDepth |= sp.z > 0.0f && sp.z < kZUnits;
        }
        if (!anyDepth)
            return false;
        if (facingCamera)
        {
            q.x[1] = q.x[2];
            q.y[1] = q.y[0];
            q.z[1] = q.z[0];
            q.x[3] = q.x[0];
            q.y[3] = q.y[2];
            q.z[3] = q.z[2];
            q.w[1] = q.w[3] = depth;
        }

        float minX = q.x[0], maxX = q.x[0], minY = q.y[0], maxY = q.y[0];
        for (int i = 1; i < 4; ++i)
        {
            minX = std::min(minX, q.x[i]);
            maxX = std::max(maxX, q.x[i]);
            minY = std::min(minY, q.y[i]);
            maxY = std::max(maxY, q.y[i]);
        }
        if (maxX < 0.0f || minX >= static_cast<float>(viewW_) || maxY < 0.0f || minY >= static_cast<float>(SURFACE_HEIGHT))
            return false;
        q.left = static_cast<int16_t>(std::max(minX, -1.0f));
        q.right = static_cast<int16_t>(std::min(maxX, 32000.0f));
        q.top = static_cast<int16_t>(std::max(minY, -1.0f));
        q.bottom = static_cast<int16_t>(std::min(maxY, 32000.0f));

        const float wLo = std::min(std::min(q.w[0], q.w[1]), std::min(q.w[2], q.w[3]));
        const float wHi = std::max(std::max(q.w[0], q.w[1]), std::max(q.w[2], q.w[3]));
        q.rect = wHi - wLo <= kRectDepth * wHi &&
                 absf(q.x[0] - q.x[3]) < kRectTol && absf(q.x[1] - q.x[2]) < kRectTol &&
                 absf(q.y[0] - q.y[1]) < kRectTol && absf(q.y[2] - q.y[3]) < kRectTol;
        if (q.rect)
        {
            const float z = (q.z[0] + q.z[1] + q.z[2] + q.z[3]) * 0.25f;
            q.z[0] = q.z[1] = q.z[2] = q.z[3] = z;
        }

        const uint32_t c = s.tint.rgb565;
        const float tr = static_cast<float>((c >> 11) & 0x1F) * (1.0f / 31.0f);
        const float tg = static_cast<float>((c >> 5) & 0x3F) * (1.0f / 63.0f);
        const float tb = static_cast<float>(c & 0x1F) * (1.0f / 31.0f);
        float lr = tr, lg = tg, lb = tb;
        if (s.lit)
        {
            Vector3 n = right.cross(up);
            if (n.dot(pos_ - s.pos) < 0.0f)
                n = -n;
            ::pip3D::detail::shading::lambert(n, nullptr, 0, tr, tg, tb, lr, lg, lb);
        }
        q.r = toMul(lr);
        q.g = toMul(lg);
        q.b = toMul(lb);

        q.u0 = s.u0;
        q.v0 = s.v0;
        q.u1 = s.u1;
        q.v1 = s.v1;
        q.tex = psramCopy(s.tex);
        q.dist = depth;
        q.key = s.key;
        q.alpha = s.alpha;
        q.blend = s.blend;
        q.rank = (s.blend == Blend::Alpha) ? 1 : (s.blend == Blend::Additive ? 2 : 0);

        order_[count_] = count_;
        ++count_;
        sorted_ = false;
        return true;
    }

    void Sprites::sort()
    {
        const Quad *q = quads_;
        std::sort(order_, order_ + count_, [q](uint16_t a, uint16_t b) {
            if (q[a].rank != q[b].rank)
                return q[a].rank < q[b].rank;
            return q[a].rank == 0 ? q[a].dist < q[b].dist : q[a].dist > q[b].dist; });
        sorted_ = true;
    }

    void Sprites::paint(const Quad &q, uint16_t *frame, ZBuffer *zb, const DisplayConfig &win, float bandTop)
    {
        Rasterizer::SpritePaint paint;
        paint.blend = q.blend;
        paint.alpha = q.alpha;
        paint.key = q.key;
        paint.r = q.r;
        paint.g = q.g;
        paint.b = q.b;
        Rasterizer::SpriteBrush brush(*q.tex, paint, frame, zb, win, bandTop);

        if (q.rect)
        {
            const bool flipX = q.x[2] < q.x[0];
            const bool flipY = q.y[2] < q.y[0];
            const float xl = flipX ? q.x[2] : q.x[0], xr = flipX ? q.x[0] : q.x[2];
            const float yt = (flipY ? q.y[2] : q.y[0]) - bandTop, yb = (flipY ? q.y[0] : q.y[2]) - bandTop;
            brush.rect(xl, yt, xr, yb, q.z[0],
                       flipX ? q.u1 : q.u0, flipY ? q.v0 : q.v1,
                       flipX ? q.u0 : q.u1, flipY ? q.v1 : q.v0);
            return;
        }

        const Rasterizer::SpriteVertex v[4] = {
            {q.x[0], q.y[0] - bandTop, q.z[0], q.w[0], q.u0, q.v1},
            {q.x[1], q.y[1] - bandTop, q.z[1], q.w[1], q.u1, q.v1},
            {q.x[2], q.y[2] - bandTop, q.z[2], q.w[2], q.u1, q.v0},
            {q.x[3], q.y[3] - bandTop, q.z[3], q.w[3], q.u0, q.v0}};
        brush.fill(v[0], v[1], v[2]);
        brush.fill(v[0], v[2], v[3]);
    }

    void Sprites::draw(Renderer &r)
    {
        if (count_ == 0)
            return;
        if (!sorted_)
            sort();

        const int bandTop = g_bandOffsetY;
        const int bandBottom = bandTop + g_bandHeight;
        uint16_t *frame = r.getFrameBuffer();
        ZBuffer *zb = &r.getZBuffer();
        const int viewW = viewW_;
        r.forEachWindow([&](const DisplayConfig &win) {
            const int right = std::min<int>(win.width, viewW);
            for (uint16_t i = 0; i < count_; ++i)
            {
                const Quad &q = quads_[order_[i]];
                if (q.bottom < bandTop || q.top >= bandBottom || q.right < win.minX || q.left >= right)
                    continue;
                paint(q, frame, zb, win, static_cast<float>(bandTop));
            } });
    }
}
