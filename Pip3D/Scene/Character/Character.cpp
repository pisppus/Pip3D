#include <cmath>

#include "Scene/Character/Character.hpp"
#include "Physics/World.hpp"
#include "Physics/Collision/StaticBoxes.hpp"

namespace pip3D
{
    namespace
    {
        float wrap180(float a)
        {
            const float k = a * (1.0f / 360.0f);
            return a - 360.0f * static_cast<float>(static_cast<int>(k + (k >= 0.0f ? 0.5f : -0.5f)));
        }

        float ease(float rate, float dt)
        {
            const float x = rate * dt;
            return x * fastReciprocal(1.0f + x * (0.5f + x * (1.0f / 12.0f)));
        }

        Ray safeRay(const Vector3 &origin, Vector3 dir)
        {
            constexpr float kEps = 1e-5f;
            if (dir.x == 0.0f)
                dir.x = kEps;
            if (dir.y == 0.0f)
                dir.y = kEps;
            if (dir.z == 0.0f)
                dir.z = kEps;
            return Ray(origin, dir);
        }

        Vector3 pushBoxes(const StaticBoxes &boxes, const Vector3 &bottom, float r, float h)
        {
            Vector3 p = bottom;
            for (int pass = 0; pass < 2; ++pass)
            {
                const AABB q(Vector3(p.x - r, p.y, p.z - r), Vector3(p.x + r, p.y + h, p.z + r));
                boxes.query(q, [&](int i) {
                    const AABB b = boxes.box(i);
                    if (b.max.y <= p.y || b.min.y >= p.y + h)
                        return;
                    const float cx = clamp(p.x, b.min.x, b.max.x), cz = clamp(p.z, b.min.z, b.max.z);
                    float dx = p.x - cx, dz = p.z - cz;
                    const float d2 = dx * dx + dz * dz;
                    if (d2 >= r * r)
                        return;
                    if (d2 > 1e-10f)
                    {
                        const float d = sqrtf(d2), k = (r - d) / d;
                        p.x += dx * k;
                        p.z += dz * k;
                        return;
                    }
                    const float l = p.x - b.min.x, rt = b.max.x - p.x, n = p.z - b.min.z, f = b.max.z - p.z;
                    const float m = minf(minf(l, rt), minf(n, f));
                    if (m == l)
                        p.x = b.min.x - r;
                    else if (m == rt)
                        p.x = b.max.x + r;
                    else if (m == n)
                        p.z = b.min.z - r;
                    else
                        p.z = b.max.z + r; });
            }
            return Vector3(p.x - bottom.x, 0.0f, p.z - bottom.z);
        }
    }

    Character::Character(const CharacterAsset &asset, Color body, const char *name) : Node(name), asset_(&asset)
    {
        body_ = static_cast<RigNode *>(add(asset.make("Body", body)));
        body_->setPoseHook(&Character::hook, this);
        const auto speedOf = [](const Clip *c, float fallback) { return c && c->groundSpeed > 0.1f ? c->groundSpeed : fallback; };
        cw_ = speedOf(asset.walk, 1.4f);
        cr_ = speedOf(asset.run, 3.5f);
        cs_ = speedOf(asset.sprint, 5.5f);

        walk = maxf(cw_, 1.7f);
        run = minf(cr_, 4.2f);
        sprint = minf(cs_, 6.5f);
        crouchSpeed = speedOf(asset.crouchWalk, 1.2f);
        eye = asset.eye;
        const Skeleton &sk = body_->skeleton();
        const Vector3 head = sk.bindPosition(Head);
        eyeLocal_ = sk.bindRotation(Head).conjugate().rotate(Vector3(0.0f, eye + 0.03f, head.z - 0.09f) - head);
    }

    Character::~Character()
    {
        revive();
        delete proxy_;
    }

    void Character::setWorld(PhysicsWorld *world)
    {
        if (proxy_ && phys_ && phys_ != world)
            phys_->remove(proxy_);
        world_ = world;
        phys_ = world;
        ground_ = nullptr;
        cast_ = [](const void *w, const Ray &r, RaycastHit &h, float d) { return static_cast<const PhysicsWorld *>(w)->raycast(r, h, d, ~(1u << kCharacterLayer)); };
        push_ = [](const void *w, const Vector3 &bottom, float r, float h) { return static_cast<const PhysicsWorld *>(w)->pushOut(bottom, r, h, ~(1u << kCharacterLayer)); };
        if (!world)
            return;
        if (!proxy_)
        {
            proxy_ = new Body(BodyType::Kinematic, position() + Vector3(0.0f, 0.85f, 0.0f));
            proxy_->setCapsule(radius, 1.7f);
            proxy_->setLayer(kCharacterLayer);
        }
        world->add(proxy_);
    }

    void Character::setWorld(const StaticBoxes *boxes)
    {
        if (proxy_ && phys_)
            phys_->remove(proxy_);
        phys_ = nullptr;
        ground_ = nullptr;
        world_ = boxes;
        cast_ = [](const void *w, const Ray &r, RaycastHit &h, float d) { return static_cast<const StaticBoxes *>(w)->raycast(r, h, d); };
        push_ = [](const void *w, const Vector3 &bottom, float r, float h) { return pushBoxes(*static_cast<const StaticBoxes *>(w), bottom, r, h); };
    }

    void Character::look(float dyaw, float dpitch) { setLook(yaw_ + dyaw, pitch_ + dpitch); }

    void Character::setLook(float yaw, float pitch)
    {
        yaw_ = wrap180(yaw);
        pitch_ = clamp(pitch, -80.0f, 80.0f);
    }

    Vector3 Character::lookDir() const
    {
        float sy, cy, sp, cp;
        fastSinCos(yaw_ * kDegToRad, sy, cy);
        fastSinCos(pitch_ * kDegToRad, sp, cp);
        return Vector3(sy * cp, sp, cy * cp);
    }

    void Character::teleport(const Vector3 &feet)
    {
        vel_ = Vector3(0.0f, 0.0f, 0.0f);
        setPosition(feet);
        placed_ = false;
        if (proxy_ && !rag_)
            proxy_->setPosition(feet + Vector3(0.0f, 0.85f, 0.0f));
    }

    float Character::speed() const { return sqrtf(vel_.x * vel_.x + vel_.z * vel_.z); }

    float Character::groundAt(float x, float y, float z, float reach)
    {
        float g = floorY();
        ground_ = nullptr;
        if (!world_)
            return g;
        const float r = radius * 0.7f;
        const float off[5][2] = {{0.0f, 0.0f}, {r, 0.0f}, {-r, 0.0f}, {0.0f, r}, {0.0f, -r}};
        const float top = y + stepHeight;
        for (const auto &o : off)
        {
            RaycastHit hit;
            if (castRay(safeRay(Vector3(x + o[0], top + 0.2f, z + o[1]), Vector3(0.0f, -1.0f, 0.0f)), hit, 0.2f + stepHeight + reach) && hit.hit &&
                hit.distance > 0.001f && hit.point.y > g && hit.point.y <= top)
            {
                g = hit.point.y;
                ground_ = hit.body;
            }
        }
        return g;
    }

    bool Character::wallHit(const Vector3 &from, const Vector3 &dir, float dist, float &allowed, Vector3 &normal)
    {
        const Vector3 side(-dir.z, 0.0f, dir.x);
        const float heights[3] = {stepHeight + 0.1f, 1.0f, crouching_ ? 1.1f : 1.65f};
        bool any = false;
        float best = 1e9f;
        blocker_ = nullptr;
        for (float h : heights)
        {
            for (int k = -1; k <= 1; ++k)
            {
                const float lat = static_cast<float>(k) * radius * 0.9f;
                const float skin = k == 0 ? radius : 0.03f;
                RaycastHit hit;
                const Vector3 origin(from.x + side.x * lat, from.y + h, from.z + side.z * lat);
                if (castRay(safeRay(origin, dir), hit, skin + dist) && hit.hit && fabsf(hit.normal.y) < 0.7f)
                {
                    const float d = hit.distance - skin;
                    if (d < best)
                    {
                        best = d;
                        normal = Vector3(hit.normal.x, 0.0f, hit.normal.z);
                        any = true;
                        blocker_ = hit.body;
                        blockAt_ = hit.point;
                    }
                }
            }
        }
        allowed = best < 0.0f ? 0.0f : best;
        return any;
    }

    void Character::moveSlide(Vector3 &p, float dt)
    {
        Vector3 delta(vel_.x * dt, 0.0f, vel_.z * dt);
        for (int pass = 0; pass < 3; ++pass)
        {
            const float len = sqrtf(delta.x * delta.x + delta.z * delta.z);
            if (len < 1e-5f)
                break;
            const Vector3 dir(delta.x / len, 0.0f, delta.z / len);
            float allowed;
            Vector3 n;
            if (!world_ || !wallHit(p, dir, len, allowed, n))
            {
                p.x += delta.x;
                p.z += delta.z;
                break;
            }
            const float go = allowed < len ? allowed : len;
            p.x += dir.x * go;
            p.z += dir.z * go;
            if (blocker_ && blocker_->type() == BodyType::Dynamic && dt > 0.0f)
            {
                const float rel = (vel_.x * dir.x + vel_.z * dir.z) - blocker_->velocity().dot(dir);
                if (rel > 0.0f)
                {
                    const float m = blocker_->mass();
                    const Vector3 at(blockAt_.x, blocker_->position().y, blockAt_.z);
                    blocker_->applyImpulse(dir * (rel * m * mass / (mass + m)), at);
                }
            }
            const float nl = sqrtf(n.x * n.x + n.z * n.z);
            if (nl < 1e-4f)
                break;
            n *= 1.0f / nl;
            Vector3 rest(delta.x - dir.x * go, 0.0f, delta.z - dir.z * go);
            const float into = rest.x * n.x + rest.z * n.z;
            if (into < 0.0f)
            {
                rest.x -= n.x * into;
                rest.z -= n.z * into;
            }
            const float vin = vel_.x * n.x + vel_.z * n.z;
            if (vin < 0.0f)
            {
                vel_.x -= n.x * vin;
                vel_.z -= n.z * vin;
            }
            delta = rest;
        }
    }

    void Character::update(float dt)
    {
        if (!enabled_)
            return;
        if (dt > 0.05f)
            dt = 0.05f;
        if (dt <= 0.0f)
            return;
        if (rag_)
        {
            body_->update(dt);
            updateChildren(dt, body_);
            placeCamera(dt);
            return;
        }

        float sy, cy;
        fastSinCos(yaw_ * kDegToRad, sy, cy);
        Vector3 wish(-cy * input.moveX + sy * input.moveY, 0.0f, sy * input.moveX + cy * input.moveY);
        float len = sqrtf(wish.x * wish.x + wish.z * wish.z);
        if (len > 1.0f)
        {
            wish *= 1.0f / len;
            len = 1.0f;
        }
        const bool crouch = input.crouch && grounded_;
        const float top = (crouch ? crouchSpeed : (input.sprint ? sprint : (input.walk ? walk : run))) * len;
        crouching_ = crouch;
        Vector3 dir = len > 0.01f ? wish * (1.0f / len) : Vector3(0.0f, 0.0f, 0.0f);

        float dvx = dir.x * top - vel_.x, dvz = dir.z * top - vel_.z;
        const float dl = sqrtf(dvx * dvx + dvz * dvz);
        const float step = accel * (grounded_ ? 1.0f : 0.35f) * dt;
        if (dl > step)
        {
            dvx *= step / dl;
            dvz *= step / dl;
        }
        vel_.x += dvx;
        vel_.z += dvz;

        if (grounded_ && input.jump && !crouch)
        {
            vel_.y = jump;
            grounded_ = false;
            jumped_ = true;
        }
        if (!grounded_)
            vel_.y += gravity * dt;

        Vector3 p = position();
        if (phys_ && grounded_ && ground_ && ground_->type() != BodyType::Static)
        {
            p += ground_->pointVelocity(p) * dt;
            bodyYaw_ = wrap180(bodyYaw_ + ground_->spin().y * kRadToDeg * dt);
            yaw_ = wrap180(yaw_ + ground_->spin().y * kRadToDeg * dt);
        }
        const float travel = speed() * dt;
        const int sub = travel > 0.15f ? (travel > 0.9f ? 6 : static_cast<int>(travel / 0.15f) + 1) : 1;
        const float h = dt / static_cast<float>(sub);
        for (int i = 0; i < sub; ++i)
        {
            p.y += vel_.y * h;
            if (speed() > 0.01f)
                moveSlide(p, h);

            if (world_ && vel_.y > 0.0f)
            {
                RaycastHit hit;
                if (castRay(safeRay(Vector3(p.x, p.y + 1.5f, p.z), Vector3(0.0f, 1.0f, 0.0f)), hit, 0.35f + vel_.y * h) && hit.hit)
                    vel_.y = 0.0f;
            }

            const float reach = grounded_ ? 0.1f : (vel_.y < 0.0f ? -vel_.y * h + 0.05f : 0.0f);
            const float g = groundAt(p.x, p.y, p.z, reach);
            if (vel_.y <= 0.0f && p.y <= g + (grounded_ ? stepHeight : 0.0f) + 0.001f)
            {
                if (!grounded_ && vel_.y < -3.0f)
                {
                    dip_ = clamp(-vel_.y * 0.02f, 0.0f, 0.3f);
                    landed_ = true;
                }
                p.y = g;
                vel_.y = 0.0f;
                grounded_ = true;
            }
            else
            {
                grounded_ = false;
            }
        }
        if (world_ && push_)
        {
            const float top = crouching_ ? 1.15f : 1.75f;
            const Vector3 d = push_(world_, Vector3(p.x, p.y + stepHeight, p.z), radius, top - stepHeight);
            p.x += d.x;
            p.z += d.z;
        }
        if (proxy_)
            proxy_->moveTo(Vector3(p.x, p.y + 0.85f, p.z));
        setPosition(p);

        const bool third = view_ == View::Third;
        float want = bodyYaw_;
        float rate = turn;
        if (!third)
        {
            want = yaw_;
            rate = 1e4f;
        }
        else if (len > 0.1f)
        {
            want = atan2f(dir.x, dir.z) * kRadToDeg;
        }
        const float diff = wrap180(want - bodyYaw_);
        const float maxTurn = rate * dt;
        bodyYaw_ = wrap180(bodyYaw_ + clamp(diff, -maxTurn, maxTurn));
        setEuler(0.0f, bodyYaw_, 0.0f);

        const float hs = speed();
        animate(dt, hs);
        hs_ = hs;
        body_->update(dt);
        updateChildren(dt, body_);
        placeCamera(dt);
    }

    void Character::animate(float dt, float hs)
    {
        Animator &a = body_->animator();
        const CharacterAsset &A = *asset_;
        const auto play = [&](const Clip *c, float fade, bool keepPhase = false) {
            if (c)
                a.play(c, fade, keepPhase);
        };

        if (!grounded_)
        {
            a.blend(nullptr, 0.0f);
            if (jumped_)
            {
                jumped_ = false;
                air_ = 1;
                a.setSpeed(2.0f);
                play(A.jumpStart ? A.jumpStart : A.air, 0.08f);
            }
            else if (air_ == 0)
            {
                air_ = 2;
                a.setSpeed(1.0f);
                play(A.air, 0.2f);
            }
            else if (air_ == 1 && a.done())
            {
                air_ = 2;
                a.setSpeed(1.0f);
                play(A.air, 0.15f);
            }

            if (A.run && hs > 1.5f)
            {
                Animator &o = body_->overlay();
                o.play(A.run, 0.15f, true);
                o.setSpeed(hs / cr_);
                body_->setOverlay(body_->skeleton().subtree(Spine1), clamp((hs - 1.5f) / 3.0f, 0.0f, 0.85f));
            }
            else
                body_->setOverlay(0, 0.0f);
            return;
        }
        air_ = 0;
        jumped_ = false;
        body_->setOverlay(0, 0.0f);

        if (landed_)
        {
            landed_ = false;
            if (A.land)
            {
                landT_ = 0.32f;
                a.setSpeed(2.4f);
                play(A.land, 0.06f);
            }
        }
        if (landT_ > 0.0f)
        {
            landT_ -= dt;
            if (hs < 1.0f)
                return;
            landT_ = 0.0f;
        }

        if (crouching_)
        {
            a.blend(nullptr, 0.0f);
            if (hs < 0.2f || !A.crouchWalk)
            {
                a.setSpeed(1.0f);
                play(A.crouchIdle ? A.crouchIdle : A.idle, 0.2f);
            }
            else
            {
                a.setSpeed(hs / crouchSpeed);
                play(A.crouchWalk, 0.2f, true);
            }
            return;
        }

        if (hs < 0.15f)
        {
            a.blend(nullptr, 0.0f);
            a.setSpeed(1.0f);
            play(A.idle, 0.25f);
            return;
        }

        const Clip *lo = A.walk, *hi = A.run;
        float vlo = cw_, vhi = cr_;
        if (hs >= cr_ && A.sprint)
        {
            lo = A.run;
            hi = A.sprint;
            vlo = cr_;
            vhi = cs_;
        }
        if (!lo)
            lo = hi ? hi : A.idle;
        play(lo, 0.2f, true);
        const float w = (hi && vhi > vlo) ? clamp((hs - vlo) / (vhi - vlo), 0.0f, 1.0f) : 0.0f;
        a.blend(hi, w);
        a.setSpeed(hs / (vlo + (vhi - vlo) * w));
    }

    void Character::hook(RigNode &, float dt, void *user) { static_cast<Character *>(user)->layer(dt); }

    void Character::layer(float dt)
    {
        if (rag_)
        {
            poseRagdoll();
            return;
        }
        Skeleton &sk = body_->skeleton();
        const float hs = hs_;
        const float k = ease(8.0f, dt);

        float sy, cy;
        fastSinCos(bodyYaw_ * kDegToRad, sy, cy);
        const float invDt = 1.0f / dt;
        const float ax = (vel_.x - prevVel_.x) * invDt, az = (vel_.z - prevVel_.z) * invDt;
        prevVel_ = vel_;
        const float accF = ax * sy + az * cy;

        const float heading = view_ == View::First ? yaw_ : bodyYaw_;
        const float turnRate = clamp(wrap180(heading - prevYaw_) * invDt, -540.0f, 540.0f);
        prevYaw_ = heading;
        const float gnd = grounded_ ? 1.0f : 0.0f;

        const float roll = -atanf(hs * turnRate * kDegToRad * (1.0f / 9.81f)) * kRadToDeg * 0.5f;
        leanS_ += (clamp(roll, -16.0f, 16.0f) * gnd - leanS_) * k;
        leanF_ += (clamp(accF * 0.9f, -8.0f, 12.0f) * gnd - leanF_) * k;

        const float lf = leanF_ * kDegToRad, ls = leanS_ * kDegToRad;
        sk.turn(Pelvis, fromEuler(lf * 0.3f, 0.0f, ls * 0.35f));
        sk.turn(Spine2, fromEuler(lf * 0.35f, 0.0f, ls * 0.35f));
        sk.turn(Spine3, fromEuler(lf * 0.35f, 0.0f, ls * 0.3f));

        const Quaternion hq = sk.boneRot(Head) * sk.bindRotation(Head).conjugate();
        const Vector3 f = hq.rotate(Vector3(0.0f, 0.0f, 1.0f));
        const float ya = atan2f(f.x, f.z) * kRadToDeg;
        const float pa = asinf(clamp(f.y, -1.0f, 1.0f)) * kRadToDeg;

        const float rel = wrap180(yaw_ - bodyYaw_);
        const float a = fabsf(rel);
        float lim = a;
        if (a > 50.0f)
        {
            const float t = clamp((a - 50.0f) / 70.0f, 0.0f, 1.0f);
            lim = 50.0f * (1.0f - t * t * (3.0f - 2.0f * t));
        }
        const float wantYaw = rel < 0.0f ? -lim : lim;
        const float wantPitch = clamp(pitch_, -50.0f, 55.0f);
        const float kh = ease(10.0f, dt);
        headYaw_ += (wrap180(wantYaw - ya) - headYaw_) * kh;
        headPitch_ += ((wantPitch - pa) - headPitch_) * kh;

        const auto aim = [&](int bone, float share) {
            sk.turn(bone, fromEuler(0.0f, headYaw_ * share * kDegToRad, 0.0f) *
                              fromEuler(-headPitch_ * share * kDegToRad, 0.0f, 0.0f));
        };
        aim(Spine3, 0.2f);
        aim(Neck, 0.35f);
        aim(Head, 0.45f);
    }

    void Character::placeCamera(float dt)
    {
        const Vector3 feet = position();
        const Vector3 dir = lookDir();
        float sy, cy;
        fastSinCos(yaw_ * kDegToRad, sy, cy);

        const float target = view_ == View::Third ? 1.0f : 0.0f;
        const float k = 6.0f * dt;
        blend_ += clamp(target - blend_, -k, k);
        const float t = blend_ * blend_ * (3.0f - 2.0f * blend_);

        const bool showHead = blend_ > 0.35f;
        if (showHead != headShown_)
        {
            headShown_ = showHead;
            body_->showBone(Head, showHead);
            body_->showBone(Neck, showHead);
        }

        dip_ *= 1.0f - ease(9.0f, dt);
        if (!placed_)
        {
            pivotY_ = feet.y;
            pivotH_ = crouching_ ? 1.15f : 1.55f;
            placed_ = true;
        }
        pivotY_ += (feet.y - pivotY_) * ease(14.0f, dt);
        pivotH_ += ((crouching_ ? 1.15f : 1.55f) - pivotH_) * ease(8.0f, dt);

        Skeleton &sk = body_->skeleton();
        const Vector3 eyeW = body_->world().transformPoint(sk.bonePos(Head) + sk.boneRot(Head).rotate(eyeLocal_));
        const Vector3 fp(eyeW.x, eyeW.y - dip_, eyeW.z);

        const Vector3 pivot(feet.x - cy * shoulder, pivotY_ + pivotH_ - dip_, feet.z + sy * shoulder);
        float dist = distance;
        if (world_)
        {
            const Vector3 right(-cy, 0.0f, sy);
            const Vector3 back = dir * -1.0f;
            for (int i = -1; i <= 1; ++i)
            {
                RaycastHit hit;
                const Vector3 origin = pivot + right * (static_cast<float>(i) * 0.25f);
                if (castRay(safeRay(origin, back), hit, dist + 0.3f) && hit.hit)
                    dist = clamp(hit.distance - 0.3f, 0.35f, dist);
            }
        }
        Vector3 tp = pivot - dir * dist;
        if (tp.y < floorY() + 0.2f)
            tp.y = floorY() + 0.2f;

        camPos_ = lerp(fp, tp, t);
        camDir_ = dir;
    }

    void Character::applyCamera(Camera &cam) const
    {
        cam.eye = camPos_;
        cam.target = camPos_ + camDir_;
        cam.up = Vector3(0.0f, 1.0f, 0.0f);
        cam.markDirty();
    }
}
