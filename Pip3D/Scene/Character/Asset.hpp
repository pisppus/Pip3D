#pragma once

#include "Scene/Skeleton/Rig.hpp"

namespace pip3D
{
    enum HumanJoint : uint8_t
    {
        Pelvis,
        Spine1,
        Spine2,
        Spine3,
        Neck,
        Head,
        ClavicleL,
        ArmL,
        ForearmL,
        HandL,
        ClavicleR,
        ArmR,
        ForearmR,
        HandR,
        ThighL,
        ShinL,
        FootL,
        ToeL,
        ThighR,
        ShinR,
        FootR,
        ToeR,
        JointCount
    };

    enum HumanEvent : uint8_t
    {
        StepL = 1,
        StepR = 2
    };

    struct CharacterAsset
    {
        const Bone *bones;
        int boneCount;
        void (*dress)(RigNode &rig, Color body);
        const Clip *idle, *walk, *run, *sprint, *jumpStart, *air, *land, *crouchIdle, *crouchWalk;
        float height;
        float eye;
        Color body;

        RigNode *make(const char *name, Color tint) const
        {
            RigNode *rig = new RigNode(bones, boneCount, name);
            dress(*rig, tint);
            if (idle)
                rig->animator().play(idle, 0.0f);
            return rig;
        }
        RigNode *make(const char *name = "Body") const { return make(name, body); }
    };
}
