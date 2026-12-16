#pragma once

#include "../../moonlight-common-c/sunbeam/extensions.h"

// Match Android's serverinfo negotiation. Each extension is independent.
// An unknown or incomplete version chain only enables the compatible prefix.
template<class Field>
MoonbeamFeatures sunbeamFeatures(bool nvidia, Field field)
{
    MoonbeamFeatures result{};
    if (nvidia) return result;

    result.telemetry = field("SunshineTelemetryVersion") == "1";
    result.repair = field("SunshineVideoRepairVersion") == "1";
    result.feedback = field("SunshineNetworkFeedbackVersion") == "1";
    result.assist = field("SunshineStreamAssistVersion") == "1";
    if (field("SunshineLocalUpdateVersion") != "1") return result;

    result.localVersion = 1;
    if (field("SunshineAdaptiveUpdateVersion") == "2") {
        const auto pattern = field("SunshinePatternUpdateVersion");
        result.patternVersion = pattern == "3" ? 3 : pattern == "2" ? 2 : pattern == "1" ? 1 : 0;
        result.localVersion = result.patternVersion ? 3 : 2;
        if (result.patternVersion == 3 && field("SunshineHdrUpdateVersion") == "1")
            result.localVersion = 4;
    }
    if (field("SunshineLocalUpdateStatsVersion") == "1")
        result.statsVersion = result.localVersion >= 3 && field("SunshineLocalUpdateTimingVersion") == "1" ? 2 : 1;
    return result;
}
