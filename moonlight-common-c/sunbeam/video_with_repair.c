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

static void cleanupWithRepair(PRTP_VIDEO_QUEUE q) {
    discardRepairBatch();
    repairClear();
    RtpvCleanupQueue(q);
}

// Only hook the video receiver. The upstream submodule and audio socket are unchanged.
#define startVideoStream startUpstreamVideo
#define stopVideoStream stopUpstreamVideo
#define setNonFatalRecvTimeoutMs startRepairSocket
#define recvUdpSocket(...) receiveWithRepair(&rtpQueue, __VA_ARGS__)
#define RtpvAddPacket addWithRepairBatch
#define RtpvCleanupQueue cleanupWithRepair
#include "../moonlight-common-c/src/VideoStream.c"
#undef startVideoStream
#undef stopVideoStream

int startVideoStream(void* rendererContext, int drFlags) {
    if (videoRepairAvailable()) startRepairSender();
    MoonbeamStartReporter();
    int result = startUpstreamVideo(rendererContext, drFlags);
    if (result != 0) {
        MoonbeamStopReporter();
        stopRepairSender();
    }
    return result;
}

void stopVideoStream(void) {
    MoonbeamStopReporter();
    stopUpstreamVideo();
    // The receive thread is joined. Discard stale work and join before control teardown.
    stopRepairSender();
}
