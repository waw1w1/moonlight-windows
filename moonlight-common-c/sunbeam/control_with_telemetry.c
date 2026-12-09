// Keep the upstream submodule intact while using its private encrypted sender.
#include "../moonlight-common-c/src/ControlStream.c"
#include "extensions.h"

// Reserved gap between UTF-8 and gamepad channels. Keep statistics ordered
// independently of urgent control traffic. Older peers may only offer channel 0.
#define TELEMETRY_CHANNEL 0x07

static bool controlChannelHasRoom(uint8_t target, unsigned limit) {
    unsigned pending = 0;
    PltLockMutex(&enetMutex);
    if (peer && peer->state == ENET_PEER_STATE_CONNECTED) {
        uint8_t channel = peer->channelCount > target ? target : CTRL_CHANNEL_GENERIC;
        ENetList* lists[] = { &peer->outgoingSendReliableCommands, &peer->sentReliableCommands,
                              &peer->outgoingCommands };
        for (unsigned i = 0; i < 3 && pending < limit; i++) {
            for (ENetListIterator it = enet_list_begin(lists[i]); it != enet_list_end(lists[i]);
                 it = enet_list_next(it)) {
                ENetOutgoingCommand* cmd = (ENetOutgoingCommand*)it;
                if (cmd->packet && cmd->command.header.channelID == channel &&
                    (cmd->packet->flags & ENET_PACKET_FLAG_RELIABLE) && ++pending == limit) break;
            }
        }
    }
    else pending = limit;
    PltUnlockMutex(&enetMutex);
    return pending < limit;
}

void MoonbeamSendTelemetry(const uint32_t fields[14]) {
    if (!encryptedControlStream || !IS_SUNSHINE()) return;
    uint32_t bytes[14];
    for (int i = 0; i < 14; i++) bytes[i] = BE32(fields[i]);
    // Only the independent reporter sends here. Never replay stale windows on
    // congestion. Sequence numbers advance even if a sample cannot be queued.
    if (controlChannelHasRoom(TELEMETRY_CHANNEL, 2)) {
        sendMessageAndForget(0x5510, sizeof(bytes), bytes, TELEMETRY_CHANNEL, ENET_PACKET_FLAG_RELIABLE, false);
    }
}

static bool repairAdvertised;

static atomic_bool telemetryEnabled;

void MoonbeamConfigure(bool telemetry, bool enabled) {
    atomic_store(&telemetryEnabled, telemetry);
    repairAdvertised = enabled;
}

bool videoRepairAvailable(void) {
    return repairAdvertised && encryptedControlStream && IS_SUNSHINE() && peer != NULL;
}

// Separate reliable sequences let a fast retry overtake a lost first request.
// ENet may retransmit already committed commands. Never remove them selectively:
// that would leave a permanent hole in the reliable sequence.
#define REPAIR_FIRST_CHANNEL 0x09
#define REPAIR_RETRY_CHANNEL 0x0A

bool sendVideoRepairNow(const uint8_t payload[12], bool retry, uint64_t deadline) {
    if (!videoRepairAvailable()) return false;
    uint8_t channel = retry ? REPAIR_RETRY_CHANNEL : REPAIR_FIRST_CHANNEL;
    // With throttle zero, even reliable messages share one MTU of flight
    // allowance. Leave space for inputs and telemetry (24 x 40 bytes total).
    if (!controlChannelHasRoom(channel, retry ? 8 : 16) || PltGetMillis() >= deadline) return false;
    // Queue with the standard encrypted sender, then flush without its optional
    // 10 ms reliable backpressure loop. The worker never waits for an ACK.
    if (!sendMessageEnet(0x5511, 12, payload, channel, ENET_PACKET_FLAG_RELIABLE, true)) return false;
    flushInputOnControlStream();
    return true;
}

void logRepairSenderDrops(void);
void snapshotVideoRepair(uint32_t sequence, uint32_t fields[8]);

void MoonbeamSendRepairStats(uint32_t seq) {
    if (!videoRepairAvailable()) return;
    uint32_t fields[8];
    snapshotVideoRepair((uint32_t)seq, fields);
    logRepairSenderDrops();
    // Keep diagnostic retries independent of the existing 0x5510 stream.
    const uint8_t channel = 0x08;
    if (controlChannelHasRoom(channel, 2)) {
        sendMessageAndForget(0x5512, sizeof(fields), fields, channel, ENET_PACKET_FLAG_RELIABLE, false);
    }
}

// The reporter outlives neither the video stream nor the control connection.
// Counters continue to produce a window even when no new frames arrive.
#ifdef _WIN32
static SRWLOCK sampleLock = SRWLOCK_INIT;
static void lockSample(void) { AcquireSRWLockExclusive(&sampleLock); }
static void unlockSample(void) { ReleaseSRWLockExclusive(&sampleLock); }
#else
#include <pthread.h>
static pthread_mutex_t sampleLock = PTHREAD_MUTEX_INITIALIZER;
static void lockSample(void) { pthread_mutex_lock(&sampleLock); }
static void unlockSample(void) { pthread_mutex_unlock(&sampleLock); }
#endif
static struct {
    uint64_t decodeUs, lastReceive, lastRender, maxGap;
    uint32_t received, rendered, decoded, lost, maxLoss;
} sample;
static PLT_THREAD reporter;
static bool reporterStarted;

void MoonbeamFrameReceived(uint32_t lost) {
    if (!atomic_load(&telemetryEnabled)) return;
    lockSample();
    sample.received++;
    sample.lost += lost;
    if (lost > sample.maxLoss) sample.maxLoss = lost;
    sample.lastReceive = PltGetMillis();
    unlockSample();
}

void MoonbeamFrameDecoded(uint64_t durationUs) {
    if (!atomic_load(&telemetryEnabled)) return;
    lockSample();
    sample.decoded++;
    sample.decodeUs += durationUs;
    unlockSample();
}

void MoonbeamFrameRendered(void) {
    if (!atomic_load(&telemetryEnabled)) return;
    lockSample();
    uint64_t now = PltGetMillis();
    if (sample.lastRender && now - sample.lastRender > sample.maxGap)
        sample.maxGap = now - sample.lastRender;
    sample.lastRender = now;
    sample.rendered++;
    unlockSample();
}

static uint32_t roundedRatio(uint64_t numerator, uint64_t denominator) {
    return denominator ? (uint32_t)((numerator + denominator / 2) / denominator) : UINT32_MAX;
}

static void reportStream(void* context) {
    uint32_t sequence = 0;
    uint64_t start = PltGetMillis();
    while (!PltIsThreadInterrupted(&reporter)) {
        PltSleepMsInterruptible(&reporter, 1000);
        if (PltIsThreadInterrupted(&reporter)) break;
        if (atomic_load(&telemetryEnabled)) {
            uint32_t rtt, jitter;
            bool haveRtt = LiGetEstimatedRttInfo(&rtt, &jitter);
            lockSample();
            uint64_t now = PltGetMillis();
            uint32_t window = (uint32_t)(now - start), total = sample.received + sample.lost;
            uint64_t gap = now - sample.lastRender;
            uint32_t fields[14] = {1, sequence, window, sample.lost, total,
                roundedRatio(sample.received * 100000ULL, window),
                roundedRatio(sample.rendered * 100000ULL, window),
                roundedRatio(sample.decodeUs, sample.decoded * 10ULL),
                haveRtt ? rtt * 100 : UINT32_MAX, haveRtt ? jitter * 100 : UINT32_MAX,
                sample.maxLoss, sample.lastRender ? (uint32_t)(gap > sample.maxGap ? gap : sample.maxGap) : UINT32_MAX,
                roundedRatio(sample.lost * 10000ULL, total),
                sample.lastReceive ? (uint32_t)(now - sample.lastReceive) : UINT32_MAX};
            sample.received = sample.rendered = sample.decoded = sample.lost = sample.maxLoss = 0;
            sample.decodeUs = sample.maxGap = 0;
            start = now;
            unlockSample();
            MoonbeamSendTelemetry(fields);
        }
        if (repairAdvertised) MoonbeamSendRepairStats(sequence);
        sequence++;
    }
}

void MoonbeamStartReporter(void) {
    if (atomic_load(&telemetryEnabled) || repairAdvertised) {
        lockSample();
        memset(&sample, 0, sizeof(sample));
        unlockSample();
        reporterStarted = PltCreateThread("SunbeamStats", reportStream, NULL, &reporter) == 0;
    }
}

void MoonbeamStopReporter(void) {
    if (reporterStarted) {
        PltInterruptThread(&reporter);
        PltJoinThread(&reporter);
        reporterStarted = false;
    }
}
