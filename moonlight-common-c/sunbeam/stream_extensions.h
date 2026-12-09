#pragma once
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

void MoonbeamConfigureStream(bool repair, bool telemetry);
void MoonbeamSendTelemetry(const uint32_t fields[14]);
void MoonbeamSendRepairStats(uint32_t sequence);

#ifdef __cplusplus
}
#endif
