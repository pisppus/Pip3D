#pragma once

#include "Scene/Character/Asset.hpp"
#include "Camera/Camera.hpp"
#include "Physics/Body/Body.hpp"

namespace pip3D
{
    class PhysicsWorld;
    class StaticBoxes;
    
    struct CharacterInput
    {
        float moveX = 0.0f;
        float moveY = 0.0f;
        bool jump = false;
        bool sprint = false;
        bool walk = false;
        bool crouch = false;
    };

    enum View : uint8_t
    {
        First,
        Third
    };

    inline constexpr uint8_t kCharacterLayer = 31;

    class Character : public Node
    {
    public:
        explicit Character(const CharacterAsset &asset, const char *name = "Player") : Character(asset, asset.body, name) {}
        Character(const CharacterAsset &asset, Color body, const char *name = "Player");
        ~Character() override;

        CharacterInput input;

        float walk;
        float run;
        float sprint;
        float crouchSpeed;
        float jump = 5.6f;
        float gravity = -16.0f;
        float accel = 18.0f;
        float turn = 600.0f;
        float radius = 0.3f;
        float stepHeight = 0.5f;
        float eye;
        float distance = 2.6f;
        float shoulder = 0.4f;
        float mass = 70.0f;

        void look(float dyaw, float dpitch);
        void setLook(float yaw, float pitch);
        float yaw() const { return yaw_; }
        float pitch() const { return pitch_; }
        Vector3 lookDir() const;

        void setView(View v) { view_ = v; }
        View view() const { return view_; }
        void toggleView() { view_ = view_ == View::First ? View::Third : View::First; }

        void setGround(float y)
        {
            floor_ = y;
            hasFloor_ = true;
        }

        void setWorld(PhysicsWorld *world);
        void setWorld(const StaticBoxes *boxes);
        void teleport(const Vector3 &feet);

        void ragdoll(const Vector3 &push = Vector3(), const Vector3 &at = Vector3());
        void revive();
        bool ragdolled() const { return rag_ != nullptr; }

        bool grounded() const { return grounded_; }
        float speed() const;
        const Vector3 &velocity() const { return vel_; }
        RigNode *body() const { return body_; }

        void update(float dt) override;

        void applyCamera(Camera &cam) const;

    private:
        struct Ragdoll;

        float groundAt(float x, float y, float z, float reach);
        bool wallHit(const Vector3 &from, const Vector3 &dir, float dist, float &allowed, Vector3 &normal);
        bool castRay(const Ray &ray, RaycastHit &hit, float maxDist) const { return cast_(world_, ray, hit, maxDist); }
        void moveSlide(Vector3 &p, float dt);
        void animate(float dt, float hs);
        static void hook(RigNode &rig, float dt, void *user);
        void layer(float dt);
        void placeCamera(float dt);
        static Ragdoll *makeRagdoll();
        static void freeRagdoll(Ragdoll *r);
        void poseRagdoll();

        const CharacterAsset *asset_;
        RigNode *body_;
        Ragdoll *rag_ = nullptr;
        float cw_, cr_, cs_;
        const void *world_ = nullptr;
        bool (*cast_)(const void *, const Ray &, RaycastHit &, float) = nullptr;
        Vector3 (*push_)(const void *, const Vector3 &, float, float) = nullptr;
        PhysicsWorld *phys_ = nullptr;
        Body *proxy_ = nullptr;
        Body *ground_ = nullptr;
        Body *blocker_ = nullptr;
        Vector3 blockAt_;
        Vector3 vel_{0.0f, 0.0f, 0.0f};
        Vector3 prevVel_{0.0f, 0.0f, 0.0f};
        Vector3 camPos_{0.0f, 0.0f, 0.0f};
        Vector3 camDir_{0.0f, 0.0f, 1.0f};
        Vector3 eyeLocal_{0.0f, 0.0f, 0.0f};
        float yaw_ = 0.0f, pitch_ = 0.0f;
        float bodyYaw_ = 0.0f;
        float prevYaw_ = 0.0f;
        float floorY() const { return hasFloor_ ? floor_ : (world_ ? -1e9f : 0.0f); }

        float floor_ = 0.0f;
        bool hasFloor_ = false;
        float blend_ = 1.0f;
        float pivotY_ = 0.0f;
        float pivotH_ = 1.55f;
        float dip_ = 0.0f;
        float leanF_ = 0.0f, leanS_ = 0.0f;
        float landT_ = 0.0f;
        float hs_ = 0.0f;
        float headYaw_ = 0.0f, headPitch_ = 0.0f;
        int air_ = 0;
        View view_ = View::Third;
        bool grounded_ = true;
        bool headShown_ = true;
        bool placed_ = false;
        bool crouching_ = false;
        bool jumped_ = false;
        bool landed_ = false;
    };
}
