#pragma once

#include "../../decoder.h"
#include "../renderer.h"

#include <QQueue>
#include <QMutex>
#include <QWaitCondition>

// The maximum number of frames pacer will ever hold is:
// - 3 frames in the pacing queue
// - 1 frame removed from the render queue in the process of rendering
// - 1 frame for deferred free
#define PACER_MAX_OUTSTANDING_FRAMES (3 + 1 + 1)

class IVsyncSource {
public:
    virtual ~IVsyncSource() {}
    virtual bool initialize(SDL_Window* window, int displayFps) = 0;

    // Asynchronous sources produce callbacks on their own, while synchronous
    // sources require calls to waitForVsync().
    virtual bool isAsync() = 0;

    virtual bool waitForVsync() {
        // Synchronous sources must implement waitForVsync()!
        SDL_assert(false);
        return false;
    }
};

class Pacer
{
public:
    Pacer(IFFmpegRenderer* renderer, PVIDEO_STATS videoStats, bool preserveQueue);

    ~Pacer();

    void submitFrame(AVFrame* frame, uint32_t number, uint64_t inputUs);
#ifdef HAVE_LOCAL_UPDATES
    void enableLocalUpdates(unsigned width, unsigned height);
    bool usesLocalUpdates() const { return m_Updates != nullptr; }
    void requestRedraw();
#endif

    bool initialize(SDL_Window* window, int maxVideoFps, bool enablePacing);

    void signalVsync();

    void renderOnMainThread();

private:
    static int vsyncThread(void* context);

    static int renderThread(void* context);

    void handleVsync(int timeUntilNextVsyncMillis);

    struct Frame {
        AVFrame* av = nullptr;
        uint32_t number = 0;
        uint64_t inputUs = 0;
    };
    void enqueueFrameForRenderingAndUnlock(Frame frame);
    void wakeRenderer();
    void redraw();


    void renderFrame(Frame frame);

    void dropFrameForEnqueue(QQueue<Frame>& queue);

    QQueue<Frame> m_RenderQueue;
    QQueue<Frame> m_PacingQueue;
    QQueue<int> m_PacingQueueHistory;
    QQueue<int> m_RenderQueueHistory;
    QMutex m_FrameQueueLock;
    QWaitCondition m_RenderQueueNotEmpty;
    QWaitCondition m_PacingQueueNotEmpty;
    QWaitCondition m_VsyncSignalled;
    SDL_Thread* m_RenderThread;
    SDL_Thread* m_VsyncThread;
    Frame m_DeferredFreeFrame;
    bool m_Redraw = false;
#ifdef HAVE_LOCAL_UPDATES
    LocalUpdate::Receiver* m_Updates = nullptr;
    int m_Width = 0, m_Height = 0;
#endif
    const bool m_PreserveQueue;
#ifdef Q_OS_WIN
    bool m_NotifiedFirstFrame = false;
#endif
    bool m_Stopping;
    bool m_VsyncPending;

    IVsyncSource* m_VsyncSource;
    IFFmpegRenderer* m_VsyncRenderer;
    int m_MaxVideoFps;
    int m_DisplayFps;
    PVIDEO_STATS m_VideoStats;
    int m_RendererAttributes;
};
