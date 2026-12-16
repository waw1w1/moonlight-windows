// Real RTP queue and feedback producer. Hold the sender lanes open for
// inspection so request timing is deterministic even on a loaded runner.
#define networkFeedbackAvailable testFeedbackAvailable
#define sendNetworkFeedback captureFeedback
#define LiGetEstimatedRttInfo testRtt
#include "../../moonlight-common-c/sunbeam/video_with_repair.c"
#include <assert.h>

static uint32_t jitter, window[16];
static _Atomic unsigned reports;

bool testFeedbackAvailable(void) { return true; }
bool testRtt(uint32_t* rtt, uint32_t* variance) {
    if (rtt) *rtt = 9;
    if (variance) *variance = jitter;
    return true;
}
void captureFeedback(const uint32_t fields[16]) {
    for (unsigned i = 0; i < 16; ++i) window[i] = BE32(fields[i]);
    atomic_fetch_add(&reports, 1);
}

static void push(PRTP_VIDEO_QUEUE queue, unsigned index, uint64_t time) {
    const int size = MAX_RTP_HEADER_SIZE + StreamConfig.packetSize;
    PRTP_PACKET p = calloc(1, size + sizeof(RTPV_QUEUE_ENTRY));
    assert(p);
    p->header = FLAG_EXTENSION;
    p->sequenceNumber = 100 + index;
    p->timestamp = 900;
    PNV_VIDEO_PACKET nv = (void*)((char*)p + MAX_RTP_HEADER_SIZE);
    nv->flags = FLAG_CONTAINS_PIC_DATA | (index == 0 ? FLAG_SOF : 0);
    nv->frameIndex = LE32(1);
    nv->streamPacketIndex = LE32(index << 8);
    // 16 data packets, two parity packets.
    nv->fecInfo = LE32((16u << 22) | (index << 12) | (12u << 4));
    repair.haveArrival = true;
    repair.arrivalMs = time;
    PRTPV_QUEUE_ENTRY entry = (void*)((char*)p + size);
    int ret = addVideoPacket(queue, p, size, entry);
    if (ret != RTPF_RET_QUEUED) free(p);
    assert(ret == RTPF_RET_QUEUED);
}

int main(void) {
    assert(initializePlatform() == 0);
    const int version[] = {7,1,450,-1};
    memcpy(AppVersionQuad, version, sizeof(version));
    StreamConfig.packetSize = 1024;
    RTP_VIDEO_QUEUE q;
    RtpvInitializeQueue(&q);
    assert(repairBudget(9) == 21);
    startFeedback();
    assert(feedbackReporter.running && repairBudget(9) == 17);
    jitter = 4;
    assert(repairBudget(9) == 25);
    jitter = 14;
    assert(repairBudget(9) == 29 && repairBudget(23) == 42 && repairBudget(500) == 42);
    jitter = 1;
    assert(openRepairSignal());
    repairSender.running = true;
    repairStart(true);
    RepairRequest req;
    assert(takeRepair(&repairSender.first, &req) && req.packets == 0);
    const uint64_t now = PltGetMillis() + 1000;
    push(&q, 0, now);
    push(&q, 3, now);
    // Two holes can still be covered by parity.
    assert(!takeRepair(&repairSender.first, &req));
    push(&q, 5, now);
    assert(!takeRepair(&repairSender.first, &req));
    repairTick(&q, now + 1);
    assert(takeRepair(&repairSender.first, &req) && req.packets == 3);
    const uint8_t expected[12] = {1,0,0,100,0,0,0,0,0,0,0,0x16};
    assert(!memcmp(expected, req.bytes, sizeof(expected)));
    feedbackRequested(req.bytes, now + 1);
    push(&q, 2, now + 2);
    assert(!feedbackMatch(102, now + 2) && feedback.current.used == 1);
    assert(feedback.window.reordered == 1);
    repairTick(&q, now + 10);
    assert(takeRepair(&repairSender.retry, &req) && req.packets == 12);
    assert(req.bytes[10] == 0xff && req.bytes[11] == 0xd2);
    repairTick(&q, now + 11);
    assert(!takeRepair(&repairSender.retry, &req));
    RtpvCleanupQueue(&q);
    repairClear();
    repairSender.running = false;
    closeRepairSignal();

    // Include residual loss, a whole failed frame, and the latest decoder
    // submission. Feedback after a repair is due after 80 rather than 200 ms.
    feedbackFinish(true, 1);
    feedbackFinish(false, 2);
    feedback.window.bytes = 8320;
    MoonbeamFrameSubmitted(3);
    feedbackPoll(feedback.start + 79);
    assert(!feedback.sequence);
    feedbackPoll(feedback.start + 80);
    for (int i = 0; !atomic_load(&reports) && i < 500; ++i) PltSleepMs(2);
    assert(reports == 1);
    const uint32_t values[16] = {1,1,80,8320,16,12,10,1,1,1,0,1,3,2,9,1};
    assert(!memcmp(values, window, sizeof(values)));
    const uint8_t wrap[12] = {1,0,255,254,0,0,0,0,0,0,0,7};
    feedbackRequested(wrap, now);
    assert(feedbackMatch(0, now + 1) && !feedbackMatch(0, now + 2));
    assert(!feedbackMatch(65534, now + 251));
    stopFeedback();
    cleanupPlatform();
    puts("Feedback OK: real RTP queue, jitter budget, early NACK, retry, sequence wrap and 0x5513 counters");
}
