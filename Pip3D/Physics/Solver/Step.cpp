#include <algorithm>

#include <cfloat>
#include <cstring>

#include "Physics/Shared.hpp"
#include "Physics/Collision/StaticBoxes.hpp"
#include "Core/Mem.hpp"
#include "Core/Timing.hpp"

namespace pip3D
{
    using namespace detail;
    void PhysicsWorld::step()
    {
        for (int i = 0; i < sapCount_; ++i)
        {
            Body &b = *slots_[sap_[i]];
            if (Phys::moving(b))
            {
                b.pc_ = b.c_;
                b.pq_ = b.q_;
            }
        }
        const uint64_t t0 = static_cast<uint64_t>(getSystemMicros());
        broadphase();
        narrowphase();
        const uint64_t t1 = static_cast<uint64_t>(getSystemMicros());
        islands();
        solve();
        const uint64_t t2 = static_cast<uint64_t>(getSystemMicros());
        finish();
        collideUs_ += static_cast<uint32_t>(t1 - t0);
        solveUs_ += static_cast<uint32_t>(t2 - t1);
    }

    void PhysicsWorld::broadphase()
    {
        const float h = h_;
        for (int i = 0; i < sapCount_; ++i)
        {
            Body &b = *slots_[sap_[i]];
            if (!Phys::moving(b))
                continue;
            AABB box = shapeBounds(ShapeRef{b.c_, b.q_, b.half_, b.radius_, b.hull_, b.shape_});
            const float m = 0.5f * cfg::kSpeculative + cfg::kFat + fastSqrt(b.v_.dot(b.v_)) * h;
            box.min -= Vector3(m, m, m);
            box.max += Vector3(m, m, m);
            b.box_ = box;
        }
        for (int i = 1; i < sapCount_; ++i)
        {
            const uint16_t id = sap_[i];
            const float x = slots_[id]->box_.min.x;
            int j = i - 1;
            while (j >= 0 && slots_[sap_[j]]->box_.min.x > x)
            {
                sap_[j + 1] = sap_[j];
                --j;
            }
            sap_[j + 1] = id;
        }

        const int nx = cur_ ^ 1;
        int n = 0;
        auto push = [&](uint32_t key) -> bool {
            if (n == pairCap_)
            {
                const int cap = pairCap_ ? pairCap_ * 2 : 32;
                if (cap > 0xFFFF || !regrow(keys_[0], cur_ == 0 ? pairCount_ : n, cap) || !regrow(keys_[1], cur_ == 1 ? pairCount_ : n, cap) ||
                    !regrow(pairSlot_[0], cur_ == 0 ? pairCount_ : n, cap) || !regrow(pairSlot_[1], cur_ == 1 ? pairCount_ : n, cap))
                    return false;
                pairCap_ = static_cast<uint16_t>(cap);
            }
            keys_[nx][n++] = key;
            return true;
        };

        for (int i = 0; i < sapCount_; ++i)
        {
            const uint16_t ia = sap_[i];
            Body &A = *slots_[ia];
            const AABB &ba = A.box_;
            for (int j = i + 1; j < sapCount_; ++j)
            {
                const uint16_t ib = sap_[j];
                Body &B = *slots_[ib];
                const AABB &bb = B.box_;
                if (bb.min.x > ba.max.x)
                    break;
                if (bb.min.y > ba.max.y || bb.max.y < ba.min.y || bb.min.z > ba.max.z || bb.max.z < ba.min.z)
                    continue;
                const bool dynA = A.type_ == BodyType::Dynamic, dynB = B.type_ == BodyType::Dynamic;
                const bool trig = (A.flags_ | B.flags_) & Body::kTrigger;
                if (!(dynA || dynB) && !(trig && (A.type_ != BodyType::Static || B.type_ != BodyType::Static)))
                    continue;
                if (!(A.mask_ & (1u << B.layer_)) || !(B.mask_ & (1u << A.layer_)))
                    continue;
                if (!Phys::moving(A) && !Phys::moving(B) && !dynA && !dynB)
                    continue;
                bool joined = false;
                for (Joint *jt = A.joints_; jt && !joined; jt = (jt->a_ == &A) ? jt->nextA_ : jt->nextB_)
                    joined = !(jt->flags_ & Joint::kCollide) && ((jt->a_ == &A && jt->b_ == &B) || (jt->a_ == &B && jt->b_ == &A));
                if (joined)
                    continue;
                const uint32_t lo = ia < ib ? ia : ib, hi = ia < ib ? ib : ia;
                if (!push((lo << 16) | hi))
                    break;
            }
        }
        if (boxes_)
            for (int i = 0; i < sapCount_; ++i)
            {
                const uint16_t ia = sap_[i];
                Body &A = *slots_[ia];
                if (A.type_ != BodyType::Dynamic && !((A.flags_ & Body::kTrigger) && A.type_ == BodyType::Kinematic))
                    continue;
                if (!(A.mask_ & 1u))
                    continue;
                boxes_->query(A.box_, [&](int bi) { push((static_cast<uint32_t>(ia) << 16) | cfg::kBoxFlag | static_cast<uint32_t>(bi)); });
            }
        std::sort(keys_[nx], keys_[nx] + n);
        stats_.pairs = static_cast<uint16_t>(n);
        newPairs_ = static_cast<uint16_t>(n);
    }

    void PhysicsWorld::narrowphase()
    {
        const int nx = cur_ ^ 1;
        const uint32_t *oldKey = keys_[cur_];
        const uint16_t *oldSlot = pairSlot_[cur_];
        uint32_t *newKey = keys_[nx];
        uint16_t *newSlot = pairSlot_[nx];
        int io = 0, w = 0, contacts = 0;
        const float h = h_;

        auto release = [&](uint16_t slot) {
            Manifold &m = Phys::man(*this, slot);
            if ((m.flags & kManInside) && trigCount_ < kEvents)
            {
                Body *a = slots_[m.a];
                Body *b = (m.b & cfg::kBoxFlag) ? nullptr : slots_[m.b];
                if (a && b)
                {
                    const bool aTrig = a->flags_ & Body::kTrigger;
                    trigs_[trigCount_++] = {aTrig ? a : b, aTrig ? b : a, false};
                }
            }
            free_[freeCount_++] = slot;
        };

        auto fill = [&](uint32_t key, uint16_t slot) -> bool {
            Manifold &m = Phys::man(*this, slot);
            m.a = static_cast<uint16_t>(key >> 16);
            m.b = static_cast<uint16_t>(key & 0xFFFF);
            Body &A = *slots_[m.a];
            const bool isBox = m.b & cfg::kBoxFlag;
            Body &B = isBox ? Phys::ground() : *slots_[m.b];
            const bool movA = Phys::moving(A), movB = !isBox && Phys::moving(B);
            if (!movA && !movB)
            {
                m.flags &= ~kManActive;
                contacts += m.count;
                return true;
            }
            if ((A.type_ == BodyType::Kinematic && movA && (B.flags_ & Body::kAsleep) && !isBox) ||
                (B.type_ == BodyType::Kinematic && movB && (A.flags_ & Body::kAsleep)))
            {
                A.touch();
                if (!isBox)
                    B.touch();
            }
            ShapeRef sa, sb;
            sa.set(A);
            if (isBox)
            {
                const AABB bx = boxes_->box(m.b & ~cfg::kBoxFlag);
                sb.box((bx.min + bx.max) * 0.5f, (bx.max - bx.min) * 0.5f);
            }
            else
                sb.set(B);
            float mg = cfg::kSpeculative + (fastSqrt(A.v_.dot(A.v_)) + fastSqrt(B.v_.dot(B.v_))) * h;
            mg = mg > 1.0f ? 1.0f : mg;
            Contact c;
            const bool trig = (A.flags_ | B.flags_) & Body::kTrigger;
            const bool hit = collide(sa, sb, trig ? 0.0f : mg, c, &m.cache);
            if (trig)
            {
                bool inside = false;
                for (int k = 0; k < c.count; ++k)
                    inside |= c.sep[k] < 0.0f;
                inside &= hit;
                if (inside != bool(m.flags & kManInside) && !isBox && trigCount_ < kEvents)
                {
                    const bool aTrig = A.flags_ & Body::kTrigger;
                    trigs_[trigCount_++] = {aTrig ? &A : &B, aTrig ? &B : &A, inside};
                }
                m.flags = static_cast<uint8_t>(kManTrigger | (inside ? kManInside : 0));
                m.count = 0;
                return true;
            }
            const bool was = m.count > 0;
            if (!hit)
                return false;
            Point old[4];
            const int oldCount = m.count;
            const bool keep = was && m.n.dot(c.n) > 0.95f;
            for (int k = 0; k < oldCount; ++k)
                old[k] = m.p[k];
            m.n = c.n;
            m.count = static_cast<uint8_t>(c.count);
            for (int k = 0; k < c.count; ++k)
            {
                Point &p = m.p[k];
                p.id = c.id[k];
                p.rA = c.p[k] - A.c_;
                p.rB = c.p[k] - B.c_;
                p.base = c.sep[k] - (p.rB - p.rA).dot(c.n);
                p.pn = p.pt1 = p.pt2 = 0.0f;
                if (keep)
                    for (int q = 0; q < oldCount; ++q)
                        if (old[q].id == p.id)
                        {
                            p.pn = old[q].pn;
                            p.pt1 = old[q].pt1;
                            p.pt2 = old[q].pt2;
                            break;
                        }
            }
            m.friction = fastSqrt(A.friction_ * (isBox ? 0.8f : B.friction_));
            m.bounce = A.bounce_ > B.bounce_ ? A.bounce_ : B.bounce_;
            const bool stat = A.invMass_ <= 0.0f || B.invMass_ <= 0.0f;
            m.flags = static_cast<uint8_t>(kManActive | (stat ? kManStatic : 0) | (was ? kManLive : 0));
            contacts += m.count;
            return true;
        };
        auto fresh = [&](uint16_t &slot) -> bool {
            if (!freeCount_ && !moreContacts())
                return false;
            slot = free_[--freeCount_];
            Phys::man(*this, slot) = Manifold();
            return true;
        };
        auto victim = [&](bool fixed) -> int {
            for (int pass = 0; pass < (fixed ? 2 : 1); ++pass)
                for (int k = 0; k < w; ++k)
                {
                    const Manifold &v = Phys::man(*this, newSlot[k]);
                    const Body &va = *slots_[v.a];
                    const bool boxB = v.b & cfg::kBoxFlag;
                    if (pass == 0 ? (!Phys::moving(va) && (boxB || !Phys::moving(*slots_[v.b])))
                                  : (!boxB && va.type_ == BodyType::Dynamic && slots_[v.b]->type_ == BodyType::Dynamic))
                        return k;
                }
            return -1;
        };
        auto drop = [&](int k) {
            free_[freeCount_++] = newSlot[k];
            for (int i = k + 1; i < w; ++i)
            {
                newKey[i - 1] = newKey[i];
                newSlot[i - 1] = newSlot[i];
            }
            --w;
        };
        auto fixedPair = [&](uint32_t key) {
            const uint16_t a = static_cast<uint16_t>(key >> 16), b = static_cast<uint16_t>(key & 0xFFFF);
            return (b & cfg::kBoxFlag) || slots_[a]->type_ != BodyType::Dynamic || slots_[b]->type_ != BodyType::Dynamic;
        };

        constexpr int kLater = 8;
        uint32_t later[kLater];
        int nl = 0;
        for (int phase = 0; phase < 2; ++phase)
        {
            if (phase)
                while (io < pairCount_)
                    release(oldSlot[io++]);
            const int count = phase ? nl : newPairs_;
            for (int j = 0; j < count; ++j)
            {
                const uint32_t key = phase ? later[j] : newKey[j];
                uint16_t slot;
                if (phase)
                {
                    const int v = victim(true);
                    if (v < 0)
                        break;
                    drop(v);
                    if (!fresh(slot))
                        break;
                }
                else
                {
                    while (io < pairCount_ && oldKey[io] < key)
                        release(oldSlot[io++]);
                    if (io < pairCount_ && oldKey[io] == key)
                        slot = oldSlot[io++];
                    else if (!fresh(slot))
                    {
                        const int v = victim(false);
                        if (v < 0 || (drop(v), !fresh(slot)))
                        {
                            if (fixedPair(key) && nl < kLater)
                                later[nl++] = key;
                            continue;
                        }
                    }
                }
                if (!fill(key, slot))
                {
                    free_[freeCount_++] = slot;
                    continue;
                }
                int at = w++;
                while (phase && at > 0 && newKey[at - 1] > key)
                {
                    newKey[at] = newKey[at - 1];
                    newSlot[at] = newSlot[at - 1];
                    --at;
                }
                newKey[at] = key;
                newSlot[at] = slot;
            }
        }
        pairCount_ = static_cast<uint16_t>(w);
        cur_ = static_cast<uint8_t>(nx);
        stats_.contacts = static_cast<uint16_t>(contacts);
    }

    void PhysicsWorld::islands()
    {
        for (int i = 0; i < sapCount_; ++i)
            slots_[sap_[i]]->island_ = sap_[i];
        for (int i = 0; i < pairCount_; ++i)
        {
            const Manifold &m = Phys::man(*this, pairSlot_[cur_][i]);
            if (!m.count || (m.b & cfg::kBoxFlag))
                continue;
            if (slots_[m.a]->type_ == BodyType::Dynamic && slots_[m.b]->type_ == BodyType::Dynamic)
                Phys::unite(slots_, m.a, m.b);
        }
        for (int i = 0; i < jointCount_; ++i)
        {
            const Joint &j = *joints_[i];
            if (!(j.flags_ & Joint::kBroken) && j.a_->world_ == this && j.b_->world_ == this && j.a_->type_ == BodyType::Dynamic &&
                j.b_->type_ == BodyType::Dynamic)
                Phys::unite(slots_, j.a_->index_, j.b_->index_);
        }
        for (int i = 0; i < sapCount_; ++i)
        {
            Body &b = *slots_[sap_[i]];
            if (b.type_ != BodyType::Dynamic)
                continue;
            const uint16_t r = Phys::find(slots_, sap_[i]);
            Body &root = *slots_[r];
            if (&root == &b)
                continue;
            const bool asleepB = b.flags_ & Body::kAsleep, asleepR = root.flags_ & Body::kAsleep;
            if (asleepB != asleepR)
            {
                b.touch();
                root.touch();
            }
        }
        for (int i = 0; i < sapCount_; ++i)
        {
            Body &b = *slots_[sap_[i]];
            if (b.type_ != BodyType::Dynamic)
                continue;
            Body &root = *slots_[Phys::find(slots_, sap_[i])];
            if (!(root.flags_ & Body::kAsleep) && (b.flags_ & Body::kAsleep))
                b.touch();
        }
    }

    void PhysicsWorld::solve()
    {
        Step s;
        s.h = h_ / substeps_;
        s.inv = 1.0f / s.h;
        float hz = cfg::kContactHertz;
        const float cap = 0.25f * s.inv;
        hz = hz < cap ? hz : cap;
        s.contact = soft(hz, cfg::kContactZeta, s.h);
        s.still = soft(2.0f * hz, cfg::kContactZeta, s.h);
        s.joint = soft(2.0f * hz, cfg::kJointZeta, s.h);

        int awake = 0;
        for (int i = 0; i < sapCount_; ++i)
        {
            Body &b = *slots_[sap_[i]];
            b.dp_ = Vector3();
            b.dr_ = Vector3();
            if (Phys::moving(b))
            {
                Phys::inertia(b);
                awake += b.type_ == BodyType::Dynamic;
            }
        }
        stats_.awake = static_cast<uint16_t>(awake);
        Phys::prepare(*this, s);
        Joint *active[64];
        int na = 0;
        for (int i = 0; i < jointCount_ && na < 64; ++i)
        {
            Joint *j = joints_[i];
            if (!(j->flags_ & Joint::kBroken) && (Phys::moving(*j->a_) || Phys::moving(*j->b_)))
                active[na++] = j;
        }
        Rope *ropes[16];
        int nr = 0;
        for (Rope *r = ropes_; r && nr < 16; r = r->next_)
            if (Phys::ropeAwake(*this, *r))
                ropes[nr++] = r;
        const Vector3 g = gravity_;
        for (int sub = 0; sub < substeps_; ++sub)
        {
            for (int i = 0; i < sapCount_; ++i)
                Phys::integrateVelocity(*slots_[sap_[i]], g, s.h);
            for (int i = 0; i < na; ++i)
                active[i]->warm();
            Phys::warm(*this);
            for (int i = 0; i < na; ++i)
                active[i]->solve(s, true);
            Phys::solveContacts(*this, s, true);
            for (int i = 0; i < sapCount_; ++i)
            {
                Body &b = *slots_[sap_[i]];
                if (!Phys::moving(b))
                    continue;
                const Vector3 dx = b.v_ * s.h;
                b.c_ += dx;
                b.dp_ += dx;
                const Vector3 w = b.w_ * s.h;
                if (w.dot(w) > 1e-14f)
                {
                    b.dr_ += w;
                    const Quaternion &q = b.q_;
                    const Quaternion dq(w.x * 0.5f, w.y * 0.5f, w.z * 0.5f, 0.0f);
                    const Quaternion r = dq * q;
                    b.q_ = Quaternion(q.x + r.x, q.y + r.y, q.z + r.z, q.w + r.w);
                    b.q_.normalize();
                    if (b.type_ == BodyType::Dynamic)
                        Phys::inertia(b);
                }
            }
            for (int i = 0; i < nr; ++i)
                Phys::stepRope(*this, *ropes[i], s.h, sub == substeps_ - 1);
            for (int i = 0; i < na; ++i)
                active[i]->solve(s, false);
            Phys::solveContacts(*this, s, false);
        }
        Phys::restitution(*this);
        for (int i = 0; i < na; ++i)
        {
            Joint *j = active[i];
            j->force_ = j->impulse() * s.inv;
            if (j->breakForce_ > 0.0f && j->force_ > j->breakForce_)
            {
                j->flags_ |= Joint::kBroken;
                j->a_->touch();
                j->b_->touch();
            }
        }
    }

    void PhysicsWorld::finish()
    {
        const float h = h_;
        for (int i = 0; i < sapCount_; ++i)
        {
            Body &b = *slots_[sap_[i]];
            if (!Phys::moving(b))
                continue;
            if (b.type_ == BodyType::Kinematic)
            {
                if (b.v_.dot(b.v_) == 0.0f && b.w_.dot(b.w_) == 0.0f && !(b.flags_ & Body::kMoveTo))
                {
                    b.flags_ |= Body::kAsleep | Body::kTouched;
                    b.pc_ = b.c_;
                    b.pq_ = b.q_;
                }
                b.box_ = shapeBounds(ShapeRef{b.c_, b.q_, b.half_, b.radius_, b.hull_, b.shape_});
                continue;
            }
            const bool still = b.v_.dot(b.v_) < cfg::kSleepSpeedSq && b.w_.dot(b.w_) < cfg::kSleepSpinSq;
            b.sleepTime_ = still ? b.sleepTime_ + h : 0.0f;
            if (b.flags_ & Body::kNoSleep)
                b.sleepTime_ = 0.0f;
        }

        for (int i = 0; i < sapCount_; ++i)
        {
            Body &b = *slots_[sap_[i]];
            if (b.type_ != BodyType::Dynamic || (b.flags_ & Body::kAsleep))
                continue;
            const uint16_t r = Phys::find(slots_, sap_[i]);
            if (b.sleepTime_ < cfg::kSleepTime)
                slots_[r]->flags_ |= Body::kHold;
        }
        for (int i = 0; i < sapCount_; ++i)
        {
            Body &b = *slots_[sap_[i]];
            if (b.type_ != BodyType::Dynamic || (b.flags_ & Body::kAsleep))
                continue;
            const uint16_t r = Phys::find(slots_, sap_[i]);
            if (!(slots_[r]->flags_ & Body::kHold) && b.sleepTime_ >= cfg::kSleepTime)
            {
                b.flags_ |= Body::kAsleep | Body::kTouched;
                b.v_ = Vector3();
                b.w_ = Vector3();
                b.pc_ = b.c_;
                b.pq_ = b.q_;
            }
        }
        for (int i = 0; i < sapCount_; ++i)
        {
            Body &b = *slots_[sap_[i]];
            b.flags_ &= ~Body::kHold;
            if (b.type_ == BodyType::Dynamic && !(b.flags_ & Body::kAsleep))
                b.box_ = shapeBounds(ShapeRef{b.c_, b.q_, b.half_, b.radius_, b.hull_, b.shape_});
        }
        for (int i = 0; i < pairCount_; ++i)
        {
            Manifold &m = Phys::man(*this, pairSlot_[cur_][i]);
            if (!(m.flags & kManActive) || (m.flags & kManLive) || !m.count || hitCount_ >= kEvents)
                continue;
            float speed = 0.0f;
            Vector3 at;
            for (int k = 0; k < m.count; ++k)
                if (-m.p[k].relVel > speed)
                {
                    speed = -m.p[k].relVel;
                    at = slots_[m.a]->c_ + m.p[k].rA;
                }
            if (speed >= cfg::kHitSpeed)
                hits_[hitCount_++] = {slots_[m.a], (m.b & cfg::kBoxFlag) ? nullptr : slots_[m.b], at, m.n, speed};
        }
    }
}
