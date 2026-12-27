#pragma once

#include "Scene/Graph/Nodes.hpp"
#include "Rendering/Renderer.hpp"

namespace pip3D
{
    class SceneGraph
    {
    public:
        explicit SceneGraph(Renderer *r) : renderer_(r) {}
        ~SceneGraph()
        {
            while (Node *c = root_.child(0))
                delete root_.remove(c);
            if (renderer_)
            {
                LampNode::sync(*renderer_);
                GlowNode::sync(*renderer_);
                ShaftNode::sync(*renderer_);
            }
            delete sprites_;
        }
        SceneGraph(const SceneGraph &) = delete;
        SceneGraph &operator=(const SceneGraph &) = delete;

        Node *root() { return &root_; }

        template <typename T>
        T *add(T *node)
        {
            root_.add(node);
            return node;
        }

        MeshNode *addMesh(Mesh *mesh, const char *name = "Mesh") { return add(new MeshNode(mesh, name)); }

        CameraNode *addCamera(const char *name = "Camera")
        {
            CameraNode *c = add(new CameraNode(name));
            if (!camera_)
                camera_ = c;
            return c;
        }

        LightNode *addLight(LightType type = LIGHT_DIRECTIONAL, const char *name = "Light") { return add(new LightNode(type, name)); }

        void setCamera(CameraNode *c) { camera_ = c; }
        CameraNode *getCamera() const { return camera_; }

        Node *find(const char *name) { return root_.find(name); }

        void update(float dt) { root_.update(dt); }

        template <typename Overlay>
        void render(Overlay &&overlay)
        {
            if (!renderer_)
                return;
            Renderer &r = *renderer_;

            bool alive = false;
            for (CameraNode *c = CameraNode::first(); c && !alive; c = c->nextTracked())
                alive = c == camera_;
            if (!alive)
                camera_ = nullptr;
            if (camera_)
                camera_->apply(r.getCamera());

            if (LightNode::first() || lights_)
            {
                lights_ = LightNode::first() != nullptr;
                r.clearLights();
                int slot = 0;
                for (LightNode *n = LightNode::first(); n && slot < 16; n = n->nextTracked())
                {
                    if (!n->isEnabled() || !n->isVisible())
                        continue;
                    Light l;
                    n->apply(l);
                    r.setLight(slot++, l);
                }
            }
            LampNode::sync(r);
            GlowNode::sync(r);
            ShaftNode::sync(r);

            const bool sprites = SpriteNode::count_ > 0;
            if (sprites)
            {
                if (!sprites_ || spriteRoom_ < SpriteNode::count_)
                {
                    delete sprites_;
                    spriteRoom_ = static_cast<uint16_t>(SpriteNode::count_ > 64 ? SpriteNode::count_ : 64);
                    sprites_ = new Sprites(spriteRoom_);
                }
                sprites_->begin(r);
                SpriteNode::batch_ = sprites_;
            }
            r.drawFrame([this](Renderer &rr) { root_.render(&rr); },
                        [&](Renderer &rr, int band) {
                            if (sprites)
                                sprites_->draw(rr);
                            overlay(rr, band);
                        });
            if (sprites)
                SpriteNode::batch_ = nullptr;
        }
        void render()
        {
            render([](Renderer &, int) {});
        }

    private:
        Node root_{"Root"};
        Renderer *renderer_;
        CameraNode *camera_ = nullptr;
        Sprites *sprites_ = nullptr;
        uint16_t spriteRoom_ = 0;
        bool lights_ = false;
    };
}
