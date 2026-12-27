#pragma once

#include <cstdint>

#include "Core/Platform.hpp"
#include "Math/FastMath.hpp"
#include "Math/Vector.hpp"
#include "Math/Matrix.hpp"
#include "Math/Quaternion.hpp"

namespace pip3D
{
    class Renderer;
    class SceneGraph;

    class Node
    {
    public:
        explicit Node(const char *name = "") : name_(name) {}
        Node(const Node &) = delete;
        Node &operator=(const Node &) = delete;
        virtual ~Node();

        Node *add(Node *child);
        Node *remove(Node *child);
        Node *find(const char *name);
        Node *child(int index) const;
        int count() const;
        Node *parent() const { return parent_; }
        const char *name() const { return name_; }

        void setPosition(const Vector3 &p)
        {
            pos_ = p;
            markDirty(false);
        }
        void setPosition(float x, float y, float z) { setPosition(Vector3(x, y, z)); }
        void setRotation(const Quaternion &q)
        {
            rot_ = q;
            markDirty(true);
        }
        void setEuler(float pitchDeg, float yawDeg, float rollDeg)
        {
            setRotation(fromEuler(pitchDeg * kDegToRad, yawDeg * kDegToRad, rollDeg * kDegToRad));
        }
        void setScale(const Vector3 &s)
        {
            scl_ = s;
            markDirty(true);
        }
        void setScale(float s) { setScale(Vector3(s, s, s)); }
        void move(const Vector3 &d) { setPosition(pos_ + d); }
        void lookAt(const Vector3 &target);

        const Vector3 &position() const { return pos_; }
        const Quaternion &rotation() const { return rot_; }
        const Vector3 &scale() const { return scl_; }

        const AffineMatrix &world()
        {
            if (dirty_)
                refresh();
            return world_;
        }
        Vector3 worldPos() { return world().pos; }

        void setVisible(bool on) { visible_ = on; }
        bool isVisible() const { return visible_; }
        void setEnabled(bool on) { enabled_ = on; }
        bool isEnabled() const { return enabled_; }

        virtual void update(float dt)
        {
            if (enabled_)
                updateChildren(dt);
        }
        virtual void render(Renderer *r)
        {
            if (visible_ && enabled_)
                renderChildren(r);
        }

    protected:
        void updateChildren(float dt, const Node *except = nullptr)
        {
            for (Node *c = first_; c; c = c->next_)
                if (c != except)
                    c->update(dt);
        }
        void renderChildren(Renderer *r)
        {
            for (Node *c = first_; c; c = c->next_)
                c->render(r);
        }
        bool takeMoved()
        {
            const bool m = moved_;
            moved_ = false;
            return m;
        }

        const char *name_;
        Node *parent_ = nullptr;
        Node *first_ = nullptr;
        Node *next_ = nullptr;
        Vector3 pos_{0.0f, 0.0f, 0.0f};
        Quaternion rot_;
        Vector3 scl_{1.0f, 1.0f, 1.0f};
        AffineMatrix world_;
        bool dirty_ = true;
        bool basisDirty_ = true;
        bool idBasis_ = false;
        bool moved_ = true;
        bool visible_ = true;
        bool enabled_ = true;

    private:
        void markDirty(bool basis)
        {
            if (basis ? basisDirty_ : dirty_)
                return;
            dirty_ = true;
            basisDirty_ |= basis;
            for (Node *c = first_; c; c = c->next_)
                c->markDirty(basis);
        }
        void refresh();
        void compose();
    };

    template <typename T>
    class Tracked : public Node
    {
    protected:
        explicit Tracked(const char *name) : Node(name)
        {
            T *self = static_cast<T *>(this);
            prev_ = tail_;
            (tail_ ? tail_->next_t_ : head_) = self;
            tail_ = self;
            ++version_;
        }
        ~Tracked() override
        {
            (prev_ ? prev_->next_t_ : head_) = next_t_;
            (next_t_ ? next_t_->prev_ : tail_) = prev_;
            ++version_;
        }

        static T *first() { return head_; }
        T *nextTracked() const { return next_t_; }
        static uint32_t version() { return version_; }

    private:
        friend class SceneGraph;

        inline static T *head_ = nullptr;
        inline static T *tail_ = nullptr;
        inline static uint32_t version_ = 0;
        T *prev_ = nullptr;
        T *next_t_ = nullptr;
    };
}
