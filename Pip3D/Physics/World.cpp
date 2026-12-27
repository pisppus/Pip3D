#include <cfloat>
#include <cstring>

#include "Physics/Shared.hpp"
#include "Physics/Collision/StaticBoxes.hpp"
#include "Core/Mem.hpp"
#include "Core/Timing.hpp"
#include "Rendering/Mesh/Instance.hpp"
#include "Math/Color.hpp"

#if PIP3D_ENABLE_GIZMOS
#include "Debug/Gizmos.hpp"
#endif

namespace pip3D
{
    using namespace detail;
    namespace detail
    {
        volatile uint8_t g_physicsBusy = 0;
        void physicsWait()
        {
            while (g_physicsBusy)
                __sync_synchronize();
        }

        Body &Phys::ground()
        {
            static Body g(BodyType::Static);
            return g;
        }
    }

    uint16_t Phys::find(Body **slots, uint16_t i)
    {
        while (slots[i]->island_ != i)
        {
            const uint16_t p = slots[i]->island_;
            slots[i]->island_ = slots[p]->island_;
            i = p;
        }
        return i;
    }

    void Phys::unite(Body **slots, uint16_t a, uint16_t b)
    {
        a = Phys::find(slots, a);
        b = Phys::find(slots, b);
        if (a != b)
            slots[a > b ? a : b]->island_ = a < b ? a : b;
    }

    PhysicsWorld::PhysicsWorld() = default;
    PhysicsWorld::~PhysicsWorld()
    {
        join();
        task_.kill();
        for (int i = 0; i < slotEnd_; ++i)
            if (slots_[i])
                slots_[i]->world_ = nullptr;
        for (int i = 0; i < jointCount_; ++i)
            joints_[i]->world_ = nullptr;
        for (Rope *r = ropes_; r; r = r->next_)
            r->world_ = nullptr;
        memFree(slots_);
        memFree(sap_);
        memFree(moves_);
        for (int i = 0; i < manCap_ / Phys::kBlock; ++i)
            memFree(blocks_[i]);
        memFree(blocks_);
        memFree(free_);
        memFree(keys_[0]);
        memFree(keys_[1]);
        memFree(pairSlot_[0]);
        memFree(pairSlot_[1]);
        memFree(joints_);
    }

    void PhysicsWorld::join() const
    {
        while (pending_)
            __sync_synchronize();
    }

    Body *PhysicsWorld::body(int i) const
    {
        join();
        return (i >= 0 && i < sapCount_) ? slots_[sap_[i]] : nullptr;
    }

    void PhysicsWorld::setRate(int hz, int substeps)
    {
        join();
        hz = hz < 15 ? 15 : (hz > 480 ? 480 : hz);
        h_ = 1.0f / static_cast<float>(hz);
        substeps_ = static_cast<uint8_t>(substeps < 1 ? 1 : (substeps > 8 ? 8 : substeps));
    }

    bool PhysicsWorld::grow()
    {
        const int cap = slotCap_ ? slotCap_ * 2 : 16;
        if (cap > 0x7FFF || !regrow(slots_, slotEnd_, cap) || !regrow(sap_, sapCount_, cap))
            return false;
        slotCap_ = static_cast<uint16_t>(cap);
        return true;
    }

    bool PhysicsWorld::add(Body *b)
    {
        join();
        if (!b || b->world_)
            return b && b->world_ == this;
        int slot = -1;
        for (int i = 0; i < slotEnd_; ++i)
            if (!slots_[i])
            {
                slot = i;
                break;
            }
        if (slot < 0)
        {
            if (slotEnd_ == slotCap_ && !grow())
                return false;
            slot = slotEnd_++;
        }
        slots_[slot] = b;
        sap_[sapCount_++] = static_cast<uint16_t>(slot);
        b->index_ = static_cast<uint16_t>(slot);
        b->island_ = static_cast<uint16_t>(slot);
        b->world_ = this;
        b->pc_ = b->c_;
        b->pq_ = b->q_;
        Phys::inertia(*b);
        b->box_ = shapeBounds(ShapeRef{b->c_, b->q_, b->half_, b->radius_, b->hull_, b->shape_});
        b->touch();
        ++count_;
        if (b->type_ == BodyType::Dynamic)
            reserve(++dynamic_ + 4);
        return true;
    }

    void PhysicsWorld::remove(Body *b)
    {
        join();
        if (!b || b->world_ != this)
            return;
        for (int i = 0; i < moveCount_; ++i)
            if (moves_[i].body == b)
                moves_[i--] = moves_[--moveCount_];
        while (b->joints_)
        {
            Joint *j = b->joints_;
            remove(j);
            if (b->joints_ == j)
                b->joints_ = nullptr;
        }
        for (Rope *r = ropes_; r; r = r->next_)
            for (int k = r->pinCount_ - 1; k >= 0; --k)
                if (r->pins_[k].body == b)
                    r->detach(r->pins_[k].node);
        const uint16_t slot = b->index_;
        int w = 0;
        for (int i = 0; i < pairCount_; ++i)
        {
            const uint32_t key = keys_[cur_][i];
            if ((key >> 16) == slot || (key & 0xFFFF) == slot)
            {
                free_[freeCount_++] = pairSlot_[cur_][i];
                continue;
            }
            keys_[cur_][w] = key;
            pairSlot_[cur_][w++] = pairSlot_[cur_][i];
        }
        pairCount_ = static_cast<uint16_t>(w);
        for (int i = 0; i < sapCount_; ++i)
            if (sap_[i] == slot)
            {
                memmove(sap_ + i, sap_ + i + 1, sizeof(uint16_t) * (sapCount_ - i - 1));
                --sapCount_;
                break;
            }
        slots_[slot] = nullptr;
        while (slotEnd_ > 0 && !slots_[slotEnd_ - 1])
            --slotEnd_;
        b->world_ = nullptr;
        b->index_ = 0xFFFF;
        --count_;
    }

    bool PhysicsWorld::add(Joint *j)
    {
        join();
        if (!j || j->world_)
            return j && j->world_ == this;
        if (jointCount_ == jointCap_)
        {
            const int cap = jointCap_ ? jointCap_ * 2 : 8;
            if (!regrow(joints_, jointCount_, cap))
                return false;
            jointCap_ = static_cast<uint16_t>(cap);
        }
        joints_[jointCount_++] = j;
        j->world_ = this;
        j->link();
        j->a_->touch();
        j->b_->touch();
        return true;
    }

    void PhysicsWorld::remove(Joint *j)
    {
        join();
        if (!j || j->world_ != this)
            return;
        for (int i = 0; i < jointCount_; ++i)
            if (joints_[i] == j)
            {
                joints_[i] = joints_[--jointCount_];
                break;
            }
        j->unlink();
        j->world_ = nullptr;
        j->a_->touch();
        j->b_->touch();
    }

    void PhysicsWorld::add(Rope *r)
    {
        join();
        if (!r || r->world_)
            return;
        r->world_ = this;
        r->next_ = ropes_;
        ropes_ = r;
    }

    void PhysicsWorld::remove(Rope *r)
    {
        join();
        for (Rope **p = &ropes_; *p; p = &(*p)->next_)
            if (*p == r)
            {
                *p = r->next_;
                r->next_ = nullptr;
                r->world_ = nullptr;
                return;
            }
    }

    void PhysicsWorld::add(const StaticBoxes *boxes)
    {
        join();
        boxes_ = boxes;
        if (boxes_)
            const_cast<StaticBoxes *>(boxes_)->build();
    }

    int PhysicsWorld::lookCount() const
    {
        int n = slotEnd_;
        for (const Rope *r = ropes_; r; r = r->next_)
            n += r->lookCount_;
        return n;
    }

    bool PhysicsWorld::look(int i, Copy &out) const
    {
        if (i < slotEnd_)
        {
            const Body *b = slots_[i];
            if (!b || !b->look_)
                return false;
            const Body::Look &l = *b->look_;
            out.mesh = l.mesh;
            out.position = l.position;
            out.rotation = l.rotation;
            out.scale = l.scale;
            out.color = l.color;
            return true;
        }
        i -= slotEnd_;
        for (const Rope *r = ropes_; r; r = r->next_)
        {
            if (i >= r->lookCount_)
            {
                i -= r->lookCount_;
                continue;
            }
            out.mesh = r->mesh_;
            out.position = r->look_[i].position;
            out.rotation = r->look_[i].rotation;
            out.scale = Vector3(1.0f, 1.0f, 1.0f);
            out.color = r->color_;
            return true;
        }
        return false;
    }

    bool PhysicsWorld::queueMove(Body *b, const Vector3 &p, const Quaternion &q)
    {
        for (int i = 0; i < moveCount_; ++i)
            if (moves_[i].body == b)
            {
                moves_[i].position = p;
                moves_[i].rotation = q;
                return true;
            }
        if (moveCount_ == moveCap_)
        {
            if (moveCap_ >= 128 || !regrow(moves_, moveCount_, moveCap_ ? moveCap_ * 2 : 4))
                return false;
            moveCap_ = static_cast<uint8_t>(moveCap_ ? moveCap_ * 2 : 4);
        }
        moves_[moveCount_++] = {b, p, q};
        return true;
    }

    void PhysicsWorld::update(float dt)
    {
        join();
        const int moves = moveCount_;
        moveCount_ = 0;
        for (int i = 0; i < moves; ++i)
            moves_[i].body->moveTo(moves_[i].position, moves_[i].rotation);
        dispatch();
        syncMeshes();
        if (!(dt > 0.0f))
            return;
        acc_ += dt > 0.25f ? 0.25f : dt;
        int n = static_cast<int>(acc_ / h_);
        if (n > cfg::kMaxBatch)
        {
            n = cfg::kMaxBatch;
            acc_ = h_ * n;
        }
        acc_ -= h_ * n;
        if (n <= 0)
            return;
        const float span = h_ * n;
        for (int i = 0; i < sapCount_; ++i)
        {
            Body &b = *slots_[sap_[i]];
            if (b.type_ != BodyType::Kinematic || !(b.flags_ & Body::kMoveTo))
                continue;
            b.flags_ = static_cast<uint8_t>((b.flags_ & ~Body::kMoveTo) | Body::kTarget);
            b.v_ = (b.target_ - b.c_) * (1.0f / span);
            Quaternion d = b.targetQ_ * b.q_.conjugate();
            if (d.w < 0.0f)
                d = Quaternion(-d.x, -d.y, -d.z, -d.w);
            const float s = sqrtf(d.x * d.x + d.y * d.y + d.z * d.z);
            const float ang = 2.0f * atan2f(s, d.w);
            b.w_ = s > 1e-7f ? Vector3(d.x, d.y, d.z) * (ang / (s * span)) : Vector3();
            b.touch();
        }
#if PIP3D_TARGET_ESP32
        if (!taskTried_)
            reserve(0);
        if (task_.valid())
        {
            __sync_fetch_and_add(&g_physicsBusy, 1);
            pending_ = static_cast<uint8_t>(n);
            __sync_synchronize();
            task_.notify();
            return;
        }
#endif
        runSteps(n);
    }

    void PhysicsWorld::taskEntry(void *self)
    {
        PhysicsWorld *w = static_cast<PhysicsWorld *>(self);
        for (;;)
        {
            detail::os::waitNotify();
            __sync_synchronize();
            const int n = w->pending_;
            if (!n)
                continue;
            w->runSteps(n);
            __sync_synchronize();
            w->pending_ = 0;
#if PIP3D_TARGET_ESP32
            __sync_fetch_and_sub(&g_physicsBusy, 1);
#endif
        }
    }

    void PhysicsWorld::runSteps(int n)
    {
        const uint64_t t0 = static_cast<uint64_t>(getSystemMicros());
        for (int i = 0; i < n; ++i)
            step();
        for (int i = 0; i < sapCount_; ++i)
        {
            Body &b = *slots_[sap_[i]];
            b.force_ = Vector3();
            b.torque_ = Vector3();
            if (b.flags_ & Body::kTarget)
            {
                b.flags_ &= ~Body::kTarget;
                b.c_ = b.target_;
                b.q_ = b.targetQ_;
                b.v_ = Vector3();
                b.w_ = Vector3();
            }
        }
        stats_.stepUs = static_cast<uint32_t>((static_cast<uint64_t>(getSystemMicros()) - t0) / n);
        stats_.collideUs = collideUs_ / n;
        stats_.solveUs = solveUs_ / n;
        collideUs_ = solveUs_ = 0;
        stats_.steps = static_cast<uint16_t>(n);
    }

    void Body::pose(Vector3 &position, Quaternion &rotation) const
    {
        PIP3D_PHYS_SYNC();
        const float a = world_ ? world_->acc_ / world_->h_ : 1.0f;
        const Vector3 c = pc_ + (c_ - pc_) * a;
        rotation = nlerp(pq_, q_, a);
        position = c - rotation.rotate(comOffset());
    }

    void PhysicsWorld::syncMeshes()
    {
        for (int i = 0; i < sapCount_; ++i)
        {
            Body &b = *slots_[sap_[i]];
            if (!(b.mesh_ || b.look_) || !(Phys::moving(b) || (b.flags_ & Body::kTouched)))
                continue;
            b.flags_ &= ~Body::kTouched;
            Vector3 p;
            Quaternion q;
            b.pose(p, q);
            if (b.mesh_)
            {
                b.mesh_->setPosition(p);
                b.mesh_->setRotation(q);
            }
            if (b.look_)
            {
                b.look_->position = p;
                b.look_->rotation = q;
            }
        }
        for (Rope *r = ropes_; r; r = r->next_)
            r->place();
    }

    void PhysicsWorld::dispatch()
    {
        if (onHit_)
            for (int i = 0; i < hitCount_; ++i)
                onHit_(hits_[i]);
        if (onTrigger_)
            for (int i = 0; i < trigCount_; ++i)
                onTrigger_(trigs_[i].trigger, trigs_[i].other, trigs_[i].enter);
        hitCount_ = trigCount_ = 0;
    }

    bool PhysicsWorld::moreContacts()
    {
        const int cap = manCap_ + Phys::kBlock;
        Manifold *blk = cap <= 0x7FF0 ? static_cast<Manifold *>(memAlloc(sizeof(Manifold) * Phys::kBlock, 4)) : nullptr;
        if (!blk || !regrow(blocks_, manCap_ / Phys::kBlock, cap / Phys::kBlock) || !regrow(free_, freeCount_, cap))
        {
            memFree(blk);
            if (!(warned_ & 1))
                LOGW(::pip3D::LOG_MODULE_PHYSICS, "PhysicsWorld: out of memory for contacts (%d pairs)", int(manCap_));
            warned_ |= 1;
            return false;
        }
        blocks_[manCap_ / Phys::kBlock] = blk;
        for (int k = cap - 1; k >= manCap_; --k)
            free_[freeCount_++] = static_cast<uint16_t>(k);
        manCap_ = static_cast<uint16_t>(cap);
        return true;
    }

    void PhysicsWorld::reserve(int pairs)
    {
        while (manCap_ < pairs && moreContacts())
        {
        }
        const int keys = pairs * 2 + 24;
        if (pairCap_ < keys)
        {
            int cap = pairCap_ ? pairCap_ : 32;
            while (cap < keys)
                cap *= 2;
            if (regrow(keys_[cur_], pairCount_, cap) && regrow(keys_[cur_ ^ 1], 0, cap) && regrow(pairSlot_[cur_], pairCount_, cap) &&
                regrow(pairSlot_[cur_ ^ 1], 0, cap))
                pairCap_ = static_cast<uint16_t>(cap);
        }
#if PIP3D_TARGET_ESP32
        if (!taskTried_)
        {
            taskTried_ = true;
            task_.start(&PhysicsWorld::taskEntry, this, "Pip3DPhys", 9216, 6, 0);
        }
#endif
    }

    void PhysicsWorld::draw() const
    {
#if PIP3D_ENABLE_GIZMOS
        join();
        for (int i = 0; i < sapCount_; ++i)
        {
            const Body &b = *slots_[sap_[i]];
            const uint16_t col = b.type_ == BodyType::Static      ? RED
                                 : b.type_ == BodyType::Kinematic ? YELLOW
                                 : (b.flags_ & Body::kAsleep)     ? GRAY
                                                                  : GREEN;
            if (b.shape_ == Shape::Sphere)
                DBG_SPHERE(b.c_, b.radius_, col, DEBUG_CATEGORY_PHYSICS);
            else if (b.shape_ == Shape::Capsule)
            {
                const Vector3 ax = b.q_.rotate(Vector3(0.0f, b.half_.y - b.radius_, 0.0f));
                DBG_CAPSULE(b.c_ - ax, b.c_ + ax, b.radius_, col, DEBUG_CATEGORY_PHYSICS);
            }
            else if (b.shape_ == Shape::Box)
                DBG_OBB(b.c_, b.half_, b.q_, col, DEBUG_CATEGORY_PHYSICS);
            else
            {
                ShapeRef s;
                s.set(b);
                Poly p;
                Phys::poly(s, p);
                for (int e = 0; e < p.ne; ++e)
                    DBG_LINE(b.c_ + b.q_.rotate(p.v[p.e[e].v0]), b.c_ + b.q_.rotate(p.v[p.e[e].v1]), col, DEBUG_CATEGORY_PHYSICS);
            }
        }
        for (int i = 0; i < pairCount_; ++i)
        {
            const Manifold &m = Phys::man(*this, pairSlot_[cur_][i]);
            for (int k = 0; k < m.count; ++k)
            {
                const Vector3 p = slots_[m.a]->c_ + m.p[k].rA;
                DBG_ARROW(p, m.n, 0.12f, 0.025f, YELLOW, DEBUG_CATEGORY_PHYSICS);
            }
        }
        for (int i = 0; i < jointCount_; ++i)
        {
            const Joint &j = *joints_[i];
            DBG_LINE(j.a_->c_, j.a_->c_ + j.a_->q_.rotate(j.la_), CYAN, DEBUG_CATEGORY_PHYSICS);
            DBG_LINE(j.b_->c_, j.b_->c_ + j.b_->q_.rotate(j.lb_), CYAN, DEBUG_CATEGORY_PHYSICS);
        }
        for (const Rope *r = ropes_; r; r = r->next_)
            for (int k = r->first_; k + 1 < r->n_; ++k)
                DBG_LINE(r->x_[k], r->x_[k + 1], ORANGE, DEBUG_CATEGORY_PHYSICS);
#endif
    }
}
