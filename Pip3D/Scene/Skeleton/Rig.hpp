#pragma once

#include <vector>

#include "Scene/Graph/Node.hpp"
#include "Scene/Skeleton/Skeleton.hpp"
#include "Scene/Skeleton/Skin.hpp"
#include "Rendering/Mesh/Copies.hpp"
#include "Rendering/Mesh/Instance.hpp"

namespace pip3D
{
    class RigNode : public Node, private CopySource
    {
    public:
        using PoseHook = void (*)(RigNode &rig, float dt, void *user);

        RigNode(const Bone *bones, int count, const char *name = "Rig") : Node(name), skeleton_(bones, count) {}
        ~RigNode() override;

        MeshInstance *setSkin(SkinMesh *mesh);
        SkinMesh *skin() const { return skin_; }

        void attach(int bone, Mesh *mesh, const Color &color = WHITE, const Vector3 &offset = Vector3())
        {
            if (mesh)
                parts_.push_back({mesh, offset, color, static_cast<uint8_t>(bone), true});
        }
        void showBone(int bone, bool on);
        void bind(Node *node, int bone, const Vector3 &offset = Vector3(), const Quaternion &turn = Quaternion())
        {
            add(node);
            binds_.push_back({node, offset, turn, static_cast<uint8_t>(bone)});
            seen_ = static_cast<uint16_t>(skeleton_.solved_ - 1);
        }

        Skeleton &skeleton() { return skeleton_; }
        Animator &animator() { return animator_; }
        Animator &overlay() { return overlay_; }
        void setOverlay(uint32_t mask, float weight = 1.0f)
        {
            overlayMask_ = mask;
            overlayWeight_ = weight;
        }
        void setPoseHook(PoseHook fn, void *user = nullptr)
        {
            hook_ = fn;
            hookUser_ = user;
        }

        Vector3 bonePos(int bone) { return world().transformPoint(skeleton_.bonePos(bone)); }

        void update(float dt) override;
        void render(Renderer *r) override;

    private:
        struct Part
        {
            Mesh *mesh;
            Vector3 offset;
            Color color;
            uint8_t bone;
            bool shown;
        };
        struct Bound
        {
            Node *node;
            Vector3 offset;
            Quaternion turn;
            uint8_t bone;
        };

        void sync();
        int copies() const override { return static_cast<int>(parts_.size()); }
        bool copy(int i, Copy &out) const override;

        Skeleton skeleton_;
        Animator animator_;
        Animator overlay_;
        uint32_t overlayMask_ = 0;
        float overlayWeight_ = 1.0f;
        PoseHook hook_ = nullptr;
        void *hookUser_ = nullptr;
        SkinMesh *skin_ = nullptr;
        MeshInstance *skinInst_ = nullptr;
        uint32_t hidden_ = 0;
        std::vector<Part> parts_;
        std::vector<Bound> binds_;
        AffineMatrix drawn_;
        Quaternion drawnRot_;
        float drawnScale_ = 1.0f;
        uint16_t seen_ = 0xFFFF;
        bool skinDirty_ = false;
    };
}
