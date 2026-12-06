#pragma once

#include "config-utils/shared/config-utils.hpp"

DECLARE_CONFIG(ModConfig) {

    CONFIG_VALUE(PlatformHeightOffsetMeters,   float, "platformHeightOffsetMeters",   -0.34f);
    CONFIG_VALUE(PlatformDistanceOffsetMeters, float, "platformDistanceOffsetMeters", -0.25f);

    CONFIG_VALUE(AutoPause, bool, "AutoPause", true);

    CONFIG_VALUE(handRendering, bool, "handRendering", true);
    CONFIG_VALUE(OtherHandClicks, bool, "OtherHandClicks", false);
    CONFIG_VALUE(ModEnabled, bool, "ModEnabled", true);
    CONFIG_VALUE(HandMode, bool, "HandMode", true);
    CONFIG_VALUE(ConfigVersion, int, "ConfigVersion", 0);
    CONFIG_VALUE(HandGripPreset, int, "HandGripPreset", 0);
    CONFIG_VALUE(HandSaberPitch, float, "HandSaberPitch", 0.0f);
    CONFIG_VALUE(HandSaberYaw, float, "HandSaberYaw", 0.0f);
    CONFIG_VALUE(HandSaberForwardOffset, float, "HandSaberForwardOffset", 0.0f);
    CONFIG_VALUE(HandSaberUpOffset, float, "HandSaberUpOffset", 0.0f);
    CONFIG_VALUE(SmoothedMenuHands, bool, "SmoothedMenuHands", true);
    CONFIG_VALUE(LeftHandTargetIdx,  int, "LeftHandTargetIdx",  1);
    CONFIG_VALUE(RightHandTargetIdx, int, "RightHandTargetIdx", 1);
};