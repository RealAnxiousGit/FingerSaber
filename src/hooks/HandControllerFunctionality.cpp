#include "FingerSaber.hpp"
#include "main.hpp"

#include "ModConfig.hpp"
#include "logging.hpp"
#include "GlobalNamespace/OVRInput.hpp"
#include "GlobalNamespace/UnityXRHelper.hpp"
#include "GlobalNamespace/IVRPlatformHelper.hpp"

#include "UnityEngine/XR/XRNode.hpp"
#include "GlobalNamespace/VRController.hpp"

#include "UnityEngine/Vector3.hpp"
#include "UnityEngine/Quaternion.hpp"
#include "UnityEngine/Transform.hpp"
#include "GlobalNamespace/VRControllerTransformOffset.hpp"

#include "GlobalNamespace/IGamePause.hpp"
#include "UnityEngine/Time.hpp"
#include "math.hpp"

#include <unordered_set>

namespace {
    std::unordered_set<GlobalNamespace::VRController*> overriddenControllers;
}

bool FingerSaber::BeginHandOverride(GlobalNamespace::VRController* controller) {
    return overriddenControllers.insert(controller).second;
}

void FingerSaber::RestoreControllerOffset(GlobalNamespace::VRController* controller) {
    if (overriddenControllers.erase(controller) && controller->_viewAnchorTransform) {
        // Normal Update moves the controller root, not this offset child.
        // Recompute the user's current offset instead of retaining the hand pose.
        controller->UpdateAnchorOffsetPose();
    }
}

MAKE_HOOK_MATCH(
    VRController_OnDisable,
    &GlobalNamespace::VRController::OnDisable,
    void,
    GlobalNamespace::VRController* self)
{
    FingerSaber::RestoreControllerOffset(self);
    if (modManager.vrcontroller_l == self) modManager.vrcontroller_l = nullptr;
    if (modManager.vrcontroller_r == self) modManager.vrcontroller_r = nullptr;
    VRController_OnDisable(self);
}

MAKE_HOOK_MATCH(
    VRController_Update,
    &GlobalNamespace::VRController::Update,
    void,
    GlobalNamespace::VRController *self)
{
    const bool right = self->node == UnityEngine::XR::XRNode::RightHand;
    const bool left = self->node == UnityEngine::XR::XRNode::LeftHand;
    const bool gameplay = modManager.is_scene_GameCore && !modManager.is_GamePaused && !modManager.multiplayerGameFailed;
    const bool sourceRight = gameplay && !getModConfig().HandMode.GetValue()
        ? (right ? !modManager.rightHand_isTargetHandLeft : modManager.leftHand_isTargetHandRight)
        : right;
    if (right && !modManager.vrcontroller_r) modManager.vrcontroller_r = self;
    if (left && !modManager.vrcontroller_l) modManager.vrcontroller_l = self;

    if ((!right && !left) || !modManager.getHandIsTracked(sourceRight) ||
        (modManager.is_scene_GameCore && !getModConfig().ModEnabled.GetValue())) {
        if (gameplay && getModConfig().ModEnabled.GetValue() && (right || left) &&
            modManager.HasValidGameplayGrace(right)) {
            return;
        }
        FingerSaber::RestoreControllerOffset(self);
        VRController_Update(self);
        return;
    }

    if (gameplay) return;

    // Align the hand container to the menu tracking rig so Room Adjust does not skew PointerPose.
    if (!modManager.is_scene_GameCore && modManager.handTrackingObjectsParent) {
        if (auto menuRig = self->get_transform()->get_parent()) {
            auto hands = modManager.handTrackingObjectsParent->get_transform();
            if (hands->get_parent().unsafe_ptr() != menuRig.unsafe_ptr()) {
                hands->SetParent(menuRig.unsafe_ptr(), false);
                hands->set_localPosition(UnityEngine::Vector3{0.f, 0.f, 0.f});
                hands->set_localRotation(UnityEngine::Quaternion{0.f, 0.f, 0.f, 1.f});
                hands->set_localScale(UnityEngine::Vector3{1.f, 1.f, 1.f});
            }
        }
    }

    auto skeleton = right ? modManager.rightOVRSkeleton : modManager.leftOVRSkeleton;
    auto hand = right ? modManager.rightOVRHand : modManager.leftOVRHand;
    if (!hand || !hand->IsTracked || !hand->IsDataValid || !self->_viewAnchorTransform) {
        FingerSaber::RestoreControllerOffset(self);
        VRController_Update(self);
        return;
    }

    UnityEngine::Quaternion targ_rot;
    UnityEngine::Vector3 targ_pos;
    auto pointerPoseW = hand->get_IsPointerPoseValid() ? hand->get_PointerPose() : UnityW<UnityEngine::Transform>{};
    UnityEngine::Transform* pointerPose = pointerPoseW ? pointerPoseW.unsafe_ptr() : nullptr;
    if (pointerPose) {
        targ_pos = pointerPose->get_position();
        targ_rot = pointerPose->get_rotation();
    } else {
        auto hand_bone_transform = FingerSaber::GetWristTransform(skeleton);
        if (!hand_bone_transform) {
            FingerSaber::RestoreControllerOffset(self);
            VRController_Update(self);
            return;
        }
        targ_rot = FingerSaber::GetSaberRotation(skeleton, hand_bone_transform);
        targ_pos = hand_bone_transform->get_position() +
            UnityEngine::Quaternion::op_Multiply(targ_rot, UnityEngine::Vector3{0.f, 0.f, 1.f}) * 0.175f;
    }

    if (FingerSaber::BeginHandOverride(self)) {
        static bool loggedOverride = false;
        if (!loggedOverride) {
            loggedOverride = true;
            INFO("VRController_Update overriding {} hand pose (mode={}, openXR_type={})",
                 right ? "right" : "left",
                 pointerPose ? "PointerPose" : "WristFallback",
                 skeleton ? static_cast<int>(skeleton->_skeletonType) : -1);
        }
        if (right) { modManager.menu_r_quaternion = targ_rot; modManager.menu_r_vector3 = targ_pos; }
        else { modManager.menu_l_quaternion = targ_rot; modManager.menu_l_vector3 = targ_pos; }
    }

    if (getModConfig().SmoothedMenuHands.GetValue())
    {
        UnityEngine::Quaternion *oldRot = left ? &modManager.menu_l_quaternion : &modManager.menu_r_quaternion;
        UnityEngine::Vector3 *oldPos = left ? &modManager.menu_l_vector3 : &modManager.menu_r_vector3;
        float anglediff = UnityEngine::Quaternion::Angle(*oldRot, targ_rot) / 40.0f;
        *oldRot = UnityEngine::Quaternion::Lerp(*oldRot, targ_rot, UnityEngine::Time::get_unscaledDeltaTime() * 10.0f * anglediff);
        self->_viewAnchorTransform->set_rotation(*oldRot);
        *oldPos = Vector3_Lerp(*oldPos, targ_pos, UnityEngine::Time::get_unscaledDeltaTime() * 35.0f);
        self->_viewAnchorTransform->set_position(*oldPos);
    }
    else
    {
        self->_viewAnchorTransform->set_rotation(targ_rot);
        self->_viewAnchorTransform->set_position(targ_pos);
    }
}

MAKE_HOOK_MATCH(
    OVRHand_Update,
    &GlobalNamespace::OVRHand::Update,
    void,
    GlobalNamespace::OVRHand* self)
{
    OVRHand_Update(self);
    if (self != modManager.rightOVRHand && self != modManager.leftOVRHand)
        return;

    if (modManager.rightOVRHand && modManager.leftOVRHand)
    {
        modManager.update_LRHandIsTracked();
        modManager.update_LRHandClickRequested();
    }

    const bool isEitherHandTracked = modManager.getEitherHandIsTracked();
    const float now = UnityEngine::Time::get_unscaledTime();

    if (isEitherHandTracked ||
        !modManager.is_scene_GameCore ||
        modManager.is_GamePaused ||
        !getModConfig().AutoPause.GetValue() ||
        !getModConfig().ModEnabled.GetValue()) {
        modManager.bothHandsLostSince = -1.f;
    } else if (modManager.pauseController != nullptr) {
        if (modManager.bothHandsLostSince < 0.f) {
            modManager.bothHandsLostSince = now;
        } else if ((now - modManager.bothHandsLostSince) >= 0.50f) {
            modManager.bothHandsLostSince = -1.f;
            modManager.pauseController->Pause();
        }
    }

    if (!isEitherHandTracked)
        return;

    // Both hand components update each frame; process the pause edge once per frame.
    static int lastPauseFrame = -1;
    const int frame = UnityEngine::Time::get_frameCount();
    if (frame == lastPauseFrame)
        return;
    lastPauseFrame = frame;

    const bool menuPressed = modManager.leftOVRHand && modManager.leftOVRHand->IsDataValid &&
        ((static_cast<int>(modManager.leftOVRHand->_handState.Status) &
          static_cast<int>(GlobalNamespace::OVRPlugin::HandStatus::MenuPressed)) != 0);
    const bool menuEdge = menuPressed && !modManager.prevMenuPressed;
    modManager.prevMenuPressed = menuPressed;
    if (menuEdge && modManager.is_scene_GameCore && getModConfig().ModEnabled.GetValue() && modManager.pauseController) {
        if (modManager.is_GamePaused)
            modManager.pauseController->Resume();
        else
            modManager.pauseController->Pause();
    }
}

MAKE_HOOK_MATCH(
    UnityXRHelper_GetTriggerValue,
    &GlobalNamespace::UnityXRHelper::GetTriggerValue,
    float_t,
    GlobalNamespace::UnityXRHelper *self, UnityEngine::XR::XRNode node)
{
    float_t nativeTrigger = UnityXRHelper_GetTriggerValue(self, node);
    const bool menuInput = !modManager.is_scene_GameCore || modManager.is_GamePaused || modManager.multiplayerGameFailed;
    const bool right = node == UnityEngine::XR::XRNode::RightHand;
    const bool left = node == UnityEngine::XR::XRNode::LeftHand;
    if (!menuInput || (!right && !left) || !modManager.getHandIsTracked(right))
        return nativeTrigger;

    const bool sourceRight = getModConfig().OtherHandClicks.GetValue() ? !right : right;
    const bool pinch = sourceRight ? modManager.getRHandClickRequested() : modManager.getLHandClickRequested();
    if (pinch) {
        static bool loggedPinch = false;
        if (!loggedPinch) {
            loggedPinch = true;
            INFO("UnityXRHelper_GetTriggerValue injected pinch click for {} hand", right ? "right" : "left");
        }
    }
    // Explicitly return 0 on unpinch so UnityXR's native optical pinch cannot fight OtherHandClicks.
    return pinch ? 1.0f : 0.0f;
}

void FingerSaber::_Hook_menu_saber_functionality()
{
    INSTALL_HOOK(Logger, VRController_OnDisable);
    INSTALL_HOOK(Logger, UnityXRHelper_GetTriggerValue);
    INSTALL_HOOK_ORIG(Logger, VRController_Update);
    INSTALL_HOOK(Logger, OVRHand_Update);
}
