#include "../moonlight-common-c/src/Limelight-internal.h"
#include "extensions.h"

// Count encrypted payloads, duplicates and parity, never synthesized shards.
static int receiveAudio(SOCKET s, char* data, int size, bool useSelect,
                        struct sockaddr_storage* remote, SOCKADDR_LEN* addrLen) {
    int result = recvUdpSocket(s, data, size, useSelect, remote, addrLen);
    MoonbeamCountStreamBytes(result);
    return result;
}

#define recvUdpSocket receiveAudio
#include "../moonlight-common-c/src/AudioStream.c"
