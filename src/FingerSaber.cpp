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

    // Keep SimpleLit bones visible in dark maps with zero bloom alpha.
    for (auto material : {leftHandSkeletonMat, rightHandSkeletonMat}) {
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

    static int nextDiagFrame = 0;
    static int diagSamples = 0;
    const int frame = UnityEngine::Time::get_frameCount();
    if (frame >= nextDiagFrame && diagSamples < 15)
    {
        nextDiagFrame = frame + 120;
        ++diagSamples;
        const bool rTrk = rightOVRHand ? rightOVRHand->IsTracked : false;
        const bool rVal = rightOVRHand ? rightOVRHand->IsDataValid : false;
        const bool rPpv = rightOVRHand ? rightOVRHand->get_IsPointerPoseValid() : false;
        const int rSt   = rightOVRHand ? static_cast<int>(rightOVRHand->_handState.Status) : -1;
        const bool rP   = rightOVRHand ? rightOVRHand->GetFingerIsPinching(GlobalNamespace::OVRHand::HandFinger::Index) : false;
        const float rS  = rightOVRHand ? rightOVRHand->GetFingerPinchStrength(GlobalNamespace::OVRHand::HandFinger::Index) : 0.f;
        const bool rByC = GlobalNamespace::OVRPlugin::AreHandPosesGeneratedByControllerData(GlobalNamespace::OVRPlugin::Step::Render, GlobalNamespace::OVRPlugin::Node::HandRight);
        const bool rInH = GlobalNamespace::OVRPlugin::GetControllerIsInHand(GlobalNamespace::OVRPlugin::Step::Render, GlobalNamespace::OVRPlugin::Node::ControllerRight);
        const bool rSkI = rightOVRSkeleton ? rightOVRSkeleton->IsInitialized : false;
        const int rB    = (rightOVRSkeleton && rightOVRSkeleton->_bones) ? rightOVRSkeleton->_bones->Count : -1;
        const int rT    = rightOVRSkeleton ? static_cast<int>(rightOVRSkeleton->_skeletonType) : -1;

        const bool lTrk = leftOVRHand ? leftOVRHand->IsTracked : false;
        const bool lVal = leftOVRHand ? leftOVRHand->IsDataValid : false;
        const bool lPpv = leftOVRHand ? leftOVRHand->get_IsPointerPoseValid() : false;
        const int lSt   = leftOVRHand ? static_cast<int>(leftOVRHand->_handState.Status) : -1;
        const bool lP   = leftOVRHand ? leftOVRHand->GetFingerIsPinching(GlobalNamespace::OVRHand::HandFinger::Index) : false;
        const float lS  = leftOVRHand ? leftOVRHand->GetFingerPinchStrength(GlobalNamespace::OVRHand::HandFinger::Index) : 0.f;
        const bool lByC = GlobalNamespace::OVRPlugin::AreHandPosesGeneratedByControllerData(GlobalNamespace::OVRPlugin::Step::Render, GlobalNamespace::OVRPlugin::Node::HandLeft);
        const bool lInH = GlobalNamespace::OVRPlugin::GetControllerIsInHand(GlobalNamespace::OVRPlugin::Step::Render, GlobalNamespace::OVRPlugin::Node::ControllerLeft);
        const bool lSkI = leftOVRSkeleton ? leftOVRSkeleton->IsInitialized : false;
        const int lB    = (leftOVRSkeleton && leftOVRSkeleton->_bones) ? leftOVRSkeleton->_bones->Count : -1;
        const int lT    = leftOVRSkeleton ? static_cast<int>(leftOVRSkeleton->_skeletonType) : -1;

        INFO("DIAG frame={} HT={} skVer={} R[trk={} val={} ppv={} st={} p={} s={:.2f} byC={} inH={} skInit={} bones={} type={}] L[trk={} val={} ppv={} st={} p={} s={:.2f} byC={} inH={} skInit={} bones={} type={}]",
             frame, GlobalNamespace::OVRPlugin::GetHandTrackingEnabled(),
             static_cast<int>(GlobalNamespace::OVRPlugin::get_HandSkeletonVersion()),
             rTrk, rVal, rPpv, rSt, rP, rS, rByC, rInH, rSkI, rB, rT,
             lTrk, lVal, lPpv, lSt, lP, lS, lByC, lInH, lSkI, lB, lT);
    }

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


