#pragma once

#include <cstddef>
#include <cstdint>

#include "Scene/Graph/Node.hpp"
#include "Camera/Camera.hpp"
#include "Geometry/Mesh.hpp"
#include "Rendering/Mesh/Instance.hpp"
#include "Rendering/Lighting/Light.hpp"
#include "Rendering/Effects/FX/Particles/Particles.hpp"
#include "Rendering/Sprites/Sprites.hpp"
#include "Audio/SpatialAudio.hpp"
#include "Physics/Body/Body.hpp"

namespace pip3D
{
    class PhysicsWorld;
    class MeshNode : public Node
    {
    public:
        explicit MeshNode(Mesh *mesh, const char *name = "") : Node(name), mesh_(mesh), inst_(new MeshInstance(mesh)) {}
        ~MeshNode() override { delete inst_; }

        Mesh *mesh() const { return mesh_; }
        MeshInstance *instance() const { return inst_; }
        void setMesh(Mesh *mesh)
        {
            mesh_ = mesh;
            inst_->setMesh(mesh);
        }

        void render(Renderer *r) override;

    private:
        Mesh *mesh_;
        MeshInstance *inst_;
    };

    class WaterNode : public MeshNode
    {
    public:
        using MeshNode::MeshNode;
        void render(Renderer *r) override;
        int detail = 2;
    };

    class CameraNode : public Tracked<CameraNode>
    {
    public:
        explicit CameraNode(const char *name = "Camera") : Tracked(name) {}

        float fovY = 60.0f;
        float zNear = 0.1f;
        float zFar = 100.0f;

    private:
        friend class SceneGraph;
        void apply(Camera &cam)
        {
            const AffineMatrix &w = world();
            Vector3 fwd(w.m[6], w.m[7], w.m[8]);
            Vector3 up(w.m[3], w.m[4], w.m[5]);
            fwd.normalize();
            up.normalize();
            cam.eye = w.pos;
            cam.target = w.pos + fwd;
            cam.up = up;
            cam.fovY = fovY;
            cam.zNear = zNear;
            cam.zFar = zFar;
            cam.markDirty();
        }
    };

    class LightNode : public Tracked<LightNode>
    {
    public:
        explicit LightNode(LightType type = LIGHT_DIRECTIONAL, const char *name = "Light") : Tracked(name), type(type) {}

        LightType type;
        Color color = WHITE;
        float intensity = 1.0f;
        float range = 0.0f;

    private:
        friend class SceneGraph;
        void apply(Light &light)
        {
            light.type = type;
            light.color = color;
            light.intensity = intensity;
            light.range = range;
            if (type == LIGHT_DIRECTIONAL)
            {
                light.direction = world().transformDir(Vector3(0.0f, -1.0f, 0.0f));
                light.direction.normalize();
            }
            else
            {
                light.position = worldPos();
            }
        }
    };

    class LampNode : public Tracked<LampNode>
    {
    public:
        LampNode(const Color &color, float range, float intensity = 1.0f, float coneDeg = 0.0f, const char *name = "Lamp")
            : Tracked(name), color(color), range(range), intensity(intensity), cone(coneDeg)
        {
        }

        Color color;
        float range;
        float intensity;
        float cone;
        float flicker = 0.0f;

    private:
        friend class SceneGraph;
        static void sync(Renderer &r);
        int id_ = -1;
    };

    class GlowNode : public Tracked<GlowNode>
    {
    public:
        GlowNode(const Color &color, float radius, float intensity = 1.0f, const char *name = "Glow")
            : Tracked(name), color(color), radius(radius), intensity(intensity)
        {
        }

        Color color;
        float radius;
        float intensity;

    private:
        friend class SceneGraph;
        static void sync(Renderer &r);
        int id_ = -1;
    };

    class ShaftNode : public Tracked<ShaftNode>
    {
    public:
        ShaftNode(const Color &color, float range, float angleDeg, float intensity = 1.0f, const char *name = "Shaft")
            : Tracked(name), color(color), range(range), angle(angleDeg), intensity(intensity)
        {
        }

        Color color;
        float range;
        float angle;
        float soft = 0.7f;
        float intensity;

    private:
        friend class SceneGraph;
        static void sync(Renderer &r);
        int id_ = -1;
    };

    class EmitterNode : public Node
    {
    public:
        EmitterNode(Particles &fx, const EmitterConfig &cfg, const char *name = "Emitter")
            : Node(name), fx_(&fx), em_(fx.add(cfg))
        {
        }
        ~EmitterNode() override
        {
            if (em_)
                fx_->remove(em_);
        }

        Emitter *emitter() const { return em_; }

        void update(float dt) override;

    private:
        Particles *fx_;
        Emitter *em_;
        Vector3 last_{0.0f, 0.0f, 0.0f};
        bool fresh_ = true;
    };

    class SoundNode : public Node
    {
    public:
        SoundNode(SpatialAudio &audio, const char *name = "Sound") : Node(name), audio_(&audio) {}
        ~SoundNode() override { stop(); }

        SoundOpts opts;

        bool play(const Sound &clip)
        {
            stop();
            h_ = audio_->play(clip, worldPos(), opts);
            return h_.id != 0;
        }
        void stop(float fade = 0.0f)
        {
            if (h_.id != 0)
                audio_->stop(h_, fade);
            h_ = pipcore::SoundHandle{};
        }
        bool playing() { return audio_->playing(h_); }

        void update(float dt) override
        {
            if (h_.id != 0)
                audio_->move(h_, worldPos());
            Node::update(dt);
        }

    private:
        SpatialAudio *audio_;
        pipcore::SoundHandle h_{};
    };

    class TriggerNode : public Node
    {
    public:
        using Fn = void (*)(TriggerNode &, void *user);

        explicit TriggerNode(const char *name = "Trigger") : Node(name) {}

        void sphere(float radius) { setShape(false, radius, radius, radius); }
        void box(float w, float h, float d) { setShape(true, w * 0.5f, h * 0.5f, d * 0.5f); }
        void watch(const Vector3 *who) { who_ = who; }
        void onEnter(Fn fn, void *user = nullptr) { enter_ = fn, enterUser_ = user; }
        void onExit(Fn fn, void *user = nullptr) { exit_ = fn, exitUser_ = user; }
        void onStay(Fn fn, void *user = nullptr) { stay_ = fn, stayUser_ = user; }

        bool once = false;

        bool inside() const { return in_; }
        void reset() { in_ = fired_ = false; }

        bool contains(const Vector3 &p)
        {
            const AffineMatrix &w = world();
            const Vector3 d = p - w.pos;
            const float x = axis(d, w.m[0], w.m[1], w.m[2]);
            const float y = axis(d, w.m[3], w.m[4], w.m[5]);
            const float z = axis(d, w.m[6], w.m[7], w.m[8]);
            if (box_)
                return fabsf(x) <= half_.x && fabsf(y) <= half_.y && fabsf(z) <= half_.z;
            return x * x + y * y + z * z <= half_.x * half_.x;
        }

        void update(float dt) override
        {
            if (enabled_ && who_ && !(once && fired_))
            {
                const bool now = contains(*who_);
                if (now && !in_)
                {
                    in_ = true;
                    fired_ = true;
                    if (enter_)
                        enter_(*this, enterUser_);
                }
                else if (!now && in_)
                {
                    in_ = false;
                    if (exit_)
                        exit_(*this, exitUser_);
                }
                else if (now && stay_)
                    stay_(*this, stayUser_);
            }
            Node::update(dt);
        }

    private:
        static float axis(const Vector3 &d, float a, float b, float c)
        {
            const float l2 = a * a + b * b + c * c;
            return l2 > 1e-12f ? (d.x * a + d.y * b + d.z * c) / l2 : 0.0f;
        }
        void setShape(bool box, float x, float y, float z)
        {
            box_ = box;
            half_ = Vector3(x, y, z);
        }

        Fn enter_ = nullptr, exit_ = nullptr, stay_ = nullptr;
        void *enterUser_ = nullptr, *exitUser_ = nullptr, *stayUser_ = nullptr;
        const Vector3 *who_ = nullptr;
        Vector3 half_{1.0f, 1.0f, 1.0f};
        bool box_ = false;
        bool in_ = false;
        bool fired_ = false;
    };

    class BodyNode : public Node
    {
    public:
        BodyNode(PhysicsWorld &world, Body *body, const char *name = "Body");
        ~BodyNode() override;

        Body *body() const { return body_; }

        void update(float dt) override;

    private:
        PhysicsWorld *world_;
        Body *body_;
    };

    class SpriteNode : public Node
    {
    public:
        explicit SpriteNode(const char *name = "Sprite") : Node(name) { ++count_; }
        ~SpriteNode() override { --count_; }

        Sprite sprite;

        void render(Renderer *r) override;

    private:
        friend class SceneGraph;

        inline static int count_ = 0;
        inline static Sprites *batch_ = nullptr;
    };
}
