#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif
void MoonbeamConfigure(bool telemetry, bool repair);
void MoonbeamFrameReceived(uint32_t lost);
void MoonbeamFrameDecoded(uint64_t durationUs);
void MoonbeamFrameRendered(void);
void MoonbeamStartReporter(void);
void MoonbeamStopReporter(void);
void MoonbeamSendRepairStats(uint32_t sequence);
void MoonbeamSendTelemetry(const uint32_t fields[14]);
#ifdef __cplusplus
}
#endif
