#pragma once

#include <Limelight.h>
#include "../../moonlight-common-c/sunbeam/stream_extensions.h"
#include <QMutex>
#include <QSemaphore>
#include <QThread>
#include <QVariantMap>
#include <atomic>
#include <algorithm>

// Reports complete one-second windows even when video stops arriving.
class StreamTelemetry : public QThread {
public:
    void begin(bool telemetry, bool repair) {
        reportFrames = telemetry;
        reportRepair = repair;

        startMs = LiGetMillis();
        active.store(true);
        start();
    }
    void finish() {
        active.store(false);
        done.release();
        wait();
    }
    void received(uint32_t lost, uint16_t hostLatency, uint64_t assemblyUs = 0) {
        if (!active.load()) return;
        QMutexLocker lock(&mutex);
        ++receivedFrames;
        ++sessionReceived;
        sessionAssemblyMs += assemblyUs / 1000;
        if (hostLatency) { hostTime += hostLatency; ++hostCount; }
        lostFrames += lost;
        maxLoss = std::max(maxLoss, lost);
        lastReceive = LiGetMillis();
    }
    void decoded(uint64_t us, bool hardware = false) {
        if (!active.load()) return;
        QMutexLocker lock(&mutex);
        ++decodedFrames;
        decodeUs += us;
        if (us < 1000000) {
            sessionDecodeMs += us / 1000;
            if (hardware) sessionHardwareMs += us / 1000;
        }
    }
    QPair<int, int> averageLatencyMs() {
        QMutexLocker lock(&mutex);
        if (!sessionReceived) return {0, 0};
        return {int((sessionAssemblyMs + sessionDecodeMs) / sessionReceived),
                int(sessionHardwareMs / sessionReceived)};
    }
    bool hasRenderedFrame() const { return presented.load(std::memory_order_relaxed); }
    void rendered() {
        presented.store(true, std::memory_order_relaxed);
        if (!active.load()) return;
        QMutexLocker lock(&mutex);
        uint64_t now = LiGetMillis();
        if (lastRender) maxGap = std::max(maxGap, now - lastRender);
        lastRender = now;
        ++renderedFrames;
    }

    void setDecoder(QString name) { QMutexLocker lock(&mutex); decoderName = name; }
    QVariantMap readings() { QMutexLocker lock(&mutex); return latest; }

private:
    void run() override {
        for (uint32_t sequence = 0; !done.tryAcquire(1, 1000); ++sequence) {
            report(sequence);
            if (reportRepair) MoonbeamSendRepairStats(sequence);
        }
    }
    void report(uint32_t sequence) {
        uint32_t rtt, jitter;
        bool hasRtt = LiGetEstimatedRttInfo(&rtt, &jitter);
        uint32_t fields[14];
        {
            QMutexLocker lock(&mutex);
            uint64_t now = LiGetMillis();
            uint32_t ms = std::max<uint64_t>(1, now - startMs);
            uint32_t total = receivedFrames + lostFrames;
            auto ratio = [](uint64_t n, uint64_t d) -> uint32_t { return d ? (n + d / 2) / d : UINT32_MAX; };
            uint32_t window[] = {1, sequence, ms, lostFrames, total,
                ratio(receivedFrames * 100000ULL, ms), ratio(renderedFrames * 100000ULL, ms),
                ratio(decodeUs, decodedFrames * 10ULL), hasRtt ? rtt * 100 : UINT32_MAX,
                hasRtt ? jitter * 100 : UINT32_MAX, maxLoss,
                lastRender ? uint32_t(std::max(maxGap, now - lastRender)) : UINT32_MAX,
                ratio(lostFrames * 10000ULL, total), lastReceive ? uint32_t(now - lastReceive) : UINT32_MAX};
            std::copy_n(window, 14, fields);
            auto metric = [&](int i) { return fields[i] == UINT32_MAX ? -1.0 : fields[i] / 100.0; };
            latest = {{"received", metric(5)}, {"rendered", metric(6)}, {"decode", metric(7)},
                      {"rtt", metric(8)}, {"jitter", metric(9)}, {"loss", metric(12)},
                      {"host", hostCount ? hostTime / (10.0 * hostCount) : -1.0}};
            latest.insert("decoder", decoderName);
            hostTime = hostCount = 0;
            receivedFrames = renderedFrames = decodedFrames = lostFrames = maxLoss = 0;
            decodeUs = maxGap = 0;
            startMs = now;
        }
        if (reportFrames) MoonbeamSendTelemetry(fields);
    }

    QSemaphore done;
    QMutex mutex;
    QVariantMap latest;
    QString decoderName;
    uint64_t sessionReceived = 0, sessionDecodeMs = 0, sessionHardwareMs = 0, sessionAssemblyMs = 0;
    uint64_t hostTime = 0, hostCount = 0;
    std::atomic_bool active{false}, presented{false};
    bool reportFrames = false, reportRepair = false;
    uint32_t receivedFrames = 0, renderedFrames = 0, decodedFrames = 0, lostFrames = 0, maxLoss = 0;
    uint64_t decodeUs = 0, startMs = 0, lastReceive = 0, lastRender = 0, maxGap = 0;
};
