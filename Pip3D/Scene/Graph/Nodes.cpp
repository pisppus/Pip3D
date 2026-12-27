#include <cstring>
#include <vector>

#include "Scene/Graph/Nodes.hpp"
#include "Physics/World.hpp"
#include "Rendering/Renderer.hpp"

namespace pip3D
{
    Node::~Node()
    {
        for (Node *c = first_; c;)
        {
            Node *next = c->next_;
            delete c;
            c = next;
        }
    }

    Node *Node::add(Node *child)
    {
        if (!child || child == this)
            return child;
        if (child->parent_)
            child->parent_->remove(child);
        child->parent_ = this;
        child->next_ = nullptr;
        Node **tail = &first_;
        while (*tail)
            tail = &(*tail)->next_;
        *tail = child;
        child->markDirty(true);
        return child;
    }

    Node *Node::remove(Node *child)
    {
        for (Node **it = &first_; *it; it = &(*it)->next_)
        {
            if (*it == child)
            {
                *it = child->next_;
                child->parent_ = nullptr;
                child->next_ = nullptr;
                child->markDirty(true);
                break;
            }
        }
        return child;
    }

    Node *Node::find(const char *name)
    {
        if (!std::strcmp(name_, name))
            return this;
        for (Node *c = first_; c; c = c->next_)
            if (Node *f = c->find(name))
                return f;
        return nullptr;
    }

    Node *Node::child(int index) const
    {
        Node *c = first_;
        while (c && index-- > 0)
            c = c->next_;
        return c;
    }

    int Node::count() const
    {
        int n = 0;
        for (Node *c = first_; c; c = c->next_)
            ++n;
        return n;
    }

    void Node::lookAt(const Vector3 &target)
    {
        const Vector3 d = target - pos_;
        const float flat2 = d.x * d.x + d.z * d.z;
        const float len2 = flat2 + d.y * d.y;
        if (len2 < 1e-12f)
            return;
        float cy = 1.0f, sy = 0.0f;
        if (flat2 > 1e-12f)
        {
            const float inv = fastInvSqrt(flat2);
            const float c = d.z * inv, s = d.x * inv;
            if (c >= 0.0f)
            {
                cy = fastSqrt(0.5f + 0.5f * c);
                sy = s * 0.5f * fastReciprocal(cy);
            }
            else
            {
                sy = fastSqrt(0.5f - 0.5f * c);
                sy = s < 0.0f ? -sy : sy;
                cy = s * 0.5f * fastReciprocal(sy);
            }
        }
        const float c = flat2 * fastInvSqrt(flat2 * len2 + 1e-30f);
        const float cx = fastSqrt(0.5f + 0.5f * c);
        const float sx = -d.y * fastInvSqrt(len2) * 0.5f * fastReciprocal(cx);
        setRotation(Quaternion(cy * sx, sy * cx, -sy * sx, cy * cx));
    }

    void Node::refresh()
    {
        Node *chain[16];
        int n = 0;
        Node *top = this;
        for (; top && top->dirty_ && n < 16; top = top->parent_)
            chain[n++] = top;
        if (top && top->dirty_)
            top->refresh();
        while (n > 0)
            chain[--n]->compose();
    }

    void Node::compose()
    {
        const AffineMatrix *p = parent_ ? &parent_->world_ : nullptr;
        if (basisDirty_)
        {
            float *r = world_.m;
            const bool parentId = !p || parent_->idBasis_;
            if (rot_.x == 0.0f && rot_.y == 0.0f && rot_.z == 0.0f && scl_.x == 1.0f && scl_.y == 1.0f && scl_.z == 1.0f)
            {
                if (parentId)
                {
                    r[0] = r[4] = r[8] = 1.0f;
                    r[1] = r[2] = r[3] = r[5] = r[6] = r[7] = 0.0f;
                }
                else
                {
                    const float *a = p->m;
                    r[0] = a[0], r[1] = a[1], r[2] = a[2];
                    r[3] = a[3], r[4] = a[4], r[5] = a[5];
                    r[6] = a[6], r[7] = a[7], r[8] = a[8];
                }
                idBasis_ = parentId;
            }
            else
            {
                const float x = rot_.x, y = rot_.y, z = rot_.z, w = rot_.w;
                const float qx = x + x, qy = y + y, qz = z + z;
                const float qxx = x * qx, qyy = y * qy, qzz = z * qz;
                const float qxy = x * qy, qxz = x * qz, qyz = y * qz;
                const float qwx = w * qx, qwy = w * qy, qwz = w * qz;
                const float l0 = (1.0f - qyy - qzz) * scl_.x, l1 = (qxy + qwz) * scl_.x, l2 = (qxz - qwy) * scl_.x;
                const float l3 = (qxy - qwz) * scl_.y, l4 = (1.0f - qxx - qzz) * scl_.y, l5 = (qyz + qwx) * scl_.y;
                const float l6 = (qxz + qwy) * scl_.z, l7 = (qyz - qwx) * scl_.z, l8 = (1.0f - qxx - qyy) * scl_.z;
                if (parentId)
                {
                    r[0] = l0, r[1] = l1, r[2] = l2;
                    r[3] = l3, r[4] = l4, r[5] = l5;
                    r[6] = l6, r[7] = l7, r[8] = l8;
                }
                else
                {
                    const float *a = p->m;
                    r[0] = a[0] * l0 + a[3] * l1 + a[6] * l2;
                    r[1] = a[1] * l0 + a[4] * l1 + a[7] * l2;
                    r[2] = a[2] * l0 + a[5] * l1 + a[8] * l2;
                    r[3] = a[0] * l3 + a[3] * l4 + a[6] * l5;
                    r[4] = a[1] * l3 + a[4] * l4 + a[7] * l5;
                    r[5] = a[2] * l3 + a[5] * l4 + a[8] * l5;
                    r[6] = a[0] * l6 + a[3] * l7 + a[6] * l8;
                    r[7] = a[1] * l6 + a[4] * l7 + a[7] * l8;
                    r[8] = a[2] * l6 + a[5] * l7 + a[8] * l8;
                }
                idBasis_ = false;
            }
        }
        world_.pos = p ? p->transformPoint(pos_) : pos_;
        dirty_ = basisDirty_ = false;
        moved_ = true;
    }

    void MeshNode::render(Renderer *r)
    {
        if (!visible_ || !enabled_)
            return;
        const AffineMatrix &w = world();
        if (takeMoved())
            inst_->setWorldMatrix(w);
        r->draw(inst_);
        renderChildren(r);
    }

    void WaterNode::render(Renderer *r)
    {
        if (!visible_ || !enabled_)
            return;
        const AffineMatrix &w = world();
        if (takeMoved())
            instance()->setWorldMatrix(w);
        r->drawWater(instance(), detail);
        renderChildren(r);
    }

    namespace
    {
        struct Owned
        {
            const void *owner = nullptr;
            uint32_t built = 0;
            std::vector<int> ids;
        };

        bool claim(Owned &o, const void *owner) noexcept
        {
            if (o.owner == owner)
                return false;
            o = Owned();
            o.owner = owner;
            return true;
        }
    }

    void LampNode::sync(Renderer &r)
    {
        static Owned owned;
        claim(owned, &r);
        if (!first() && owned.ids.empty())
            return;
        if (version() != owned.built)
        {
            size_t k = 0;
            for (LampNode *n = first(); n; n = n->nextTracked(), ++k)
            {
                const float range = n->range > 0.01f ? n->range : 0.01f;
                Lamp *l = k < owned.ids.size() ? r.getLamp(owned.ids[k]) : nullptr;
                if (!l)
                {
                    const int id = r.addLamp(Vector3(), n->color, range, n->intensity);
                    if (k < owned.ids.size())
                        owned.ids[k] = id;
                    else
                        owned.ids.push_back(id);
                    l = r.getLamp(id);
                }
                if (l)
                {
                    *l = Lamp();
                    l->range = range;
                }
                n->id_ = owned.ids[k];
            }
            for (; k < owned.ids.size(); ++k)
                if (Lamp *l = r.getLamp(owned.ids[k]))
                    l->intensity = 0.0f;
            owned.built = version();
        }
        for (LampNode *n = first(); n; n = n->nextTracked())
        {
            Lamp *l = r.getLamp(n->id_);
            if (!l)
                continue;
            const AffineMatrix &w = n->world();
            l->position = w.pos;
            l->color = n->color;
            l->range = n->range > 0.01f ? n->range : 0.01f;
            l->intensity = (n->visible_ && n->enabled_) ? n->intensity : 0.0f;
            l->angle = n->cone;
            l->flicker = n->flicker;
            if (n->cone > 0.0f)
            {
                l->direction = w.transformDir(Vector3(0.0f, -1.0f, 0.0f));
                l->direction.normalize();
            }
        }
    }

    void GlowNode::sync(Renderer &r)
    {
        static Owned owned;
        claim(owned, &r);
        if (!first() && owned.ids.empty())
            return;
        Glow &g = r.glow();
        if (version() != owned.built)
        {
            size_t k = 0;
            for (GlowNode *n = first(); n; n = n->nextTracked(), ++k)
            {
                if (k >= owned.ids.size() || !g.get(owned.ids[k]))
                {
                    const int id = g.add(Vector3(), n->radius, n->color, n->intensity);
                    if (k < owned.ids.size())
                        owned.ids[k] = id;
                    else
                        owned.ids.push_back(id);
                }
                n->id_ = owned.ids[k];
            }
            for (; k < owned.ids.size(); ++k)
                if (GlowPoint *p = g.get(owned.ids[k]))
                    p->intensity = 0.0f;
            owned.built = version();
        }
        for (GlowNode *n = first(); n; n = n->nextTracked())
        {
            GlowPoint *p = g.get(n->id_);
            if (!p)
                continue;
            p->position = n->worldPos();
            p->color = n->color;
            p->radius = n->radius;
            p->intensity = (n->visible_ && n->enabled_) ? n->intensity : 0.0f;
        }
    }

    void ShaftNode::sync(Renderer &r)
    {
        static Owned owned;
        claim(owned, &r);
        if (!first() && owned.ids.empty())
            return;
        Shafts &sh = r.shafts();
        if (version() != owned.built)
        {
            size_t k = 0;
            for (ShaftNode *n = first(); n; n = n->nextTracked(), ++k)
            {
                const Shaft fresh = spotShaft(Vector3(), Vector3(0.0f, -1.0f, 0.0f), n->color, n->range, n->angle, n->intensity);
                Shaft *s = k < owned.ids.size() ? sh.get(owned.ids[k]) : nullptr;
                if (s)
                    *s = fresh;
                else
                {
                    const int id = sh.add(fresh);
                    if (k < owned.ids.size())
                        owned.ids[k] = id;
                    else
                        owned.ids.push_back(id);
                }
                n->id_ = owned.ids[k];
            }
            for (; k < owned.ids.size(); ++k)
                if (Shaft *s = sh.get(owned.ids[k]))
                    s->intensity = 0.0f;
            owned.built = version();
        }
        for (ShaftNode *n = first(); n; n = n->nextTracked())
        {
            Shaft *s = sh.get(n->id_);
            if (!s)
                continue;
            const AffineMatrix &w = n->world();
            s->position = w.pos;
            s->direction = w.transformDir(Vector3(0.0f, -1.0f, 0.0f));
            s->direction.normalize();
            s->color = n->color;
            s->range = n->range;
            s->angle = n->angle;
            s->soft = n->soft;
            s->intensity = (n->visible_ && n->enabled_) ? n->intensity : 0.0f;
        }
    }

    void EmitterNode::update(float dt)
    {
        if (em_)
        {
            const AffineMatrix &w = world();
            if (fresh_)
            {
                em_->teleport(w.pos);
                last_ = w.pos;
                fresh_ = false;
            }
            em_->setVelocity(dt > 1e-5f ? (w.pos - last_) * (1.0f / dt) : Vector3());
            em_->setPosition(w.pos);
            em_->setEnabled(visible_ && enabled_);
            Vector3 up = w.transformDir(Vector3(0.0f, 1.0f, 0.0f));
            up.normalize();
            em_->setDirection(up);
            last_ = w.pos;
        }
        Node::update(dt);
    }

    BodyNode::BodyNode(PhysicsWorld &world, Body *body, const char *name) : Node(name), world_(&world), body_(body)
    {
        if (body_)
            world_->add(body_);
    }

    BodyNode::~BodyNode()
    {
        if (world_ && body_)
            world_->remove(body_);
    }

    void BodyNode::update(float dt)
    {
        if (body_ && body_->type() == BodyType::Kinematic)
        {
            const AffineMatrix &w = world();
            body_->moveTo(w.pos, fromMatrix(w));
        }
        else if (body_ && body_->type() == BodyType::Dynamic)
        {
            Vector3 p;
            Quaternion q;
            body_->pose(p, q);
            if (parent_)
            {
                const AffineMatrix &pw = parent_->world();
                const Quaternion inv = fromMatrix(pw).conjugate();
                setPosition(inv.rotate(p - pw.pos));
                setRotation(inv * q);
            }
            else
            {
                setPosition(p);
                setRotation(q);
            }
        }
        Node::update(dt);
    }

    void SpriteNode::render(Renderer *r)
    {
        if (!visible_ || !enabled_)
            return;
        if (batch_)
        {
            Sprite s = sprite;
            s.pos = worldPos();
            batch_->add(s);
        }
        renderChildren(r);
    }
}
