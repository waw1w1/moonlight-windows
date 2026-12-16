// Keep common-c's authenticated receive path, encryption and packet ownership.
#include "../moonlight-common-c/src/Limelight-internal.h"
#include "extensions.h"

static MoonbeamFeatures features;
static _Atomic uint32_t streamBytes, microphoneStatus;

void MoonbeamCountStreamBytes(int size) {
    if (size > 0) atomic_fetch_add_explicit(&streamBytes, (uint32_t)size, memory_order_relaxed);
}

static int receiveControlTcp(SOCKET s, char* data, int size, int flags) {
    int result = (int)recv(s, data, size, flags);
    MoonbeamCountStreamBytes(result);
    return result;
}

static bool decryptWithExtensions(PPLT_CRYPTO_CONTEXT ctx, int algorithm, int flags,
        unsigned char channel, unsigned int sequence, unsigned char* key, int keyLength,
        unsigned char* iv, int ivLength, unsigned char* tag, int tagLength,
        unsigned char* input, int inputLength, unsigned char* output, int* length);

#define isControlDataInTransit upstreamControlDataInTransit
#define recv receiveControlTcp
#define PltDecryptMessage decryptWithExtensions
#include "../moonlight-common-c/src/ControlStream.c"
#undef PltDecryptMessage
#undef recv
#undef isControlDataInTransit

// ENet counts complete control datagrams, including repeats and ACKs. A
// modulo-32-bit delta is enough for one second, even at the maximum bitrate.
static uint64_t takeStreamBytes(uint32_t* previous) {
    PltLockMutex(&enetMutex);
    uint32_t control = client ? client->totalReceivedData : 0;
    PltUnlockMutex(&enetMutex);
    uint32_t delta = control - *previous;
    *previous = control;
    return (uint64_t)delta + atomic_exchange_explicit(&streamBytes, 0, memory_order_relaxed);
}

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

// These channels are in the reserved range below CTRL_CHANNEL_GAMEPAD_BASE.
#define LOCAL_STATE_CHANNEL  0x0C
#define LOCAL_FAST_CHANNEL   0x0D
#define LOCAL_RETRY_CHANNEL  0x0E
#define LOCAL_STATS_CHANNEL  0x0F

// Only the local update worker chooses the ACK route during a session.
static uint32_t lastApplied;
static uint64_t nextReliableAck;

void MoonbeamConfigure(const MoonbeamFeatures* enabled) {
    features = *enabled;
    lastApplied = 0;
    nextReliableAck = 0;
    atomic_store(&microphoneStatus, 0);
}

static bool controlV2(void) {
    return encryptedControlStream && IS_SUNSHINE() && (EncryptionFeaturesEnabled & SS_ENC_CONTROL_V2) && peer;
}

bool MoonbeamCanUseMicrophone(void) {
    return features.assist && controlV2();
}

bool MoonbeamConfigureMicrophone(bool enabled) {
    if (!MoonbeamCanUseMicrophone()) return false;
    // Only microphone changes are sent. Keep the keyboard flag and tap ID zero.
    // The SDL event thread serializes these reliable messages on the mouse channel.
    uint32_t fields[] = { BE32(1), BE32(enabled ? 2u : 0u), 0 };
    atomic_store(&microphoneStatus, 0);
    return sendMessageEnet(0x5517, sizeof(fields), fields, CTRL_CHANNEL_MOUSE,
                           ENET_PACKET_FLAG_RELIABLE, false);
}

uint32_t MoonbeamMicrophoneStatus(void) {
    return atomic_load(&microphoneStatus);
}

bool MoonbeamSendMicrophone(const uint8_t frame[168]) {
    return MoonbeamCanUseMicrophone() && atomic_load(&microphoneStatus) == 1 &&
           sendMessageEnet(0x5518, 168, frame, LOCAL_FAST_CHANNEL, ENET_PACKET_FLAG_UNSEQUENCED, false);
}

bool MoonbeamCanUpdate(void) {
    return features.localVersion && features.receiveUpdate && controlV2();
}

// InputStream waits for reliable traffic before injecting UTF-8 text. A
// stream of status packets must never extend that keyboard ordering barrier.
bool isControlDataInTransit(void) {
    if (!MoonbeamCanUpdate()) return upstreamControlDataInTransit();
    bool pending = false;
    PltLockMutex(&enetMutex);
    if (peer->state == ENET_PEER_STATE_CONNECTED && peer->reliableDataInTransit) {
        ENetList* list = &peer->sentReliableCommands;
        for (ENetListIterator it = enet_list_begin(list); it != enet_list_end(list); it = enet_list_next(it)) {
            ENetOutgoingCommand* cmd = (ENetOutgoingCommand*)it;
            uint8_t channel = cmd->command.header.channelID;
            if (cmd->packet && channel != LOCAL_STATE_CHANNEL && channel != LOCAL_FAST_CHANNEL &&
                channel != LOCAL_RETRY_CHANNEL && channel != LOCAL_STATS_CHANNEL) {
                pending = true;
                break;
            }
        }
    }
    PltUnlockMutex(&enetMutex);
    return pending;
}

static uint32_t localThrottle(void) {
    PltLockMutex(&enetMutex);
    uint32_t value = peer && peer->state == ENET_PEER_STATE_CONNECTED ? peer->packetThrottle : UINT32_MAX;
    PltUnlockMutex(&enetMutex);
    return value;
}

// Inspect the authenticated control V2 header before common-c removes the
// length field. Never decode, draw or make a blocking send on this thread.
static void handleExtension(const unsigned char* bytes, int length) {
    if (length < 4 || bytes[1] != 0x55) return;
    int size = bytes[2] | (bytes[3] << 8);
    if (bytes[0] == 0x19 && length == 20 && size == 16 && MoonbeamCanUseMicrophone()) {
        uint32_t fields[4];
        memcpy(fields, bytes + 4, sizeof(fields));
        if (BE32(fields[0]) == 1 && fields[1] == 0 && BE32(fields[2]) <= 10000 && BE32(fields[3]) <= 2)
            atomic_store(&microphoneStatus, BE32(fields[3]));
    }
    else if (bytes[0] == 0x14 && MoonbeamCanUpdate()) {
        int limit = features.localVersion >= 2 ? 832 : 1100;
        // A zero-length notification requests fallback without forwarding invalid data.
        features.receiveUpdate(features.context, bytes + 4, size == length - 4 && size <= limit ? size : 0);
    }
}

static bool decryptWithExtensions(PPLT_CRYPTO_CONTEXT ctx, int algorithm, int flags,
        unsigned char channel, unsigned int sequence, unsigned char* key, int keyLength,
        unsigned char* iv, int ivLength, unsigned char* tag, int tagLength,
        unsigned char* input, int inputLength, unsigned char* output, int* length) {
    if (!PltDecryptMessage(ctx, algorithm, flags, channel, sequence, key, keyLength, iv, ivLength,
                           tag, tagLength, input, inputLength, output, length)) return false;
    handleExtension(output, *length);
    return true;
}

void MoonbeamSendUpdateStatus(uint32_t status, uint32_t seq, uint32_t frame, uint32_t width, uint32_t height) {
    if (!MoonbeamCanUpdate() || status < 1 || status > (features.localVersion >= 2 ? 4u : 3u)) return;
    uint32_t fields[] = { BE32(features.localVersion), BE32((uint32_t)status), BE32((uint32_t)seq),
                          BE32((uint32_t)frame), BE32((uint32_t)width), BE32((uint32_t)height) };
    uint8_t channel = LOCAL_STATE_CHANNEL;
    uint32_t flags = ENET_PACKET_FLAG_RELIABLE;
    if (status == 4) {
        // Missing data mask shares a channel only with unsequenced APPLIEDs.
        if (width <= 0 || width > UINT16_MAX || height || peer->channelCount <= LOCAL_FAST_CHANNEL ||
            !controlChannelHasRoom(LOCAL_FAST_CHANNEL, 2)) return;
        channel = LOCAL_FAST_CHANNEL;
    }
    else if (status == 2) {
        // An already applied sequence arriving again is the host retrying
        // its final snapshot. Upgrade one ACK, never delay or duplicate it.
        uint64_t now = PltGetMillis();
        bool retry = lastApplied == (uint32_t)seq;
        lastApplied = (uint32_t)seq;
        channel = LOCAL_FAST_CHANNEL;
        flags = ENET_PACKET_FLAG_UNSEQUENCED;
        if (now >= nextReliableAck && peer->channelCount > LOCAL_RETRY_CHANNEL) {
            bool throttled = localThrottle() <= 24;
            // At 65–75 Hz the previous ACK can still be in flight after a
            // 14 ms RTT. Allow one overlapping V3/V4 ACK, never wait for a slot.
            bool rapid = features.localVersion >= 3 && throttled;
            if ((retry || throttled) && controlChannelHasRoom(LOCAL_RETRY_CHANNEL, rapid ? 2 : 1)) {
                channel = LOCAL_RETRY_CHANNEL;
                flags = ENET_PACKET_FLAG_RELIABLE;
                nextReliableAck = now + (rapid ? 12 : 32);
            }
        }
    }
    else {
        // Keep READY and RESET ordered. Reserve a second slot for RESET.
        if (!controlChannelHasRoom(channel, status == 3 ? 2 : 1)) return;
        if (status == 3) lastApplied = 0;
    }
    // Batch=true bypasses the reliable sender's optional 10 ms wait.
    if (sendMessageEnet(0x5515, sizeof(fields), fields, channel, flags, true))
        flushInputOnControlStream();
}

void MoonbeamSendUpdateStats(const uint32_t sample[16]) {
    if (!features.statsVersion || !MoonbeamCanUpdate() || sample[0] != features.statsVersion ||
        peer->channelCount <= LOCAL_STATS_CHANNEL || !controlChannelHasRoom(LOCAL_STATS_CHANNEL, 1)) return;
    uint32_t fields[16];
    for (unsigned i = 0; i < 16; i++) fields[i] = BE32(sample[i]);
    fields[9] = BE32(localThrottle());
    if (sendMessageEnet(0x5516, sizeof(fields), fields, LOCAL_STATS_CHANNEL, ENET_PACKET_FLAG_RELIABLE, true))
        flushInputOnControlStream();
}

bool networkFeedbackAvailable(void) {
    return features.feedback && encryptedControlStream && IS_SUNSHINE() && peer != NULL;
}

void sendNetworkFeedback(const uint32_t fields[16]) {
    const uint8_t channel = 0x0B;
    if (networkFeedbackAvailable() && controlChannelHasRoom(channel, 2) &&
        sendMessageEnet(0x5513, 64, fields, channel, ENET_PACKET_FLAG_RELIABLE, true)) {
        flushInputOnControlStream();
    }
}

bool videoRepairAvailable(void) {
    return features.repair && encryptedControlStream && IS_SUNSHINE() && peer != NULL;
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
    MoonbeamStreamSample window;
    uint64_t lastReceive, lastRender, maxGap;
    uint32_t maxLoss;
} sample;
static MoonbeamStreamSample latest;
static PLT_THREAD reporter;
static uint32_t initialControlBytes;
static bool reporterStarted;

MoonbeamStreamSample MoonbeamLatestSample(void) {
    lockSample();
    MoonbeamStreamSample result = latest;
    unlockSample();
    return result;
}

void MoonbeamFrameReceived(uint32_t lost, uint32_t hostTenths) {
    lockSample();
    sample.window.received++;
    sample.window.lost += lost;
    if (hostTenths) {
        sample.window.hostTenths += hostTenths;
        sample.window.hostSamples++;
    }
    if (lost > sample.maxLoss) sample.maxLoss = lost;
    sample.lastReceive = PltGetMillis();
    unlockSample();
}

void MoonbeamFrameDecoded(uint64_t durationUs) {
    lockSample();
    sample.window.decoded++;
    sample.window.decodeUs += durationUs;
    unlockSample();
}

void MoonbeamFrameRendered(void) {
    lockSample();
    uint64_t now = PltGetMillis();
    if (sample.lastRender && now - sample.lastRender > sample.maxGap)
        sample.maxGap = now - sample.lastRender;
    sample.lastRender = now;
    sample.window.rendered++;
    unlockSample();
}

static uint32_t roundedRatio(uint64_t numerator, uint64_t denominator) {
    return denominator ? (uint32_t)((numerator + denominator / 2) / denominator) : UINT32_MAX;
}

static void reportStream(void* context) {
    uint32_t sequence = 0, control = initialControlBytes;
    uint64_t start = PltGetMillis();
    while (!PltIsThreadInterrupted(&reporter)) {
        PltSleepMsInterruptible(&reporter, 1000);
        if (PltIsThreadInterrupted(&reporter)) break;
        uint32_t rtt = 0, jitter = 0;
        bool haveRtt = LiGetEstimatedRttInfo(&rtt, &jitter);
        uint64_t bytes = takeStreamBytes(&control);

        lockSample();
        uint64_t now = PltGetMillis();
        latest = sample.window;
        latest.endMs = now;
        latest.bytes = bytes;
        latest.durationMs = (uint32_t)(now - start);
        latest.rtt = rtt;
        latest.jitter = jitter;
        latest.haveRtt = haveRtt;
        uint32_t window = latest.durationMs, total = latest.received + latest.lost;
        uint64_t gap = now - sample.lastRender;
        uint32_t fields[14] = {1, sequence, window, latest.lost, total,
            roundedRatio(latest.received * 100000ULL, window),
            roundedRatio(latest.rendered * 100000ULL, window),
            roundedRatio(latest.decodeUs, latest.decoded * 10ULL),
            haveRtt ? rtt * 100 : UINT32_MAX, haveRtt ? jitter * 100 : UINT32_MAX,
            sample.maxLoss, sample.lastRender ? (uint32_t)(gap > sample.maxGap ? gap : sample.maxGap) : UINT32_MAX,
            roundedRatio(latest.lost * 10000ULL, total),
            sample.lastReceive ? (uint32_t)(now - sample.lastReceive) : UINT32_MAX};
        memset(&sample.window, 0, sizeof(sample.window));
        sample.maxLoss = 0;
        sample.maxGap = 0;
        start = now;
        unlockSample();

        if (features.telemetry) MoonbeamSendTelemetry(fields);
        if (features.repair) MoonbeamSendRepairStats(sequence);
        sequence++;
    }
}

void MoonbeamStartReporter(void) {
    // Set the baseline before the receive thread can contribute to the first window.
    initialControlBytes = 0;
    takeStreamBytes(&initialControlBytes);
    lockSample();
    memset(&sample, 0, sizeof(sample));
    memset(&latest, 0, sizeof(latest));
    unlockSample();
    reporterStarted = PltCreateThread("SunbeamStats", reportStream, NULL, &reporter) == 0;
}

void MoonbeamStopReporter(void) {
    if (reporterStarted) {
        PltInterruptThread(&reporter);
        PltJoinThread(&reporter);
        reporterStarted = false;
    }
}
