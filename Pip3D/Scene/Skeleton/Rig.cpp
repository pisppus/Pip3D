#include "Scene/Skeleton/Rig.hpp"
#include "Rendering/Renderer.hpp"

namespace pip3D
{
    RigNode::~RigNode()
    {
        delete skinInst_;
        Mesh::destroy(skin_);
    }

    MeshInstance *RigNode::setSkin(SkinMesh *mesh)
    {
        delete skinInst_;
        Mesh::destroy(skin_);
        skin_ = mesh;
        skinInst_ = mesh ? new MeshInstance(mesh) : nullptr;
        skinDirty_ = true;
        moved_ = true;
        return skinInst_;
    }

    void RigNode::showBone(int bone, bool on)
    {
        for (Part &p : parts_)
            if (p.bone == bone)
                p.shown = on;
        const uint32_t before = hidden_;
        hidden_ = on ? (hidden_ & ~(1u << bone)) : (hidden_ | (1u << bone));
        skinDirty_ |= hidden_ != before;
    }

    void RigNode::update(float dt)
    {
        if (!enabled_)
            return;
        if (animator_.clip())
            animator_.update(dt, skeleton_.pose());
        if (overlay_.clip() && overlayMask_ && overlayWeight_ > 0.0f)
        {
            Pose &p = skeleton_.pose();
            Pose over = p;
            overlay_.update(dt, over);
            const float w = overlayWeight_ > 1.0f ? 1.0f : overlayWeight_;
            for (int i = 0; i < skeleton_.count(); ++i)
            {
                if (overlayMask_ & (1u << i))
                {
                    p.q[i] = nlerp(p.q[i], over.q[i], w);
                    p.pos[i] = lerp(p.pos[i], over.pos[i], w);
                }
            }
        }
        if (hook_)
            hook_(*this, dt, hookUser_);
        sync();
        Node::update(dt);
    }

    void RigNode::sync()
    {
        skeleton_.solve();
        if (skeleton_.solved_ == seen_)
            return;
        seen_ = skeleton_.solved_;
        skinDirty_ = true;
        for (const Bound &b : binds_)
        {
            const Quaternion &q = skeleton_.rot_[b.bone];
            const Vector3 &p = skeleton_.pos_[b.bone];
            b.node->setPosition(p + q.rotate(b.offset));
            b.node->setRotation(q * b.turn);
        }
    }

    void RigNode::render(Renderer *r)
    {
        if (!visible_ || !enabled_)
            return;
        const AffineMatrix &w = world();
        const bool moved = takeMoved();
        sync();
        if (skin_)
        {
            if (moved)
                skinInst_->setWorldMatrix(w);
            const bool normals = detail::InstanceAccess::shading(*skinInst_, r->getShadingMode()) != SHADING_FLAT || skinInst_->reflect() > 0.0f;
            const bool seen = !r->cullFrustum() || r->getFrustum().testSphere(skinInst_->center(), skinInst_->radius());
            if (seen && (skinDirty_ || (normals && !skin_->normals_)))
            {
                skin_->deform(skeleton_, normals, hidden_);
                skinInst_->markDeformed();
                skinDirty_ = false;
            }
            r->draw(skinInst_);
        }
        if (!parts_.empty())
        {
            if (moved)
            {
                drawn_ = w;
                drawnRot_ = fromMatrix(w);
                const float s = sqrtf(w.m[0] * w.m[0] + w.m[1] * w.m[1] + w.m[2] * w.m[2]);
                drawnScale_ = absf(s - 1.0f) < 1e-4f ? 1.0f : s;
            }
            r->draw(static_cast<const CopySource &>(*this));
        }
        renderChildren(r);
    }

    bool RigNode::copy(int i, Copy &out) const
    {
        const Part &p = parts_[i];
        if (!p.shown)
            return false;
        const Quaternion &q = skeleton_.rot_[p.bone];
        Vector3 at = skeleton_.pos_[p.bone];
        if (p.offset.x != 0.0f || p.offset.y != 0.0f || p.offset.z != 0.0f)
            at += q.rotate(p.offset);
        out.mesh = p.mesh;
        out.position = drawn_.transformPoint(at);
        out.rotation = drawnRot_ * q;
        out.scale = Vector3(drawnScale_, drawnScale_, drawnScale_);
        out.color = p.color;
        return true;
    }
}
