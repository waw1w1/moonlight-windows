#pragma once

#include "localupdate.h"
#include "../../../moonlight-common-c/sunbeam/extensions.h"

#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>

namespace LocalUpdate {

enum class Color { Blocked, Sdr, Hdr };

// One receiver per streaming session. The control thread assembles fragments,
// the worker expands them and sends feedback, the video renderer commits them.
class Receiver
{
public:
    ~Receiver();
    void configure(MoonbeamFeatures& features);
    bool start(unsigned width, unsigned height, std::function<void()> wakeRenderer);
    void stop();
    void invalidate();
    void hostColorChanged(bool hdr);
    void submitted(uint32_t frame);
    void videoPresented(uint32_t frame, uint64_t inputUs, Color color);

    // Repainting controls may need the last committed image too. Only a new
    // staged snapshot is acknowledged, and only after a successful present.
    Picture acquire(uint32_t frame);
    void presented(const Picture& picture, bool success);
    double rate() const { return m_Rate.load(); }

private:
    struct Receipt {
        uint32_t sequence = 0, base = 0;
    };
    struct Latencies {
        std::array<uint32_t, 1024> values{};
        unsigned count = 0;
        void add(uint64_t us);
        void summarize(uint32_t* fields);
    };
    struct Stats {
        uint32_t received = 0, drawn = 0, replaced = 0, applied = 0, ready = 0, resets = 0;
        Latencies video, patches, work;
    };
    void receive(const uint8_t* data, size_t length);
    void run();
    void resetLocked(Receipt failed);
    void stageLocked(Picture picture, uint64_t now);
    void sendSample(Stats& sample, uint32_t durationMs);

    Format m_Format{};
    uint32_t m_StatsVersion = 0, m_StatsSequence = 0;
    std::function<void()> m_WakeRenderer;
    std::mutex m_Lock;
    std::condition_variable m_Changed;
    std::thread m_Worker;
    bool m_Running = false, m_Ready = false, m_Redraw = false;
    uint32_t m_Generation = 0, m_Displayed = 0, m_Latest = 0, m_Submitted = 0;
    uint64_t m_NextReady = 0, m_BaseDeadline = 0, m_DrawDeadline = 0, m_OutputDeadline = 0;
    uint64_t m_StagedAt = 0, m_BaseWait = 0;
    uint64_t m_LastOutput = 0, m_LastVideo = 0;
    Assembler m_Assembler;
    std::unique_ptr<Transfer> m_Incoming;
    Picture m_Staged, m_Shown, m_Drawing;
    uint64_t m_DrawWait = 0;
    std::array<Picture, 8> m_History;
    unsigned m_Cursor = 0;
    std::optional<Receipt> m_Reset, m_Applied;
    Stats m_Stats;
    std::atomic<double> m_Rate{-1.};
};

}
