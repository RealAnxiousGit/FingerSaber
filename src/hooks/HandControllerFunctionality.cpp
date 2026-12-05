#include "FingerSaber.hpp"
#include "main.hpp"

#include "ModConfig.hpp"
#include "logging.hpp"
#include "GlobalNamespace/UnityXRHelper.hpp"
#include "GlobalNamespace/OVRManager.hpp"
#include "GlobalNamespace/OVRInput.hpp"
#include "GlobalNamespace/IVRPlatformHelper.hpp"

#include "UnityEngine/XR/XRNode.hpp"
#include "GlobalNamespace/VRController.hpp"

#include "UnityEngine/Vector3.hpp"
#include "UnityEngine/Quaternion.hpp"
#include "UnityEngine/Transform.hpp"
#include "GlobalNamespace/IVRPlatformHelper.hpp"
#include "GlobalNamespace/VRControllerTransformOffset.hpp"

#include "GlobalNamespace/IVRPlatformHelper.hpp"

#include "GlobalNamespace/IGamePause.hpp"
#include "GlobalNamespace/VRControllerTransformOffset.hpp"
#include "UnityEngine/Time.hpp"
#include "math.hpp"

MAKE_HOOK_MATCH(
    VRController_Update,
    &GlobalNamespace::VRController::Update,
    void,
    GlobalNamespace::VRController *self)
{
    modManager.pollHandTrackingFrame();
    bool isEitherHandTracked = modManager.getEitherHandIsTracked();

    if (isEitherHandTracked == false)
    {
        VRController_Update(self);
        return;
    }

    if (!modManager.vrcontroller_r && (self->node.value__ == (int)UnityEngine::XR::XRNode::RightHand))
        modManager.vrcontroller_r = self;
    else if (!modManager.vrcontroller_l && (self->node.value__ == (int)UnityEngine::XR::XRNode::LeftHand))
        modManager.vrcontroller_l = self;

    if (false == ((modManager.is_scene_GameCore == false) ||
                  (modManager.is_GamePaused == true) ||
                  (modManager.multiplayerGameFailed == true)))
    {
        return;
    }

    auto *skeleton = (self->node == UnityEngine::XR::XRNode::RightHand) ? modManager.rightOVRSkeleton : modManager.leftOVRSkeleton;
    if (!skeleton || !skeleton->_bones || skeleton->_bones->Count <= (int)GlobalNamespace::OVRSkeleton::BoneId::Hand_WristRoot)
    {
        VRController_Update(self);
        return;
    }

    auto *bone = skeleton->_bones->get_Item((int)GlobalNamespace::OVRSkeleton::BoneId::Hand_WristRoot);
    UnityEngine::Transform *hand_bone_tranform = bone ? bone->get_Transform().ptr() : nullptr;
    if (!hand_bone_tranform || !self->_viewAnchorTransform)
    {
        VRController_Update(self);
        return;
    }

    bool flip_saber = (self->node != UnityEngine::XR::XRNode::RightHand);
    auto targ_rot = hand_bone_tranform->get_rotation() * UnityEngine::Quaternion::Euler(flip_saber ? 180.f : 0.0f, 90.0f, 0.0f);
    auto targ_pos = hand_bone_tranform->get_position() + self->_viewAnchorTransform->get_forward() * +0.175f;

    // Apply transform
    if (getModConfig().SmoothedMenuHands.GetValue()) // Smoothed in menu
    {
        UnityEngine::Quaternion *oldRot;
        UnityEngine::Vector3 *oldPos;
        if (self->node == UnityEngine::XR::XRNode::LeftHand)
        {
            oldRot = &modManager.menu_l_quaternion;
            oldPos = &modManager.menu_l_vector3;
        }
        else
        {
            oldRot = &modManager.menu_r_quaternion;
            oldPos = &modManager.menu_r_vector3;
        }
        // Smooth angles
        float anglediff = UnityEngine::Quaternion::Angle(*oldRot, targ_rot) / 40.0f;
        *oldRot = UnityEngine::Quaternion::Lerp(*oldRot, targ_rot, UnityEngine::Time::get_deltaTime() * 10.0f * anglediff);
        self->_viewAnchorTransform->set_rotation(*oldRot);
        // Smooth position
        *oldPos = Vector3_Lerp(*oldPos, targ_pos, UnityEngine::Time::get_deltaTime() * 35.0f);
        self->_viewAnchorTransform->set_position(*oldPos);
    }
    else // Apply normally
    {
        self->_viewAnchorTransform->set_rotation(targ_rot);
        self->_viewAnchorTransform->set_position(targ_pos);
    }
}

MAKE_HOOK_MATCH(
    UnityXRHelper_GetTriggerValue,
    &GlobalNamespace::UnityXRHelper::GetTriggerValue,
    float_t,
    GlobalNamespace::UnityXRHelper *self, UnityEngine::XR::XRNode node)
{
    float_t ret = UnityXRHelper_GetTriggerValue(self, node);

    if (modManager.is_scene_GameCore == false || modManager.is_GamePaused || (modManager.multiplayerGameFailed == true))
    {
        if (node == UnityEngine::XR::XRNode::RightHand &&
            (getModConfig().OtherHandClicks.GetValue() ? modManager.getLHandClickRequested() : modManager.getRHandClickRequested()))
        {
            ret = 1.0f;
        }
        if (node == UnityEngine::XR::XRNode::LeftHand &&
            (getModConfig().OtherHandClicks.GetValue() ? modManager.getRHandClickRequested() : modManager.getLHandClickRequested()))
        {
            ret = 1.0f;
        }
    }

    return ret;
}

void FingerSaber::_Hook_menu_saber_functionality()
{
    INSTALL_HOOK(Logger, UnityXRHelper_GetTriggerValue);
    INSTALL_HOOK(Logger, VRController_Update);
}

