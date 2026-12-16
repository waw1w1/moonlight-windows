#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Immutable from before LiStartConnection until after LiStopConnection.
// The receiver copies authenticated packets before returning to common-c.
typedef struct {
    bool telemetry, repair, feedback, assist;
    uint32_t localVersion, patternVersion, statsVersion;
    void* context;
    void (*receiveUpdate)(void* context, const uint8_t* bytes, int length);
} MoonbeamFeatures;

typedef struct {
    uint64_t endMs, bytes, decodeUs, hostTenths;
    uint32_t durationMs, received, rendered, lost, decoded, hostSamples;
    uint32_t rtt, jitter;
    bool haveRtt;
} MoonbeamStreamSample;

void MoonbeamConfigure(const MoonbeamFeatures* features);
void MoonbeamFrameReceived(uint32_t lost, uint32_t hostTenths);
void MoonbeamFrameSubmitted(uint32_t frame);
void MoonbeamFrameDecoded(uint64_t durationUs);
void MoonbeamFrameRendered(void);
void MoonbeamCountStreamBytes(int size);
MoonbeamStreamSample MoonbeamLatestSample(void);
void MoonbeamStartReporter(void);
void MoonbeamStopReporter(void);
void MoonbeamSendRepairStats(uint32_t sequence);
void MoonbeamSendTelemetry(const uint32_t fields[14]);

enum { MB_READY = 1, MB_APPLIED = 2, MB_RESET = 3, MB_MISSING = 4 };
bool MoonbeamCanUpdate(void);
void MoonbeamSendUpdateStatus(uint32_t status, uint32_t sequence, uint32_t frame,
                             uint32_t width, uint32_t height);
void MoonbeamSendUpdateStats(const uint32_t sample[16]);

bool MoonbeamCanUseMicrophone(void);
bool MoonbeamConfigureMicrophone(bool enabled);
uint32_t MoonbeamMicrophoneStatus(void);
bool MoonbeamSendMicrophone(const uint8_t frame[168]);
#ifdef __cplusplus
}
#endif
