#include "FingerSaber.hpp"

#include "ModConfig.hpp"
#include "HandTrackingPolicy.hpp"

#include "GlobalNamespace/OVRInput.hpp"
#include "GlobalNamespace/OVRManager.hpp"

#include "UnityEngine/Transform.hpp"
#include "UnityEngine/GameObject.hpp"
#include "UnityEngine/Component.hpp"
#include "UnityEngine/MeshRenderer.hpp"
#include "UnityEngine/Material.hpp"
#include "UnityEngine/Color.hpp"
#include "UnityEngine/HideFlags.hpp"
#include "UnityEngine/Resources.hpp"
#include "UnityEngine/PrimitiveType.hpp"
#include "UnityEngine/Collider.hpp"
#include "UnityEngine/Object.hpp"

#include "GlobalNamespace/ColorScheme.hpp"
#include "GlobalNamespace/ColorManager.hpp"
#include "GlobalNamespace/ColorManagerInstaller.hpp"
#include "GlobalNamespace/ColorSchemeSO.hpp"
#include "GlobalNamespace/PlayerData.hpp"

#include "GlobalNamespace/SaberType.hpp"
#include "GlobalNamespace/ColorSchemesSettings.hpp"
#include "System/Collections/Generic/Dictionary_2.hpp"

#include <sstream>
#include <string>

#include "GlobalNamespace/OVRPlugin.hpp"
#include "GlobalNamespace/OVRHand.hpp"

#include "GlobalNamespace/FirstPersonFlyingController.hpp"
#include "GlobalNamespace/VRController.hpp"


#include "GlobalNamespace/OVRCameraRig.hpp"

#include "GlobalNamespace/OVRSkeleton.hpp"
#include "GlobalNamespace/OVRSkeletonRenderer.hpp"
#include "GlobalNamespace/OVRBone.hpp"

#include "UnityEngine/EventSystems/PointerInputModule.hpp"
#include "VRUIControls/VRInputModule.hpp"
#include "GlobalNamespace/TimeHelper.hpp"

#include "UnityEngine/Camera.hpp"

#include "System/Collections/Generic/List_1.hpp"
#include "System/Collections/Generic/IList_1.hpp"
#include "System/Collections/ObjectModel/ReadOnlyCollection_1.hpp"

#include "UnityEngine/LineRenderer.hpp"
#include "UnityEngine/Material.hpp"
#include "UnityEngine/Color.hpp"

#include "UnityEngine/Resources.hpp"

#include "UnityEngine/RenderSettings.hpp"
#include "UnityEngine/Shader.hpp"
#include "UnityEngine/Time.hpp"
#include "metacore-bs/shared/game.hpp"

#include "logging.hpp"

FingerSaber modManager;
extern modloader::ModInfo modInfo;

void FingerSaber::InstallHooks()
{
    _Hook_SceneManager_SetActiveScene();
    _Hook_MultiplayerSpectatorController_SwitchToSpectatingSpot();
    _Hook_SaberModelController_Init();
    _Hook_GamePause_Pause();
    _Hook_GamePause_WillResume();
    _Hook_MultiplayerLocalActivePlayerGameplayManager_PerformPlayerFail();
    _Hook_BoneVisualization_Update();

    _Hook_menu_saber_functionality();
}

const UnityEngine::Color defaultRightColor{0.156863, 0.556863, 0.823529, 1.000000};
const UnityEngine::Color defaultLeftColor{0.784314, 0.078431, 0.078431, 1.000000};

void FingerSaber::update_scoreSubmission()
{
    MetaCore::Game::SetScoreSubmission(MOD_ID, !getModConfig().ModEnabled.GetValue());
}

void FingerSaber::_Destroy_OculusHands()
{
    DestroyPreviewSabers();
    ResetGameplayGrace();

    auto old_HandTracking_container = UnityEngine::GameObject::Find("HandTracking_container");
    if (old_HandTracking_container)
    {
        UnityEngine::GameObject::Destroy(old_HandTracking_container);
    }

    // Regardless if destroy was initiated or not, we can assure that the handTrackingObject is nullptr,
    // as HandTracking_container is created with DontDestroyOnLoad option -> If they exists they must either exists in scene.
    handTrackingObjectsParent = nullptr;
    rightOVRHand = nullptr;
    leftOVRHand = nullptr;
    rightOVRSkeleton = nullptr;
    leftOVRSkeleton = nullptr;
    rightOVRSkeletonRenderer = nullptr;
    leftOVRSkeletonRenderer = nullptr;
    _oculusRHandIsTracked = _oculusLHandIsTracked = false;
    _rHandClickRequested = _lHandClickRequested = false;
}

void FingerSaber::_InitializeOculusHands()
{
    INFO("Oculus Hand MENU Initialization ..");

    // Only create the material if it did not exist yet
    if (leftHandSkeletonMat == nullptr || rightHandSkeletonMat == nullptr)
    {
        createNewSkeletonMaterials();
    }

    this->_Destroy_OculusHands();
    if (!leftHandSkeletonMat || !rightHandSkeletonMat)
        return;

    // Beat Saber uses UnityXR and may not configure OVRManager's hand format; negotiate it before OVRHand starts.
    const auto skeletonVersion = GlobalNamespace::OVRHand::get_GlobalHandSkeletonVersion();
    const auto pluginVersion = GlobalNamespace::OVRPlugin::get_HandSkeletonVersion();
    if (pluginVersion != skeletonVersion) {
        const bool configured = GlobalNamespace::OVRPlugin::SetHandSkeletonVersion(skeletonVersion);
        INFO("Hand skeleton format: native={} requested={} configured={}",
             static_cast<int>(pluginVersion), static_cast<int>(skeletonVersion), configured);
        if (!configured) return;
    }

    handTrackingObjectsParent = UnityEngine::GameObject::New_ctor(("HandTracking_container"));
    UnityEngine::GameObject::DontDestroyOnLoad(handTrackingObjectsParent);

    auto rightHandAnchor = UnityEngine::GameObject::New_ctor(("rightHandAnchor"));
    rightHandAnchor->get_transform()->set_parent(handTrackingObjectsParent->get_transform());

    auto rightHandTrackingGo = UnityEngine::GameObject::New_ctor(("rightHandTracking"));
    rightHandTrackingGo->get_transform()->set_parent(rightHandAnchor->get_transform());

    rightHandTrackingGo->SetActive(false);
    rightOVRHand = rightHandTrackingGo->AddComponent<GlobalNamespace::OVRHand *>();
    rightOVRHand->HandType = GlobalNamespace::OVRHand::Hand::HandRight;
    rightOVRHand->_pointerPoseRoot = handTrackingObjectsParent->get_transform();
    // UnityXR leaves OVRInput controller-in-hand state as NoHand, which makes ControllerNotInHand clear IsDataValid.
    rightOVRHand->m_showState = GlobalNamespace::OVRInput::InputDeviceShowState::Always;

    rightOVRSkeleton = rightHandTrackingGo->AddComponent<GlobalNamespace::OVRSkeleton *>();
    rightOVRSkeleton->_skeletonType = rightOVRHand->OVRSkeleton_IOVRSkeletonDataProvider_GetSkeletonType();
    rightOVRSkeleton->_updateRootPose = true;

    this->rightOVRSkeletonRenderer = rightHandTrackingGo->AddComponent<GlobalNamespace::OVRSkeletonRenderer *>();
    rightHandSkeletonMat->SetColor("_Color", defaultRightColor);
    rightOVRSkeletonRenderer->_skeletonMaterial = rightHandSkeletonMat;
    rightOVRSkeletonRenderer->_systemGestureMaterial = rightHandSkeletonMat;
    rightHandTrackingGo->SetActive(true);

    INFO("Right Handtracking stuff initialized");

    UnityEngine::GameObject *leftHandAnchor = UnityEngine::GameObject::New_ctor(("leftHandAnchor"));
    leftHandAnchor->get_transform()->set_parent(handTrackingObjectsParent->get_transform());

    auto leftHandTrackingGo = UnityEngine::GameObject::New_ctor(("leftHandTracking"));
    leftHandTrackingGo->get_transform()->set_parent(leftHandAnchor->get_transform());

    leftHandTrackingGo->SetActive(false);
    leftOVRHand = leftHandTrackingGo->AddComponent<GlobalNamespace::OVRHand *>();
    leftOVRHand->HandType = GlobalNamespace::OVRHand::Hand::HandLeft;
    leftOVRHand->_pointerPoseRoot = handTrackingObjectsParent->get_transform();
    leftOVRHand->m_showState = GlobalNamespace::OVRInput::InputDeviceShowState::Always;

    leftOVRSkeleton = leftHandTrackingGo->AddComponent<GlobalNamespace::OVRSkeleton *>();
    leftOVRSkeleton->_skeletonType = leftOVRHand->OVRSkeleton_IOVRSkeletonDataProvider_GetSkeletonType();
    leftOVRSkeleton->_updateRootPose = true;

    this->leftOVRSkeletonRenderer = leftHandTrackingGo->AddComponent<GlobalNamespace::OVRSkeletonRenderer *>();
    leftHandSkeletonMat->SetColor(("_Color"), defaultLeftColor);
    leftOVRSkeletonRenderer->_skeletonMaterial = leftHandSkeletonMat;
    leftOVRSkeletonRenderer->_systemGestureMaterial = leftHandSkeletonMat;
    leftHandTrackingGo->SetActive(true);

    update_LRTargetBone();
    INFO("Left Handtracking stuff initialized");
    INFO("OVRPlugin::GetHandTrackingEnabled() = {}", GlobalNamespace::OVRPlugin::GetHandTrackingEnabled());
}

void FingerSaber::createNewSkeletonMaterials()
{
    UnityEngine::Shader *simpleLit =
        UnityEngine::Resources::FindObjectsOfTypeAll<UnityEngine::Shader *>().front_or_default([](auto const &e)
                                                                                               { return e && e->get_name() == "Custom/SimpleLit"; });
    if (!simpleLit)
    {
        INFO("SimpleLit shader not loaded yet; deferring hand initialization");
        return;
    }
    leftHandSkeletonMat = UnityEngine::Material::New_ctor(simpleLit);
    rightHandSkeletonMat = UnityEngine::Material::New_ctor(simpleLit);
    previewHiltMat = UnityEngine::Material::New_ctor(simpleLit);
    previewHiltMat->SetColor("_Color", UnityEngine::Color{0.15f, 0.15f, 0.18f, 1.0f});

    // Keep SimpleLit bones visible in dark maps with zero bloom alpha.
    for (auto material : {leftHandSkeletonMat, rightHandSkeletonMat, previewHiltMat}) {
        material->SetFloat("_AmbientMultiplier", 0.f);
        material->SetFloat("_AmbientMinimalValue", 1.f);
        material->SetFloat("_Metallic", 0.f);
    }
}

void FingerSaber::ChangeRightSkeletonRendererColor(UnityEngine::Color col)
{
    if (rightHandSkeletonMat)
        rightHandSkeletonMat->SetColor(("_Color"), col);
}
void FingerSaber::ChangeLeftSkeletonRendererColor(UnityEngine::Color col)
{
    if (leftHandSkeletonMat)
        leftHandSkeletonMat->SetColor(("_Color"), col);
}

void FingerSaber::update_LRHandIsTracked()
{
    const bool prevEither = getEitherHandIsTracked();
    auto opticalHand = [](GlobalNamespace::OVRHand* hand, bool right) {
        if (!hand || !hand->IsTracked || !hand->IsDataValid) return false;
        const auto node = right ? GlobalNamespace::OVRPlugin::Node::HandRight : GlobalNamespace::OVRPlugin::Node::HandLeft;
        const auto controller = right ? GlobalNamespace::OVRPlugin::Node::ControllerRight : GlobalNamespace::OVRPlugin::Node::ControllerLeft;
        return !GlobalNamespace::OVRPlugin::AreHandPosesGeneratedByControllerData(GlobalNamespace::OVRPlugin::Step::Render, node) &&
               !GlobalNamespace::OVRPlugin::GetControllerIsInHand(GlobalNamespace::OVRPlugin::Step::Render, controller);
    };
    _oculusRHandIsTracked = opticalHand(rightOVRHand, true);
    _oculusLHandIsTracked = opticalHand(leftOVRHand, false);

    if (getEitherHandIsTracked() != prevEither)
    {
        INFO("Hand tracking state changed: L={} R={} (OVRPlugin enabled={})",
             _oculusLHandIsTracked, _oculusRHandIsTracked, GlobalNamespace::OVRPlugin::GetHandTrackingEnabled());
    }
}
void FingerSaber::update_LRHandClickRequested()
{
    auto isPinching = [](GlobalNamespace::OVRHand* hand) {
        return hand && (hand->GetFingerIsPinching(GlobalNamespace::OVRHand::HandFinger::Index) ||
                        hand->GetFingerPinchStrength(GlobalNamespace::OVRHand::HandFinger::Index) > 0.7f);
    };
    _rHandClickRequested = _oculusRHandIsTracked && isPinching(rightOVRHand);
    _lHandClickRequested = _oculusLHandIsTracked && isPinching(leftOVRHand);
}

void FingerSaber::disable_skeletonRender_lines(GlobalNamespace::OVRSkeletonRenderer *skeletonRenderer)
{
    if (skeletonRenderer == nullptr || skeletonRenderer->_boneVisualizations == nullptr)
        return;

    for (int i = 0; i < skeletonRenderer->_boneVisualizations->Count; i++)
    {
        auto boneVis = skeletonRenderer->_boneVisualizations->get_Item(i);
        if (boneVis && boneVis->Line)
            boneVis->Line->enabled = false;
    }
}

namespace {
    bool IsOpenXR(GlobalNamespace::OVRSkeleton* skeleton) {
        return skeleton &&
            (skeleton->_skeletonType == GlobalNamespace::OVRSkeleton::SkeletonType::XRHandLeft ||
             skeleton->_skeletonType == GlobalNamespace::OVRSkeleton::SkeletonType::XRHandRight);
    }
}

UnityEngine::Transform* FingerSaber::GetBoneTransform(GlobalNamespace::OVRSkeleton* skeleton, int bone) {
    if (!skeleton || !skeleton->IsInitialized || !skeleton->_bones ||
        bone < 0 || bone >= skeleton->_bones->Count)
        return nullptr;
    auto entry = skeleton->_bones->get_Item(bone);
    if (!entry) return nullptr;
    auto tf = entry->get_Transform();
    return tf ? tf.unsafe_ptr() : nullptr;
}

UnityEngine::Transform* FingerSaber::GetWristTransform(GlobalNamespace::OVRSkeleton* skeleton) {
    return GetBoneTransform(skeleton, FingerSaberTracking::WristBone(IsOpenXR(skeleton)));
}

UnityEngine::Transform* FingerSaber::GetPalmTransform(GlobalNamespace::OVRSkeleton* skeleton) {
    if (auto palm = GetBoneTransform(skeleton, FingerSaberTracking::PalmBone(IsOpenXR(skeleton))))
        return palm;
    return GetWristTransform(skeleton);
}

bool FingerSaber::ComputeHandModePose(bool right, UnityEngine::Vector3& outPos, UnityEngine::Quaternion& outRot) {
    auto skeleton = right ? rightOVRSkeleton : leftOVRSkeleton;
    auto bone = GetPalmTransform(skeleton);
    if (!bone) return false;

    auto baseRot = GetSaberRotation(skeleton, bone);
    auto canonicalRot = UnityEngine::Quaternion::op_Multiply(
        baseRot, UnityEngine::Quaternion::Euler(0.f, 0.f, right ? 90.f : -90.f));

    const bool straight = getModConfig().HandGripPreset.GetValue() == 1;
    const float presetPitch = straight ? 0.f : 50.f;
    const float presetForward = straight ? 0.08f : 0.00f;
    const float presetUp = straight ? 0.00f : 0.02f;

    const float totalPitch = presetPitch + getModConfig().HandSaberPitch.GetValue();
    const float yaw = getModConfig().HandSaberYaw.GetValue();
    const float forward = presetForward + getModConfig().HandSaberForwardOffset.GetValue();
    const float up = presetUp + getModConfig().HandSaberUpOffset.GetValue();

    outRot = UnityEngine::Quaternion::op_Multiply(
        canonicalRot, UnityEngine::Quaternion::Euler(-totalPitch, right ? yaw : -yaw, 0.f));

    auto fwdVec = UnityEngine::Quaternion::op_Multiply(outRot, UnityEngine::Vector3{0.f, 0.f, 1.f});
    auto upVec = UnityEngine::Quaternion::op_Multiply(outRot, UnityEngine::Vector3{0.f, 1.f, 0.f});
    const auto basePos = bone->get_position();
    outPos = UnityEngine::Vector3{
        basePos.x + fwdVec.x * forward + upVec.x * up,
        basePos.y + fwdVec.y * forward + upVec.y * up,
        basePos.z + fwdVec.z * forward + upVec.z * up
    };
    return true;
}

namespace {
    constexpr float kGameplayGraceSeconds = 0.15f;

    UnityEngine::GameObject* CreatePreviewSaber(const char* name, UnityEngine::Material* bladeMat, UnityEngine::Material* hiltMat) {
        auto root = UnityEngine::GameObject::New_ctor(name);

        auto addPart = [&](UnityEngine::Vector3 pos, UnityEngine::Vector3 scale, UnityEngine::Material* mat) {
            auto partW = UnityEngine::GameObject::CreatePrimitive(UnityEngine::PrimitiveType::Cylinder);
            if (!partW) return;
            auto part = partW.unsafe_ptr();
            // Strip primitive colliders so preview blades never block BSML UI raycasts.
            if (auto col = part->GetComponent<UnityEngine::Collider*>()) {
                UnityEngine::Object::Destroy(col);
            }
            auto tf = part->get_transform();
            tf->SetParent(root->get_transform(), false);
            tf->set_localRotation(UnityEngine::Quaternion::Euler(90.f, 0.f, 0.f));
            tf->set_localScale(scale);
            tf->set_localPosition(pos);
            if (auto mr = part->GetComponent<UnityEngine::MeshRenderer*>()) {
                if (mat) mr->set_sharedMaterial(mat);
            }
        };

        addPart(UnityEngine::Vector3{0.f, 0.f, 0.50f}, UnityEngine::Vector3{0.028f, 0.50f, 0.028f}, bladeMat);
        addPart(UnityEngine::Vector3{0.f, 0.f, -0.075f}, UnityEngine::Vector3{0.036f, 0.075f, 0.036f}, hiltMat ? hiltMat : bladeMat);

        root->SetActive(false);
        return root;
    }
}

void FingerSaber::DestroyPreviewSabers() {
    if (previewSaberL && previewSaberL->m_CachedPtr.m_value) {
        UnityEngine::Object::Destroy(previewSaberL);
    }
    if (previewSaberR && previewSaberR->m_CachedPtr.m_value) {
        UnityEngine::Object::Destroy(previewSaberR);
    }
    previewSaberL = nullptr;
    previewSaberR = nullptr;
}

void FingerSaber::SetSettingsPreviewActive(bool active) {
    isSettingsPreviewActive = active;
    if (!active) {
        DestroyPreviewSabers();
        return;
    }
    if (!leftHandSkeletonMat || !rightHandSkeletonMat || !previewHiltMat) {
        createNewSkeletonMaterials();
    }
    if (!previewSaberL || !previewSaberL->m_CachedPtr.m_value) {
        previewSaberL = CreatePreviewSaber("FingerSaberPreviewL", leftHandSkeletonMat, previewHiltMat);
    }
    if (!previewSaberR || !previewSaberR->m_CachedPtr.m_value) {
        previewSaberR = CreatePreviewSaber("FingerSaberPreviewR", rightHandSkeletonMat, previewHiltMat);
    }
}

void FingerSaber::UpdatePreviewSaber(bool right) {
    if (!isSettingsPreviewActive || is_scene_GameCore) return;
    auto go = right ? previewSaberR : previewSaberL;
    if (!go || !go->m_CachedPtr.m_value) return;

    if (!getModConfig().ModEnabled.GetValue() || !getModConfig().HandMode.GetValue() || !getHandIsTracked(right)) {
        go->SetActive(false);
        return;
    }

    UnityEngine::Vector3 pos;
    UnityEngine::Quaternion rot;
    if (!ComputeHandModePose(right, pos, rot)) {
        go->SetActive(false);
        return;
    }
    go->SetActive(true);
    auto tf = go->get_transform();
    tf->set_position(pos);
    tf->set_rotation(rot);
}

void FingerSaber::RecordGameplayPose(bool right, UnityEngine::Vector3 /*pos*/, UnityEngine::Quaternion /*rot*/) {
    const float now = UnityEngine::Time::get_unscaledTime();
    if (right) {
        lastGameplayPoseTimeR = now;
        hasLastGameplayPoseR = true;
    } else {
        lastGameplayPoseTimeL = now;
        hasLastGameplayPoseL = true;
    }
}

bool FingerSaber::HasValidGameplayGrace(bool right) const {
    const bool has = right ? hasLastGameplayPoseR : hasLastGameplayPoseL;
    const float lastTime = right ? lastGameplayPoseTimeR : lastGameplayPoseTimeL;
    return has && (UnityEngine::Time::get_unscaledTime() - lastTime) <= kGameplayGraceSeconds;
}

void FingerSaber::ResetGameplayGrace() {
    hasLastGameplayPoseL = false;
    hasLastGameplayPoseR = false;
    bothHandsLostSince = -1.f;
    prevMenuPressed = false;
}

UnityEngine::Quaternion FingerSaber::GetSaberRotation(GlobalNamespace::OVRSkeleton* skeleton, UnityEngine::Transform* bone) {
    // OpenXR joints already point along Unity forward; legacy OVR joints use mirrored X-forward.
    const auto rotation = bone->get_rotation();
    if (IsOpenXR(skeleton)) return rotation;
    const bool left = skeleton->_skeletonType == GlobalNamespace::OVRSkeleton::SkeletonType::HandLeft;
    return UnityEngine::Quaternion::op_Multiply(rotation, UnityEngine::Quaternion::Euler(left ? 180.f : 0.f, 90.f, 0.f));
}

void FingerSaber::update_LRTargetBone()
{
    const int leftTarget = FingerSaberTracking::SanitizeTarget(getModConfig().LeftHandTargetIdx.GetValue());
    const int rightTarget = FingerSaberTracking::SanitizeTarget(getModConfig().RightHandTargetIdx.GetValue());
    leftHand_isTargetHandRight = leftTarget >= 5;
    rightHand_isTargetHandLeft = rightTarget >= 5;
    leftTargetBone = FingerSaberTracking::TipBone(leftTarget, IsOpenXR(leftHand_isTargetHandRight ? rightOVRSkeleton : leftOVRSkeleton));
    rightTargetBone = FingerSaberTracking::TipBone(rightTarget, IsOpenXR(rightHand_isTargetHandLeft ? leftOVRSkeleton : rightOVRSkeleton));
}


