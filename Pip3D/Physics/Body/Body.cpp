#include "Physics/Shared.hpp"
#include "Core/Mem.hpp"

namespace pip3D
{
    namespace detail
    {
        bool invertSym(const float *m, float *out)
        {
            const float a = m[0], b = m[1], c = m[2], d = m[3], e = m[4], f = m[5];
            const float c00 = b * c - f * f;
            const float c01 = e * f - d * c;
            const float c02 = d * f - b * e;
            const float det = a * c00 + d * c01 + e * c02;
            if (fabsf(det) < 1e-20f)
            {
                for (int i = 0; i < 6; ++i)
                    out[i] = 0.0f;
                return false;
            }
            const float inv = 1.0f / det;
            out[0] = c00 * inv;
            out[1] = (a * c - e * e) * inv;
            out[2] = (a * b - d * d) * inv;
            out[3] = c01 * inv;
            out[4] = c02 * inv;
            out[5] = (d * e - a * f) * inv;
            return true;
        }

        static void rotateSym(const float *m, const Quaternion &q, float *out)
        {
            const Vector3 ex = q.rotate(Vector3(1.0f, 0.0f, 0.0f));
            const Vector3 ey = q.rotate(Vector3(0.0f, 1.0f, 0.0f));
            const Vector3 ez = q.rotate(Vector3(0.0f, 0.0f, 1.0f));
            const Vector3 c0 = ex * m[0] + ey * m[3] + ez * m[4];
            const Vector3 c1 = ex * m[3] + ey * m[1] + ez * m[5];
            const Vector3 c2 = ex * m[4] + ey * m[5] + ez * m[2];
            out[0] = c0.x * ex.x + c1.x * ey.x + c2.x * ez.x;
            out[1] = c0.y * ex.y + c1.y * ey.y + c2.y * ez.y;
            out[2] = c0.z * ex.z + c1.z * ey.z + c2.z * ez.z;
            out[3] = c0.x * ex.y + c1.x * ey.y + c2.x * ez.y;
            out[4] = c0.x * ex.z + c1.x * ey.z + c2.x * ez.z;
            out[5] = c0.y * ex.z + c1.y * ey.z + c2.y * ez.z;
        }

        void Phys::inertia(Body &b)
        {
            if (b.invMass_ <= 0.0f || (b.flags_ & Body::kNoRotate))
            {
                for (int i = 0; i < 6; ++i)
                    b.invIw_[i] = 0.0f;
                return;
            }
            rotateSym(b.invI_, b.q_, b.invIw_);
        }
    }

    using namespace detail;

    Body::Body(BodyType type) : type_(type)
    {
        updateMass();
        box_ = shapeBounds(ShapeRef{c_, q_, half_, radius_, hull_, shape_});
    }

    Body::Body(BodyType type, const Vector3 &position) : Body(type)
    {
        c_ = position;
        pc_ = position;
        box_ = shapeBounds(ShapeRef{c_, q_, half_, radius_, hull_, shape_});
    }

    Body::~Body()
    {
        if (world_)
            world_->remove(this);
        memFree(look_);
    }

    void Body::bind(Mesh *mesh, const Color &color, const Vector3 &scale)
    {
        PIP3D_PHYS_SYNC();
        if (!mesh)
        {
            memFree(look_);
            look_ = nullptr;
            return;
        }
        if (!look_ && !(look_ = static_cast<Look *>(memAlloc(sizeof(Look), 4))))
            return;
        look_->mesh = mesh;
        look_->color = color;
        look_->scale = scale;
        look_->rotation = q_;
        look_->position = c_ - q_.rotate(comOffset());
    }

    Vector3 Body::comOffset() const { return (hull_ && shape_ == Shape::Hull) ? hull_->center_ : Vector3(); }

    void Body::touch()
    {
        flags_ = static_cast<uint8_t>((flags_ & ~kAsleep) | kTouched);
        sleepTime_ = 0.0f;
    }

    static void reshape(Body &b, const Vector3 &oldOffset, const Vector3 &newOffset, Vector3 &c, const Quaternion &q)
    {
        (void)b;
        c += q.rotate(newOffset - oldOffset);
    }

    void Body::setBox(float sx, float sy, float sz)
    {
        PIP3D_PHYS_SYNC();
        const Vector3 off = comOffset();
        shape_ = Shape::Box;
        hull_ = nullptr;
        half_ = Vector3(fabsf(sx) * 0.5f, fabsf(sy) * 0.5f, fabsf(sz) * 0.5f);
        radius_ = half_.length();
        reshape(*this, off, comOffset(), c_, q_);
        updateMass();
    }

    void Body::setSphere(float r)
    {
        PIP3D_PHYS_SYNC();
        const Vector3 off = comOffset();
        shape_ = Shape::Sphere;
        hull_ = nullptr;
        radius_ = fabsf(r);
        half_ = Vector3(radius_, radius_, radius_);
        reshape(*this, off, comOffset(), c_, q_);
        updateMass();
    }

    void Body::setCapsule(float r, float height)
    {
        PIP3D_PHYS_SYNC();
        const Vector3 off = comOffset();
        shape_ = Shape::Capsule;
        hull_ = nullptr;
        radius_ = fabsf(r);
        const float hh = fabsf(height) * 0.5f;
        half_ = Vector3(radius_, hh > radius_ ? hh : radius_, radius_);
        reshape(*this, off, comOffset(), c_, q_);
        updateMass();
    }

    void Body::setCylinder(float r, float height)
    {
        const Hull *h = cylinderHull(fabsf(r), fabsf(height));
        if (!h || !h->valid())
            return;
        setHull(h);
        shape_ = Shape::Cylinder;
        radius_ = fabsf(r);
        updateMass();
    }

    void Body::setHull(const Hull *hull)
    {
        PIP3D_PHYS_SYNC();
        if (!hull || !hull->valid())
            return;
        const Vector3 off = comOffset();
        shape_ = Shape::Hull;
        hull_ = hull;
        half_ = hull->boxH_;
        radius_ = hull->radius_;
        reshape(*this, off, comOffset(), c_, q_);
        updateMass();
    }

    Vector3 Body::size() const
    {
        switch (shape_)
        {
        case Shape::Sphere:
            return Vector3(radius_ * 2.0f, radius_ * 2.0f, radius_ * 2.0f);
        case Shape::Capsule:
            return Vector3(radius_ * 2.0f, half_.y * 2.0f, radius_ * 2.0f);
        default:
            return half_ * 2.0f;
        }
    }

    void Body::setType(BodyType t)
    {
        PIP3D_PHYS_SYNC();
        type_ = t;
        if (t != BodyType::Dynamic)
        {
            if (t == BodyType::Static)
            {
                v_ = Vector3();
                w_ = Vector3();
            }
            force_ = torque_ = Vector3();
        }
        updateMass();
        touch();
    }

    void Body::setMass(float kg)
    {
        PIP3D_PHYS_SYNC();
        mass_ = kg > 1e-6f ? kg : 1e-6f;
        updateMass();
    }

    void Body::lockRotation(bool lock)
    {
        PIP3D_PHYS_SYNC();
        flags_ = static_cast<uint8_t>(lock ? (flags_ | kNoRotate) : (flags_ & ~kNoRotate));
        if (lock)
            w_ = Vector3();
        updateMass();
    }

    void Body::updateMass()
    {
        if (type_ != BodyType::Dynamic)
        {
            invMass_ = 0.0f;
            for (int i = 0; i < 6; ++i)
                invI_[i] = 0.0f;
        }
        else
        {
            invMass_ = 1.0f / mass_;
            updateInertia();
        }
        Phys::inertia(*this);
        box_ = shapeBounds(ShapeRef{c_, q_, half_, radius_, hull_, shape_});
    }

    void Body::updateInertia()
    {
        float I[6] = {0, 0, 0, 0, 0, 0};
        const float m = mass_;
        switch (shape_)
        {
        case Shape::Sphere:
            I[0] = I[1] = I[2] = 0.4f * m * radius_ * radius_;
            break;
        case Shape::Box: {
            const Vector3 s = half_ * 2.0f;
            I[0] = m / 12.0f * (s.y * s.y + s.z * s.z);
            I[1] = m / 12.0f * (s.x * s.x + s.z * s.z);
            I[2] = m / 12.0f * (s.x * s.x + s.y * s.y);
            break;
        }
        case Shape::Capsule: {
            const float r = radius_, r2 = r * r, L = 2.0f * (half_.y - r);
            const float vc = kPi * r2 * L, vs = 4.0f / 3.0f * kPi * r2 * r;
            const float mc = m * vc / (vc + vs), ms = m - mc;
            const float axial = 0.5f * mc * r2 + 0.4f * ms * r2;
            const float side = mc * (0.25f * r2 + L * L / 12.0f) + ms * (0.4f * r2 + 0.375f * r * L + 0.25f * L * L);
            I[0] = I[2] = side;
            I[1] = axial;
            break;
        }
        default:
            if (hull_ && hull_->volume_ > 0.0f)
            {
                const float k = m / hull_->volume_;
                for (int i = 0; i < 6; ++i)
                    I[i] = hull_->inertia_[i] * k;
            }
            break;
        }
        if (flags_ & kNoRotate)
        {
            for (int i = 0; i < 6; ++i)
                invI_[i] = 0.0f;
            return;
        }
        invertSym(I, invI_);
    }

    void Body::setPosition(const Vector3 &p)
    {
        PIP3D_PHYS_SYNC();
        c_ = p + q_.rotate(comOffset());
        pc_ = c_;
        target_ = c_;
        flags_ &= ~kMoveTo;
        box_ = shapeBounds(ShapeRef{c_, q_, half_, radius_, hull_, shape_});
        touch();
    }

    Vector3 Body::position() const
    {
        PIP3D_PHYS_SYNC();
        return c_ - q_.rotate(comOffset());
    }

    void Body::setRotation(const Quaternion &q)
    {
        PIP3D_PHYS_SYNC();
        const Vector3 origin = c_ - q_.rotate(comOffset());
        q_ = q;
        q_.normalize();
        pq_ = q_;
        targetQ_ = q_;
        c_ = origin + q_.rotate(comOffset());
        pc_ = c_;
        Phys::inertia(*this);
        box_ = shapeBounds(ShapeRef{c_, q_, half_, radius_, hull_, shape_});
        touch();
    }

    void Body::setEuler(float pitchDeg, float yawDeg, float rollDeg)
    {
        setRotation(fromEuler(pitchDeg * kDegToRad, yawDeg * kDegToRad, rollDeg * kDegToRad));
    }

    void Body::moveTo(const Vector3 &p, const Quaternion &q)
    {
#if PIP3D_TARGET_ESP32
        if (type_ == BodyType::Kinematic && world_ && detail::g_physicsBusy && world_->queueMove(this, p, q))
            return;
#endif
        PIP3D_PHYS_SYNC();
        if (type_ != BodyType::Kinematic || !world_)
        {
            setRotation(q);
            setPosition(p);
            return;
        }
        for (int i = 0; i < world_->moveCount_; ++i)
            if (world_->moves_[i].body == this)
                world_->moves_[i--] = world_->moves_[--world_->moveCount_];
        targetQ_ = q;
        targetQ_.normalize();
        target_ = p + targetQ_.rotate(comOffset());
        flags_ |= kMoveTo;
        touch();
    }

    void Body::setVelocity(const Vector3 &v)
    {
        PIP3D_PHYS_SYNC();
        if (type_ == BodyType::Static)
            return;
        v_ = v;
        flags_ &= ~kMoveTo;
        touch();
    }

    void Body::setSpin(const Vector3 &w)
    {
        PIP3D_PHYS_SYNC();
        if (type_ == BodyType::Static || (flags_ & kNoRotate))
            return;
        w_ = w;
        flags_ &= ~kMoveTo;
        touch();
    }

    Vector3 Body::pointVelocity(const Vector3 &p) const
    {
        PIP3D_PHYS_SYNC();
        return v_ + w_.cross(p - c_);
    }

    void Body::applyForce(const Vector3 &f)
    {
        PIP3D_PHYS_SYNC();
        if (type_ != BodyType::Dynamic)
            return;
        force_ += f;
        touch();
    }

    void Body::applyForce(const Vector3 &f, const Vector3 &p)
    {
        PIP3D_PHYS_SYNC();
        if (type_ != BodyType::Dynamic)
            return;
        force_ += f;
        torque_ += (p - c_).cross(f);
        touch();
    }

    void Body::applyTorque(const Vector3 &t)
    {
        PIP3D_PHYS_SYNC();
        if (type_ != BodyType::Dynamic)
            return;
        torque_ += t;
        touch();
    }

    void Body::applyImpulse(const Vector3 &i)
    {
        PIP3D_PHYS_SYNC();
        if (type_ != BodyType::Dynamic)
            return;
        v_ += i * invMass_;
        touch();
    }

    void Body::applyImpulse(const Vector3 &i, const Vector3 &p)
    {
        PIP3D_PHYS_SYNC();
        if (type_ != BodyType::Dynamic)
            return;
        v_ += i * invMass_;
        w_ += mulSym(invIw_, (p - c_).cross(i));
        touch();
    }

    void Body::setDamping(float linear, float angular)
    {
        linDamp_ = linear < 0.0f ? 0.0f : linear;
        angDamp_ = angular < 0.0f ? 0.0f : angular;
    }

    void Body::setTrigger(bool t)
    {
        PIP3D_PHYS_SYNC();
        flags_ = static_cast<uint8_t>(t ? (flags_ | kTrigger) : (flags_ & ~kTrigger));
    }

    void Body::setSleep(bool allowed)
    {
        PIP3D_PHYS_SYNC();
        flags_ = static_cast<uint8_t>(allowed ? (flags_ & ~kNoSleep) : (flags_ | kNoSleep));
        if (!allowed)
            touch();
    }

    void Body::wake()
    {
        PIP3D_PHYS_SYNC();
        touch();
    }
}
