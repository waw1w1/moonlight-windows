// Exercise common-c's real encrypted control sender on loopback and its
// authenticated receive boundary. No host credentials or game are required.
#include "../../moonlight-common-c/sunbeam/control_with_telemetry.c"
#include <assert.h>

static ENetHost* host;
static PPLT_CRYPTO_CONTEXT hostDecrypt, hostEncrypt;
static uint32_t messages, updateSize;
static uint8_t received[1200];

static void local(void* context, const uint8_t* data, int size) {
    assert(context == &messages && size >= 0 && (unsigned)size <= sizeof(received));
    ++messages;
    updateSize = (uint32_t)size;
    memcpy(received, data, size);
}

static void connectLoopback(void) {
    ENetAddress addr = {0};
    struct sockaddr_in loop = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    assert(enet_address_set_address(&addr, (struct sockaddr*)&loop, sizeof(loop)) == 0);
    host = enet_host_create(AF_INET, &addr, 1, CTRL_CHANNEL_COUNT, 0, 0);
    client = enet_host_create(AF_INET, NULL, 1, CTRL_CHANNEL_COUNT, 0, 0);
    assert(host && client);
    peer = enet_host_connect(client, &host->address, CTRL_CHANNEL_COUNT, 0);
    assert(peer);
    unsigned connections = 0;
    for (int i = 0; i < 500 && connections < 2; ++i) {
        ENetEvent event;
        if (enet_host_service(client, &event, 1) > 0 && event.type == ENET_EVENT_TYPE_CONNECT) ++connections;
        if (enet_host_service(host, &event, 1) > 0 && event.type == ENET_EVENT_TYPE_CONNECT) ++connections;
    }
    assert(connections == 2 && peer->channelCount == CTRL_CHANNEL_COUNT);
    hostDecrypt = PltCreateCryptoContext(CTRL_CHANNEL_COUNT);
    hostEncrypt = PltCreateCryptoContext(0);
    assert(hostDecrypt && hostEncrypt);
}

static void expect(uint16_t type, unsigned channel, unsigned flags, int size) {
    ENetEvent ev = {0};
    assert(enet_host_service(host, &ev, 1500) == 1 && ev.type == ENET_EVENT_TYPE_RECEIVE);
    assert(ev.channelID == channel && (ev.packet->flags & flags));
    assert(ev.packet->dataLength == (size_t)size + 28);
    PNVCTL_ENCRYPTED_PACKET_HEADER header = (void*)ev.packet->data;
    assert(LE16(header->encryptedHeaderType) == 1 && LE16(header->length) == size + 24);
    uint32_t sequence = LE32(header->seq);
    uint8_t iv[12] = {0}, plain[1204];
    memcpy(iv, &header->seq, 4);
    iv[10] = iv[11] = 'C';
    int len = size + 4;
    assert(PltDecryptMessage(hostDecrypt, ALGORITHM_AES_GCM, 0, channel, sequence,
        (unsigned char*)StreamConfig.remoteInputAesKey, sizeof(StreamConfig.remoteInputAesKey),
        iv, 12, ev.packet->data + 8, 16, ev.packet->data + 24, len, plain, &len));
    assert(len == size + 4 && (plain[0] | plain[1] << 8) == type && (plain[2] | plain[3] << 8) == size);
    memcpy(received, plain + 4, size);
    enet_packet_destroy(ev.packet);
    enet_host_flush(host);
    PltLockMutex(&enetMutex);
    assert(enet_host_service(client, NULL, 0) >= 0);
    PltUnlockMutex(&enetMutex);
}

static uint32_t field(unsigned index) {
    uint32_t value;
    memcpy(&value, received + index * 4, sizeof(value));
    return BE32(value);
}

static bool incoming(uint32_t sequence, uint16_t type, const void* data, unsigned size, bool damaged) {
    uint8_t bytes[1228], plain[1204], iv[12] = {0};
    assert(size <= 1200);
    PNVCTL_ENCRYPTED_PACKET_HEADER header = (void*)bytes;
    header->encryptedHeaderType = 1;
    header->seq = sequence;
    header->length = 24 + size;
    uint32_t le = LE32(sequence);
    memcpy(iv, &le, 4);
    iv[10] = 'H';
    iv[11] = 'C';
    plain[0] = type;
    plain[1] = type >> 8;
    plain[2] = size;
    plain[3] = size >> 8;
    memcpy(plain + 4, data, size);
    int len = size + 4;
    assert(PltEncryptMessage(hostEncrypt, ALGORITHM_AES_GCM, 0,
        (unsigned char*)StreamConfig.remoteInputAesKey, sizeof(StreamConfig.remoteInputAesKey),
        iv, 12, bytes + 8, 16, plain, size + 4, bytes + 24, &len));
    if (damaged) bytes[8] ^= 1;
    PNVCTL_ENET_PACKET_HEADER_V1 packet = NULL;
    bool ok = decryptControlMessageToV1(10, header, size + 28, &packet, &len);
    free(packet);
    return ok;
}

int main(void) {
    assert(initializePlatform() == 0);
    const int version[] = {7, 1, 450, -1};
    memcpy(AppVersionQuad, version, sizeof(version));
    for (unsigned i = 0; i < sizeof(StreamConfig.remoteInputAesKey); ++i)
        StreamConfig.remoteInputAesKey[i] = (char)(i * 13);
    assert(initializeControlStream() == 0);
    MoonbeamFeatures f = {.telemetry = true, .repair = true, .feedback = true, .assist = true,
                           .localVersion = 4, .patternVersion = 3, .statsVersion = 2,
                           .receiveUpdate = local, .context = &messages};
    MoonbeamConfigure(&f);
    connectLoopback();
    assert(!MoonbeamCanUpdate() && !MoonbeamCanUseMicrophone());
    EncryptionFeaturesEnabled = SS_ENC_CONTROL_V2;
    assert(MoonbeamCanUpdate() && MoonbeamCanUseMicrophone());
    AppVersionQuad[3] = 0;
    assert(!MoonbeamCanUpdate() && !MoonbeamCanUseMicrophone() && !networkFeedbackAvailable());
    AppVersionQuad[3] = -1;
    const unsigned reliable = ENET_PACKET_FLAG_RELIABLE, unsequenced = ENET_PACKET_FLAG_UNSEQUENCED;
    uint32_t sampleFields[16];
    for (unsigned i = 0; i < 16; ++i) sampleFields[i] = i * 101 + 1;
    MoonbeamSendTelemetry(sampleFields);
    expect(0x5510, 7, reliable, 56);
    for (unsigned i = 0; i < 14; ++i) assert(field(i) == sampleFields[i]);
    const uint8_t repair[12] = {1,0,0xff,0xfe,0,0,0,0,0,0,0,7};
    for (int i = 0; i < 2; ++i) {
        assert(sendVideoRepairNow(repair, i, PltGetMillis() + 30));
        expect(0x5511, 9 + i, reliable, 12);
        assert(!memcmp(repair, received, sizeof(repair)));
    }
    assert(!sendVideoRepairNow(repair, false, PltGetMillis()));
    MoonbeamSendRepairStats(12345);
    expect(0x5512, 8, reliable, 32);
    assert(field(0) == 1 && field(1) == 12345);
    uint32_t network[16];
    for (unsigned i = 0; i < 16; ++i) network[i] = BE32(sampleFields[i]);
    sendNetworkFeedback(network);
    expect(0x5513, 11, reliable, 64);
    assert(!memcmp(received, network, sizeof(network)));
    uint8_t snapshot[833] = {0,0,0,4};
    assert(!incoming(1, 0x5514, snapshot, 832, true) && !messages);
    assert(incoming(1, 0x5514, snapshot, 832, false));
    assert(messages == 1 && updateSize == 832 && !memcmp(received, snapshot, 832));
    assert(!incoming(1, 0x5514, snapshot, 832, false) && messages == 1);
    assert(incoming(2, 0x5514, snapshot, 833, false) && messages == 2 && updateSize == 0);
    MoonbeamSendUpdateStatus(MB_READY, 1, 45, 1920, 1080);
    assert(!isControlDataInTransit());
    expect(0x5515, 12, reliable, 24);
    assert(field(0) == 4 && field(1) == 1 && field(2) == 1 && field(3) == 45 && field(4) == 1920 && field(5) == 1080);
    MoonbeamSendUpdateStatus(MB_MISSING, 12, 45, 5, 0);
    expect(0x5515, 13, reliable, 24);
    assert(field(1) == 4 && field(4) == 5 && !field(5));
    MoonbeamSendUpdateStatus(MB_APPLIED, 12, 45, 1920, 1080);
    expect(0x5515, 13, unsequenced, 24);
    MoonbeamSendUpdateStatus(MB_APPLIED, 12, 45, 1920, 1080);
    expect(0x5515, 14, reliable, 24);
    MoonbeamSendUpdateStatus(MB_RESET, 12, 45, 1920, 1080);
    expect(0x5515, 12, reliable, 24);
    sampleFields[0] = 2;
    MoonbeamSendUpdateStats(sampleFields);
    expect(0x5516, 15, reliable, 64);
    for (unsigned i = 0; i < 16; ++i) assert(field(i) == (i == 9 ? peer->packetThrottle : sampleFields[i]));
    assert(MoonbeamConfigureMicrophone(true));
    expect(0x5517, CTRL_CHANNEL_MOUSE, reliable, 12);
    assert(field(0) == 1 && field(1) == 2 && field(2) == 0);
    uint8_t audio[168] = {0,0,0,9,0x12,0x34};
    assert(!MoonbeamSendMicrophone(audio));
    uint32_t status[4] = {BE32(1), 0, 0, BE32(1)};
    assert(!incoming(3, 0x5519, status, 16, true) && !MoonbeamMicrophoneStatus());
    assert(incoming(3, 0x5519, status, 16, false) && MoonbeamMicrophoneStatus() == 1);
    assert(MoonbeamSendMicrophone(audio));
    expect(0x5518, 13, unsequenced, 168);
    assert(!memcmp(received, audio, sizeof(audio)));
    assert(MoonbeamConfigureMicrophone(false) && !MoonbeamSendMicrophone(audio));
    expect(0x5517, CTRL_CHANNEL_MOUSE, reliable, 12);
    assert(field(0) == 1 && !field(1) && !field(2));

    uint32_t previous = client->totalReceivedData;
    MoonbeamCountStreamBytes(500);
    MoonbeamCountStreamBytes(-1);
    assert(takeStreamBytes(&previous) == 500 && takeStreamBytes(&previous) == 0);
    // The second window is idle. It must advance without a new frame and
    // without leaking any of the first window's frame counts or averages.
    MoonbeamCountStreamBytes(100);
    MoonbeamStartReporter();
    MoonbeamFrameReceived(1, 105);
    MoonbeamFrameDecoded(4000);
    MoonbeamFrameRendered();
    MoonbeamCountStreamBytes(1600);
    expect(0x5510, 7, reliable, 56);
    assert(field(0) == 1 && !field(1) && field(2) >= 950 && field(3) == 1 && field(4) == 2);
    assert(field(5) == roundedRatio(100000, field(2)) && field(6) == field(5) && field(7) == 400);
    assert(field(10) == 1 && field(12) == 5000);
    MoonbeamStreamSample window = MoonbeamLatestSample();
    assert(window.bytes == 1600 && window.received == 1 && window.lost == 1);
    assert(window.hostTenths == 105 && window.hostSamples == 1 && window.decodeUs == 4000);
    expect(0x5512, 8, reliable, 32);
    assert(!field(1));
    expect(0x5510, 7, reliable, 56);
    assert(field(1) == 1 && !field(3) && !field(4) && !field(5) && !field(6));
    assert(field(7) == UINT32_MAX && field(11) >= 1900 && field(12) == UINT32_MAX && field(13) >= 1900);
    expect(0x5512, 8, reliable, 32);
    assert(field(1) == 1);
    MoonbeamStopReporter();
    stopping = true;
    PltDestroyCryptoContext(hostEncrypt);
    PltDestroyCryptoContext(hostDecrypt);
    enet_host_destroy(host);
    enet_host_destroy(client);
    client = NULL;
    peer = NULL;
    destroyControlStream();
    cleanupPlatform();
    puts("Loopback OK: 0x5510–0x5519 payloads, channels, authentication, replay and legacy gating");
}
