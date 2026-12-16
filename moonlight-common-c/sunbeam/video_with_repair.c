// Compile the upstream queue here so expiry uses its normal FEC reporting and cleanup.
#include "extensions.h"
#include "repair_queue.h"
#include "repair_sender.h"

#ifdef __linux__
#include "repair_receive.h"
#else
// Winsock supplies read time here, so apply the conservative no-kernel-timestamp
// path used by Android. Only wait until the next repair timer or socket event.
static int startRepairSocket(SOCKET s, int timeout) {
    repairStart(repairSender.running);
    return setNonFatalRecvTimeoutMs(s, timeout);
}

static int receiveWithRepair(PRTP_VIDEO_QUEUE q, SOCKET s, char* data, int size, bool useSelect,
                             struct sockaddr_storage* remote, SOCKADDR_LEN* addrLen) {
    if (!repair.enabled) return recvUdpSocket(s, data, size, useSelect, remote, addrLen);
    int wait = repairTick(q, PltGetMillis());
    struct pollfd fd = { .fd = s, .events = POLLIN };
    int ready = pollSockets(&fd, 1, wait);
    if (ready <= 0) return ready;
    int n = recvfrom(s, data, size, 0, (struct sockaddr*)remote, addrLen);
    if (n == SOCKET_ERROR && (WSAGetLastError() == WSAECONNRESET || WSAGetLastError() == WSAEMSGSIZE))
        return 0;
    if (n > 0) {
        repair.arrivalMs = PltGetMillis();
        repair.haveArrival = true;
        repairRecordReceive(repair.arrivalMs);
        if ((repair.count && repair.arrivalMs >= repair.groups[0].deadline) ||
            (repair.nextBlockDeadline && repair.arrivalMs >= repair.nextBlockDeadline))
            repairTick(q, repair.arrivalMs);
    }
    return n;
}

#define addWithRepairBatch repairAdd
#define discardRepairBatch() ((void)0)
#endif

// Both socket implementations count each datagram once, before FEC and
// decryption. Reordering is measured only after the upstream RTP checks.
static int receiveVideo(SOCKET s, char* data, int size, bool useSelect,
                        struct sockaddr_storage* remote, SOCKADDR_LEN* addrLen, PRTP_VIDEO_QUEUE q) {
    int result = receiveWithRepair(q, s, data, size, useSelect, remote, addrLen);
    MoonbeamCountStreamBytes(result);
    if (feedbackReporter.running && result >= 0) {
        feedback.window.bytes += (uint32_t)result;
        feedbackPoll(PltGetMillis());
    }
    return result;
}

static int addVideoPacket(PRTP_VIDEO_QUEUE q, PRTP_PACKET p, int length, PRTPV_QUEUE_ENTRY e) {
    if (feedbackReporter.running) {
        if (feedback.haveHighest && isBefore16(p->sequenceNumber, feedback.highest))
            feedback.window.reordered++;
        else {
            feedback.highest = p->sequenceNumber;
            feedback.haveHighest = true;
        }
    }
    return addWithRepairBatch(q, p, length, e);
}

// Authenticate recent late packets to measure late repairs. The queue still
// rejects them, and unauthenticated header values never affect feedback.
static uint32_t feedbackFrameFloor(PRTP_VIDEO_QUEUE q) {
    uint32_t current = RtpvGetCurrentFrameNumber(q);
    return feedbackReporter.running && repair.enabled ? (current > 8 ? current - 8 : 0) : current;
}

static void cleanupWithRepair(PRTP_VIDEO_QUEUE q) {
    discardRepairBatch();
    repairClear();
    RtpvCleanupQueue(q);
}

// Only hook the video receiver. The upstream submodule and audio socket are unchanged.
#define startVideoStream startUpstreamVideo
#define stopVideoStream stopUpstreamVideo
#define setNonFatalRecvTimeoutMs startRepairSocket
#define recvUdpSocket(...) receiveVideo(__VA_ARGS__, &rtpQueue)
#define RtpvAddPacket addVideoPacket
#define RtpvGetCurrentFrameNumber feedbackFrameFloor
#define RtpvCleanupQueue cleanupWithRepair
#include "../moonlight-common-c/src/VideoStream.c"
#undef RtpvGetCurrentFrameNumber
#undef startVideoStream
#undef stopVideoStream

int startVideoStream(void* rendererContext, int drFlags) {
    startFeedback();
    if (videoRepairAvailable()) startRepairSender();
    MoonbeamStartReporter();
    int result = startUpstreamVideo(rendererContext, drFlags);
    if (result != 0) {
        MoonbeamStopReporter();
        discardRepairBatch();
        stopRepairSender();
        stopFeedback();
    }
    return result;
}

void stopVideoStream(void) {
    MoonbeamStopReporter();
    stopUpstreamVideo();
    discardRepairBatch();
    // The receive thread is joined. Discard stale work and join before control teardown.
    stopRepairSender();
    stopFeedback();
}
