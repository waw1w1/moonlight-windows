// Compile the upstream queue here so expiry uses its normal FEC reporting and cleanup.
#include "repair_queue.h"
#include "repair_sender.h"

#if defined(__linux__)
#include "repair_receive.h"
#else
// Platforms without Linux ancillary timestamps use the observed read time.
static int startRepairSocket(SOCKET s, int timeout) {
    repairStart(repairSender.running);
    return setNonFatalRecvTimeoutMs(s, timeout);
}

static int receiveWithRepair(PRTP_VIDEO_QUEUE q, SOCKET s, char* data, int size, bool useSelect,
                             struct sockaddr_storage* addr, SOCKADDR_LEN* addrLen) {
    if (!repair.enabled) return recvUdpSocket(s, data, size, useSelect, addr, addrLen);
    int wait = repairTick(q, PltGetMillis());
    struct pollfd fd = {0};
    fd.fd = s;
    fd.events = POLLIN;
    int ready = pollSockets(&fd, 1, wait);
    if (ready <= 0) return ready;
    int n = recvUdpSocket(s, data, size, false, addr, addrLen);
    if (n > 0) {
        repair.haveArrival = true;
        repair.arrivalMs = PltGetMillis();
        repairRecordReceive(repair.arrivalMs);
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
#include "moonlight-common-c/src/VideoStream.c"
#undef startVideoStream
#undef stopVideoStream

int startVideoStream(void* rendererContext, int drFlags) {
    if (videoRepairAvailable() && startRepairSender()) {
        // Keep a blocking decoder off the receiver thread during repair.
        VideoCallbacks.capabilities &= ~CAPABILITY_DIRECT_SUBMIT;
    }
    int result = startUpstreamVideo(rendererContext, drFlags);
    if (result != 0) {
        discardRepairBatch();
        stopRepairSender();
    }
    return result;
}

void stopVideoStream(void) {
    stopUpstreamVideo();
    discardRepairBatch();
    // The receive thread is joined. Discard stale work and join before control teardown.
    stopRepairSender();
}
