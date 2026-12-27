#include <cfloat>
#include <algorithm>
#include <initializer_list>

#include "Physics/Shared.hpp"

namespace pip3D
{
    using namespace detail;
    namespace
    {
        PIP3D_FORCE_INLINE float angMass(const float *iw, const Vector3 &r, const Vector3 &d)
        {
            const Vector3 rd = r.cross(d);
            return rd.dot(mulSym(iw, rd));
        }

        PIP3D_FORCE_INLINE Vector3 perp(const Vector3 &n)
        {
            Vector3 t = (n.x < 0.57f && n.x > -0.57f) ? Vector3(0.0f, -n.z, n.y) : Vector3(-n.y, n.x, 0.0f);
            t.normalize();
            return t;
        }

        void addRIR(float *K, const float *M, const Vector3 &r)
        {
            const Vector3 c0 = r.cross(mulSym(M, Vector3(0.0f, -r.z, r.y)));
            const Vector3 c1 = r.cross(mulSym(M, Vector3(r.z, 0.0f, -r.x)));
            const Vector3 c2 = r.cross(mulSym(M, Vector3(-r.y, r.x, 0.0f)));
            K[0] += c0.x;
            K[1] += c1.y;
            K[2] += c2.z;
            K[3] += c1.x;
            K[4] += c2.x;
            K[5] += c2.y;
        }

        PIP3D_FORCE_INLINE Vector3 rotErr(const Quaternion &qa, const Quaternion &rel, const Quaternion &qb)
        {
            Quaternion e = qb * (qa * rel).conjugate();
            if (e.w < 0.0f)
                e = Quaternion(-e.x, -e.y, -e.z, -e.w);
            return Vector3(e.x, e.y, e.z) * 2.0f;
        }
    }

    Vector3 Phys::cur(const Body &b, const Vector3 &r)
    {
        const Vector3 t = b.dr_.cross(r);
        return r + t + b.dr_.cross(t) * 0.5f;
    }

    void Phys::integrateVelocity(Body &b, const Vector3 &g, float h)
    {
        if (b.type_ != BodyType::Dynamic || (b.flags_ & Body::kAsleep))
            return;
        Vector3 v = b.v_ + (g * b.gravity_ + b.force_ * b.invMass_) * h;
        Vector3 w = b.w_ + mulSym(b.invIw_, b.torque_) * h;
        if (b.linDamp_ > 0.0f)
            v *= fastReciprocal(1.0f + h * b.linDamp_);
        if (b.angDamp_ > 0.0f)
            w *= fastReciprocal(1.0f + h * b.angDamp_);
        const float vv = v.dot(v), ww = w.dot(w);
        if (vv > cfg::kMaxSpeed * cfg::kMaxSpeed)
            v *= cfg::kMaxSpeed / sqrtf(vv);
        const float maxW = cfg::kMaxTurn / h;
        if (ww > maxW * maxW)
            w *= maxW / sqrtf(ww);
        b.v_ = v;
        b.w_ = w;
    }

    Body &Phys::bodyOf(PhysicsWorld &w, uint16_t i) { return (i & cfg::kBoxFlag) ? ground() : *w.slots_[i]; }

    void Phys::prepare(PhysicsWorld &w, const Step &s)
    {
        (void)s;
        for (int i = 0; i < w.pairCount_; ++i)
        {
            Manifold &m = man(w, w.pairSlot_[w.cur_][i]);
            if (!(m.flags & kManActive))
                continue;
            Body &A = *w.slots_[m.a];
            Body &B = Phys::bodyOf(w, m.b);
            const float mA = A.invMass_, mB = B.invMass_;
            const Vector3 n = m.n;
            m.t1 = perp(n);
            const Vector3 t2 = n.cross(m.t1);
            for (int k = 0; k < m.count; ++k)
            {
                Point &p = m.p[k];
                const float kn = mA + mB + angMass(A.invIw_, p.rA, n) + angMass(B.invIw_, p.rB, n);
                const float kt = mA + mB + 0.5f * (angMass(A.invIw_, p.rA, m.t1) + angMass(B.invIw_, p.rB, m.t1) + angMass(A.invIw_, p.rA, t2) + angMass(B.invIw_, p.rB, t2));
                float rn, rt;
                fastReciprocal2(kn > 0.0f ? kn : 1.0f, kt > 0.0f ? kt : 1.0f, rn, rt);
                p.mn = kn > 0.0f ? rn : 0.0f;
                p.mt = kt > 0.0f ? rt : 0.0f;
                const Vector3 dv = B.v_ + B.w_.cross(p.rB) - A.v_ - A.w_.cross(p.rA);
                p.relVel = dv.dot(n);
                p.maxPn = 0.0f;
            }
        }
    }

    void Phys::apply(Body &A, Body &B, const Vector3 &rA, const Vector3 &rB, const Vector3 &P)
    {
        if (A.invMass_ > 0.0f)
        {
            A.v_ -= P * A.invMass_;
            A.w_ -= mulSym(A.invIw_, rA.cross(P));
        }
        if (B.invMass_ > 0.0f)
        {
            B.v_ += P * B.invMass_;
            B.w_ += mulSym(B.invIw_, rB.cross(P));
        }
    }

    struct Phys::Pair
    {
        Body &A, &B;
        Vector3 vA, wA, vB, wB;
        const float mA, mB;
        const float *iA, *iB;
        const bool moveA, moveB;
        Pair(Body &a, Body &b)
            : A(a), B(b), vA(a.v_), wA(a.w_), vB(b.v_), wB(b.w_), mA(a.invMass_), mB(b.invMass_), iA(a.invIw_), iB(b.invIw_),
              moveA(a.invMass_ > 0.0f), moveB(b.invMass_ > 0.0f)
        {
        }
        ~Pair()
        {
            if (moveA)
            {
                A.v_ = vA;
                A.w_ = wA;
            }
            if (moveB)
            {
                B.v_ = vB;
                B.w_ = wB;
            }
        }
        PIP3D_FORCE_INLINE Vector3 dv(const Point &p) const { return vB + wB.cross(p.rB) - vA - wA.cross(p.rA); }
        PIP3D_FORCE_INLINE void push(const Point &p, const Vector3 &P)
        {
            if (moveA)
            {
                vA -= P * mA;
                wA -= mulSym(iA, p.rA.cross(P));
            }
            if (moveB)
            {
                vB += P * mB;
                wB += mulSym(iB, p.rB.cross(P));
            }
        }
    };

    void Phys::warm(PhysicsWorld &w)
    {
        for (int i = 0; i < w.pairCount_; ++i)
        {
            Manifold &m = man(w, w.pairSlot_[w.cur_][i]);
            if (!(m.flags & kManActive))
                continue;
            Pair q(*w.slots_[m.a], bodyOf(w, m.b));
            const Vector3 t2 = m.n.cross(m.t1);
            for (int k = 0; k < m.count; ++k)
            {
                const Point &p = m.p[k];
                q.push(p, m.n * p.pn + m.t1 * p.pt1 + t2 * p.pt2);
            }
        }
    }

    void Phys::solveContacts(PhysicsWorld &w, const Step &s, bool bias)
    {
        for (int i = 0; i < w.pairCount_; ++i)
        {
            Manifold &m = man(w, w.pairSlot_[w.cur_][i]);
            if (!(m.flags & kManActive))
                continue;
            Pair q(*w.slots_[m.a], bodyOf(w, m.b));
            const Softness &soft = (m.flags & kManStatic) ? s.still : s.contact;
            const Vector3 n = m.n, t1 = m.t1, t2 = n.cross(t1);
            const Vector3 dp = q.B.dp_ - q.A.dp_;
            for (int k = 0; k < m.count; ++k)
            {
                Point &p = m.p[k];
                const Vector3 d = dp + cur(q.B, p.rB) - cur(q.A, p.rA);
                const float sep = d.dot(n) + p.base;
                float vb = 0.0f, ms = 1.0f, is = 0.0f;
                if (sep > 0.0f)
                    vb = sep * s.inv;
                else if (bias)
                {
                    vb = soft.bias * sep;
                    vb = vb < -cfg::kPushout ? -cfg::kPushout : vb;
                    ms = soft.mass;
                    is = soft.impulse;
                }
                const float vn = q.dv(p).dot(n);
                const float np = p.pn - p.mn * ms * (vn + vb) - is * p.pn;
                const float clamped = np > 0.0f ? np : 0.0f;
                const float imp = clamped - p.pn;
                p.pn = clamped;
                p.maxPn = clamped > p.maxPn ? clamped : p.maxPn;
                q.push(p, n * imp);
            }
            const float mu = m.friction;
            for (int k = 0; k < m.count; ++k)
            {
                Point &p = m.p[k];
                const Vector3 dv = q.dv(p);
                float a1 = p.pt1 - p.mt * dv.dot(t1);
                float a2 = p.pt2 - p.mt * dv.dot(t2);
                const float lim = mu * p.pn;
                const float l2 = a1 * a1 + a2 * a2;
                if (l2 > lim * lim)
                {
                    const float sc = lim > 0.0f ? lim * fastInvSqrt(l2) : 0.0f;
                    a1 *= sc;
                    a2 *= sc;
                }
                const float d1 = a1 - p.pt1, d2 = a2 - p.pt2;
                p.pt1 = a1;
                p.pt2 = a2;
                q.push(p, t1 * d1 + t2 * d2);
            }
        }
    }

    void Phys::restitution(PhysicsWorld &w)
    {
        for (int i = 0; i < w.pairCount_; ++i)
        {
            Manifold &m = man(w, w.pairSlot_[w.cur_][i]);
            if (!(m.flags & kManActive) || m.bounce <= 0.0f)
                continue;
            Pair q(*w.slots_[m.a], bodyOf(w, m.b));
            for (int k = 0; k < m.count; ++k)
            {
                Point &p = m.p[k];
                if (p.relVel > -cfg::kBounceSpeed || p.maxPn <= 0.0f)
                    continue;
                float imp = -p.mn * (q.dv(p).dot(m.n) + m.bounce * p.relVel);
                const float np = p.pn + imp > 0.0f ? p.pn + imp : 0.0f;
                imp = np - p.pn;
                p.pn = np;
                q.push(p, m.n * imp);
            }
        }
    }

    Joint::Joint(Body *a, Body *b)
    {
        a_ = a ? a : &Phys::ground();
        b_ = b ? b : &Phys::ground();
    }

    Joint::~Joint()
    {
        if (world_)
            world_->remove(this);
    }

    void Joint::setCollide(bool collide)
    {
        PIP3D_PHYS_SYNC();
        flags_ = static_cast<uint8_t>(collide ? (flags_ | kCollide) : (flags_ & ~kCollide));
    }

    void Joint::anchor(const Vector3 &pivot)
    {
        la_ = a_->q_.conjugate().rotate(pivot - a_->c_);
        lb_ = b_->q_.conjugate().rotate(pivot - b_->c_);
    }

    Vector3 Joint::localAxis(const Body *b, const Vector3 &axis) const
    {
        Vector3 ax = axis;
        ax.normalize();
        if (ax.lengthSquared() < 0.5f)
            ax = Vector3(0.0f, 1.0f, 0.0f);
        return b->q_.conjugate().rotate(ax);
    }

    void Joint::link()
    {
        if (a_ != &Phys::ground())
        {
            nextA_ = a_->joints_;
            a_->joints_ = this;
        }
        if (b_ != a_ && b_ != &Phys::ground())
        {
            nextB_ = b_->joints_;
            b_->joints_ = this;
        }
    }

    void Joint::unlink()
    {
        for (Body *body : {a_, b_})
        {
            if (body == &Phys::ground())
                continue;
            Joint **pp = &body->joints_;
            while (*pp)
            {
                Joint *j = *pp;
                Joint **next = (j->a_ == body) ? &j->nextA_ : &j->nextB_;
                if (j == this)
                {
                    *pp = *next;
                    break;
                }
                pp = next;
            }
            if (a_ == b_)
                break;
        }
        nextA_ = nextB_ = nullptr;
    }

    void Phys::applyAng(Body &A, Body &B, const Vector3 &L)
    {
        if (A.invMass_ > 0.0f)
            A.w_ -= mulSym(A.invIw_, L);
        if (B.invMass_ > 0.0f)
            B.w_ += mulSym(B.invIw_, L);
    }

    void Phys::solvePoint(Body &A, Body &B, const Vector3 &la, const Vector3 &lb, Vector3 &acc, const Step &s, bool bias)
    {
        const Vector3 rA = A.q_.rotate(la), rB = B.q_.rotate(lb);
        const float m = A.invMass_ + B.invMass_;
        float K[6] = {m, m, m, 0.0f, 0.0f, 0.0f}, k[6];
        addRIR(K, A.invIw_, rA);
        addRIR(K, B.invIw_, rB);
        if (!invertSym(K, k))
            return;
        Vector3 vb;
        float ms = 1.0f, is = 0.0f;
        if (bias)
        {
            vb = ((B.c_ + rB) - (A.c_ + rA)) * s.joint.bias;
            ms = s.joint.mass;
            is = s.joint.impulse;
        }
        const Vector3 dv = B.v_ + B.w_.cross(rB) - A.v_ - A.w_.cross(rA);
        const Vector3 imp = mulSym(k, dv + vb) * -ms - acc * is;
        acc += imp;
        apply(A, B, rA, rB, imp);
    }

    void Phys::solveAngle3(Body &A, Body &B, const Quaternion &rel, Vector3 &acc, const Step &s, bool bias)
    {
        float K[6], k[6];
        for (int i = 0; i < 6; ++i)
            K[i] = A.invIw_[i] + B.invIw_[i];
        if (!invertSym(K, k))
            return;
        Vector3 vb;
        float ms = 1.0f, is = 0.0f;
        if (bias)
        {
            vb = rotErr(A.q_, rel, B.q_) * s.joint.bias;
            ms = s.joint.mass;
            is = s.joint.impulse;
        }
        const Vector3 imp = mulSym(k, B.w_ - A.w_ + vb) * -ms - acc * is;
        acc += imp;
        applyAng(A, B, imp);
    }

    namespace
    {
        float limitRow(float mass, float vel, float C, float &acc, const Step &s, bool bias)
        {
            float vb = 0.0f, m = 1.0f, ii = 0.0f;
            if (C > 0.0f)
                vb = C * s.inv;
            else if (bias)
            {
                vb = C * s.joint.bias;
                m = s.joint.mass;
                ii = s.joint.impulse;
            }
            float imp = -m * mass * (vel + vb) - ii * acc;
            const float n = acc + imp > 0.0f ? acc + imp : 0.0f;
            imp = n - acc;
            acc = n;
            return imp;
        }

        float springRow(float mass, float vel, float C, float &acc, float hz, float zeta, float h)
        {
            const Softness sp = soft(hz, zeta, h);
            const float imp = -mass * sp.mass * (vel + sp.bias * C) - sp.impulse * acc;
            acc += imp;
            return imp;
        }

        void solve2(const float *I, const Vector3 &b1, const Vector3 &b2, float v1, float v2, float ms, float is, float *acc, float &i1, float &i2)
        {
            const Vector3 u1 = mulSym(I, b1), u2 = mulSym(I, b2);
            const float k11 = b1.dot(u1), k22 = b2.dot(u2), k12 = b1.dot(u2);
            const float det = k11 * k22 - k12 * k12;
            if (det <= 1e-20f)
            {
                i1 = i2 = 0.0f;
                return;
            }
            const float inv = 1.0f / det;
            i1 = -ms * (k22 * v1 - k12 * v2) * inv - is * acc[0];
            i2 = -ms * (k11 * v2 - k12 * v1) * inv - is * acc[1];
            acc[0] += i1;
            acc[1] += i2;
        }
    }

    BallJoint::BallJoint(Body *a, Body *b, const Vector3 &pivot) : Joint(a, b) { anchor(pivot); }

    void BallJoint::warm() { Phys::apply(*a_, *b_, a_->q_.rotate(la_), b_->q_.rotate(lb_), p_); }
    void BallJoint::solve(const Step &s, bool bias) { Phys::solvePoint(*a_, *b_, la_, lb_, p_, s, bias); }

    HingeJoint::HingeJoint(Body *a, Body *b, const Vector3 &pivot, const Vector3 &axis) : Joint(a, b)
    {
        anchor(pivot);
        axA_ = localAxis(a_, axis);
        axB_ = localAxis(b_, axis);
        const Vector3 ref = perp(a_->q_.rotate(axA_));
        refA_ = a_->q_.conjugate().rotate(ref);
        refB_ = b_->q_.conjugate().rotate(ref);
    }

    void HingeJoint::setLimits(float minDeg, float maxDeg)
    {
        PIP3D_PHYS_SYNC();
        lower_ = (minDeg < maxDeg ? minDeg : maxDeg) * kDegToRad;
        upper_ = (minDeg < maxDeg ? maxDeg : minDeg) * kDegToRad;
        flags_ |= kLimit;
        a_->touch();
        b_->touch();
    }

    void HingeJoint::setMotor(float speedDeg, float maxTorque)
    {
        PIP3D_PHYS_SYNC();
        motor_ = speedDeg * kDegToRad;
        maxTorque_ = maxTorque;
        flags_ |= kMotor;
        a_->touch();
        b_->touch();
    }

    void HingeJoint::setSpring(float hertz, float damping)
    {
        PIP3D_PHYS_SYNC();
        hz_ = hertz;
        zeta_ = damping;
        flags_ |= kSpring;
        a_->touch();
        b_->touch();
    }

    void HingeJoint::clear()
    {
        PIP3D_PHYS_SYNC();
        flags_ &= ~(kLimit | kMotor | kSpring);
        pm_ = pl_ = pu_ = ps_ = 0.0f;
        a_->touch();
        b_->touch();
    }

    float Phys::hingeAngle(const Body &A, const Body &B, const Vector3 &axA, const Vector3 &refA, const Vector3 &refB)
    {
        const Vector3 ax = A.q_.rotate(axA);
        const Vector3 ra = A.q_.rotate(refA), rb = B.q_.rotate(refB);
        return atan2f(ra.cross(rb).dot(ax), ra.dot(rb));
    }

    float HingeJoint::angle() const
    {
        PIP3D_PHYS_SYNC();
        return Phys::hingeAngle(*a_, *b_, axA_, refA_, refB_) * kRadToDeg;
    }

    float HingeJoint::speed() const
    {
        PIP3D_PHYS_SYNC();
        return (b_->w_ - a_->w_).dot(a_->q_.rotate(axA_)) * kRadToDeg;
    }

    void HingeJoint::warm()
    {
        const Vector3 ax = a_->q_.rotate(axA_), b1 = a_->q_.rotate(refA_), b2 = ax.cross(b1);
        Phys::apply(*a_, *b_, a_->q_.rotate(la_), b_->q_.rotate(lb_), p_);
        Phys::applyAng(*a_, *b_, b1 * pa_[0] + b2 * pa_[1] + ax * (pm_ + pl_ - pu_ + ps_));
    }

    void HingeJoint::solve(const Step &s, bool bias)
    {
        Body &A = *a_, &B = *b_;
        const Vector3 ax = A.q_.rotate(axA_), b1 = A.q_.rotate(refA_), b2 = ax.cross(b1);
        float I[6];
        for (int i = 0; i < 6; ++i)
            I[i] = A.invIw_[i] + B.invIw_[i];
        const float ka = ax.dot(mulSym(I, ax));
        if (ka > 0.0f && (flags_ & (kLimit | kMotor | kSpring)))
        {
            const float mass = 1.0f / ka;
            const float ang = Phys::hingeAngle(A, B, axA_, refA_, refB_);
            if ((flags_ & kSpring) && hz_ > 0.0f)
                Phys::applyAng(A, B, ax * springRow(mass, (B.w_ - A.w_).dot(ax), ang, ps_, hz_, zeta_, s.h));
            if (flags_ & kMotor)
            {
                const float lim = maxTorque_ * s.h, old = pm_;
                pm_ = clamp(pm_ - mass * ((B.w_ - A.w_).dot(ax) - motor_), -lim, lim);
                Phys::applyAng(A, B, ax * (pm_ - old));
            }
            if (flags_ & kLimit)
            {
                Phys::applyAng(A, B, ax * limitRow(mass, (B.w_ - A.w_).dot(ax), ang - lower_, pl_, s, bias));
                Phys::applyAng(A, B, ax * -limitRow(mass, -(B.w_ - A.w_).dot(ax), upper_ - ang, pu_, s, bias));
            }
        }
        {
            float c1 = 0.0f, c2 = 0.0f, ms = 1.0f, is = 0.0f;
            if (bias)
            {
                const Vector3 e = ax.cross(B.q_.rotate(axB_));
                c1 = e.dot(b1) * s.joint.bias;
                c2 = e.dot(b2) * s.joint.bias;
                ms = s.joint.mass;
                is = s.joint.impulse;
            }
            const Vector3 dw = B.w_ - A.w_;
            float i1, i2;
            solve2(I, b1, b2, dw.dot(b1) + c1, dw.dot(b2) + c2, ms, is, pa_, i1, i2);
            Phys::applyAng(A, B, b1 * i1 + b2 * i2);
        }
        Phys::solvePoint(A, B, la_, lb_, p_, s, bias);
    }

    SliderJoint::SliderJoint(Body *a, Body *b, const Vector3 &axis) : Joint(a, b)
    {
        anchor(b_->c_);
        axA_ = localAxis(a_, axis);
        refA_ = a_->q_.conjugate().rotate(perp(a_->q_.rotate(axA_)));
        rel_ = a_->q_.conjugate() * b_->q_;
    }

    void SliderJoint::setLimits(float min, float max)
    {
        PIP3D_PHYS_SYNC();
        lower_ = min < max ? min : max;
        upper_ = min < max ? max : min;
        flags_ |= kLimit;
        a_->touch();
        b_->touch();
    }

    void SliderJoint::setMotor(float speed, float maxForce)
    {
        PIP3D_PHYS_SYNC();
        motor_ = speed;
        maxForce_ = maxForce;
        flags_ |= kMotor;
        a_->touch();
        b_->touch();
    }

    void SliderJoint::setSpring(float hertz, float damping)
    {
        PIP3D_PHYS_SYNC();
        hz_ = hertz;
        zeta_ = damping;
        flags_ |= kSpring;
        a_->touch();
        b_->touch();
    }

    void SliderJoint::clear()
    {
        PIP3D_PHYS_SYNC();
        flags_ &= ~(kLimit | kMotor | kSpring);
        pm_ = pl_ = pu_ = ps_ = 0.0f;
        a_->touch();
        b_->touch();
    }

    float SliderJoint::offset() const
    {
        PIP3D_PHYS_SYNC();
        const Vector3 d = (b_->c_ + b_->q_.rotate(lb_)) - (a_->c_ + a_->q_.rotate(la_));
        return d.dot(a_->q_.rotate(axA_));
    }

    float SliderJoint::speed() const
    {
        PIP3D_PHYS_SYNC();
        return (b_->v_ - a_->v_).dot(a_->q_.rotate(axA_));
    }

    void SliderJoint::warm()
    {
        Body &A = *a_, &B = *b_;
        const Vector3 ax = A.q_.rotate(axA_), b1 = A.q_.rotate(refA_), b2 = ax.cross(b1);
        const Vector3 rB = B.q_.rotate(lb_);
        const Vector3 rA = B.c_ + rB - A.c_;
        Phys::apply(A, B, rA, rB, b1 * pl2_[0] + b2 * pl2_[1] + ax * (pm_ + pl_ - pu_ + ps_));
        Phys::applyAng(A, B, pa_);
    }

    void SliderJoint::solve(const Step &s, bool bias)
    {
        Body &A = *a_, &B = *b_;
        const Vector3 ax = A.q_.rotate(axA_), b1 = A.q_.rotate(refA_), b2 = ax.cross(b1);
        const Vector3 rB = B.q_.rotate(lb_);
        const Vector3 d = (B.c_ + rB) - (A.c_ + A.q_.rotate(la_));
        const Vector3 rA = B.c_ + rB - A.c_;
        const float mSum = A.invMass_ + B.invMass_;
        auto kk = [&](const Vector3 &u, const Vector3 &v) {
            return mSum * u.dot(v) + rA.cross(u).dot(mulSym(A.invIw_, rA.cross(v))) + rB.cross(u).dot(mulSym(B.invIw_, rB.cross(v)));
        };
        auto vel = [&](const Vector3 &u) { return (B.v_ + B.w_.cross(rB) - A.v_ - A.w_.cross(rA)).dot(u); };
        if (flags_ & (kLimit | kMotor | kSpring))
        {
            const float ka = kk(ax, ax);
            const float m = ka > 0.0f ? 1.0f / ka : 0.0f;
            const float off = d.dot(ax);
            if ((flags_ & kSpring) && hz_ > 0.0f)
                Phys::apply(A, B, rA, rB, ax * springRow(m, vel(ax), off, ps_, hz_, zeta_, s.h));
            if (flags_ & kMotor)
            {
                const float lim = maxForce_ * s.h, old = pm_;
                pm_ = clamp(pm_ - m * (vel(ax) - motor_), -lim, lim);
                Phys::apply(A, B, rA, rB, ax * (pm_ - old));
            }
            if (flags_ & kLimit)
            {
                Phys::apply(A, B, rA, rB, ax * limitRow(m, vel(ax), off - lower_, pl_, s, bias));
                Phys::apply(A, B, rA, rB, ax * -limitRow(m, -vel(ax), upper_ - off, pu_, s, bias));
            }
        }
        Phys::solveAngle3(A, B, rel_, pa_, s, bias);
        float c1 = 0.0f, c2 = 0.0f, ms = 1.0f, is = 0.0f;
        if (bias)
        {
            c1 = d.dot(b1) * s.joint.bias;
            c2 = d.dot(b2) * s.joint.bias;
            ms = s.joint.mass;
            is = s.joint.impulse;
        }
        const float k11 = kk(b1, b1), k22 = kk(b2, b2), k12 = kk(b1, b2);
        const float det = k11 * k22 - k12 * k12;
        if (det > 1e-20f)
        {
            const float v1 = vel(b1) + c1, v2 = vel(b2) + c2, inv = 1.0f / det;
            const float i1 = -ms * (k22 * v1 - k12 * v2) * inv - is * pl2_[0];
            const float i2 = -ms * (k11 * v2 - k12 * v1) * inv - is * pl2_[1];
            pl2_[0] += i1;
            pl2_[1] += i2;
            Phys::apply(A, B, rA, rB, b1 * i1 + b2 * i2);
        }
    }

    FixedJoint::FixedJoint(Body *a, Body *b) : Joint(a, b)
    {
        anchor((a_->c_ + b_->c_) * 0.5f);
        rel_ = a_->q_.conjugate() * b_->q_;
    }

    void FixedJoint::warm()
    {
        Phys::apply(*a_, *b_, a_->q_.rotate(la_), b_->q_.rotate(lb_), p_);
        Phys::applyAng(*a_, *b_, pa_);
    }

    void FixedJoint::solve(const Step &s, bool bias)
    {
        Phys::solveAngle3(*a_, *b_, rel_, pa_, s, bias);
        Phys::solvePoint(*a_, *b_, la_, lb_, p_, s, bias);
    }

    DistanceJoint::DistanceJoint(Body *a, Body *b, const Vector3 &pivotA, const Vector3 &pivotB) : Joint(a, b)
    {
        la_ = a_->q_.conjugate().rotate(pivotA - a_->c_);
        lb_ = b_->q_.conjugate().rotate(pivotB - b_->c_);
        rest_ = (pivotB - pivotA).length();
        min_ = max_ = rest_;
    }

    void DistanceJoint::setLength(float min, float max)
    {
        PIP3D_PHYS_SYNC();
        min_ = min < max ? min : max;
        max_ = min < max ? max : min;
        min_ = min_ < 0.0f ? 0.0f : min_;
        rest_ = rest_ < min_ ? min_ : (rest_ > max_ ? max_ : rest_);
        a_->touch();
        b_->touch();
    }

    void DistanceJoint::setSpring(float hertz, float damping)
    {
        PIP3D_PHYS_SYNC();
        hz_ = hertz;
        zeta_ = damping;
        flags_ = static_cast<uint8_t>(hertz > 0.0f ? (flags_ | kSpring) : (flags_ & ~kSpring));
        if (!(flags_ & kSpring))
            p_ = 0.0f;
        a_->touch();
        b_->touch();
    }

    float DistanceJoint::length() const
    {
        PIP3D_PHYS_SYNC();
        return ((b_->c_ + b_->q_.rotate(lb_)) - (a_->c_ + a_->q_.rotate(la_))).length();
    }

    void DistanceJoint::warm()
    {
        const Vector3 rA = a_->q_.rotate(la_), rB = b_->q_.rotate(lb_);
        Vector3 n = (b_->c_ + rB) - (a_->c_ + rA);
        n.normalize();
        Phys::apply(*a_, *b_, rA, rB, n * (p_ + pl_ - pu_));
    }

    void DistanceJoint::solve(const Step &s, bool bias)
    {
        Body &A = *a_, &B = *b_;
        const Vector3 rA = A.q_.rotate(la_), rB = B.q_.rotate(lb_);
        const Vector3 d = (B.c_ + rB) - (A.c_ + rA);
        const float len = d.length();
        const Vector3 n = len > 1e-6f ? d * (1.0f / len) : Vector3(0.0f, 1.0f, 0.0f);
        const float k = A.invMass_ + B.invMass_ + angMass(A.invIw_, rA, n) + angMass(B.invIw_, rB, n);
        if (k <= 0.0f)
            return;
        const float mass = 1.0f / k;
        auto vel = [&]() { return (B.v_ + B.w_.cross(rB) - A.v_ - A.w_.cross(rA)).dot(n); };
        if (max_ - min_ < 1e-4f && !(flags_ & kSpring))
        {
            float vb = 0.0f, ms = 1.0f, is = 0.0f;
            if (bias)
            {
                vb = (len - rest_) * s.joint.bias;
                ms = s.joint.mass;
                is = s.joint.impulse;
            }
            const float imp = -ms * mass * (vel() + vb) - is * p_;
            p_ += imp;
            Phys::apply(A, B, rA, rB, n * imp);
            return;
        }
        if ((flags_ & kSpring) && hz_ > 0.0f)
            Phys::apply(A, B, rA, rB, n * springRow(mass, vel(), len - rest_, p_, hz_, zeta_, s.h));
        Phys::apply(A, B, rA, rB, n * limitRow(mass, vel(), len - min_, pl_, s, bias));
        Phys::apply(A, B, rA, rB, n * -limitRow(mass, -vel(), max_ - len, pu_, s, bias));
    }

    float DistanceJoint::impulse() const
    {
        return absf(p_ + pl_ - pu_);
    }
}
