#include "pacer.h"
#if defined(Q_OS_WIN) || defined(Q_OS_LINUX)
#include "../../../../../moonlight-common-c/sunbeam/extensions.h"
#endif
#include "streaming/streamutils.h"
#include "streaming/session.h"

#ifdef Q_OS_WIN32
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include "dxvsyncsource.h"
#endif

#ifdef HAS_WAYLAND
#include "waylandvsyncsource.h"
#endif

#include <SDL_syswm.h>

// Limit the number of queued frames to prevent excessive memory consumption
// if the V-Sync source or renderer is blocked for a while. It's important
// that the sum of all queued frames between both pacing and rendering queues
// must not exceed the number buffer pool size to avoid running the decoder
// out of available decoding surfaces.
#define MAX_QUEUED_FRAMES 3
static_assert(PACER_MAX_OUTSTANDING_FRAMES == MAX_QUEUED_FRAMES + 2,
              "PACER_MAX_OUTSTANDING_FRAMES and MAX_QUEUED_FRAMES must agree");

// We may be woken up slightly late so don't go all the way
// up to the next V-sync since we may accidentally step into
// the next V-sync period. It also takes some amount of time
// to do the render itself, so we can't render right before
// V-sync happens.
#define TIMER_SLACK_MS 3

Pacer::Pacer(IFFmpegRenderer* renderer, PVIDEO_STATS videoStats, bool preserveQueue) :
    m_RenderThread(nullptr),
    m_VsyncThread(nullptr),
    m_PreserveQueue(preserveQueue),
    m_Stopping(false),
    m_VsyncPending(false),
    m_VsyncSource(nullptr),
    m_VsyncRenderer(renderer),
    m_MaxVideoFps(0),
    m_DisplayFps(0),
    m_VideoStats(videoStats)
{

}

Pacer::~Pacer()
{
    {
        QMutexLocker locker(&m_FrameQueueLock);
        m_Stopping = true;
        m_PacingQueueNotEmpty.wakeAll();
        m_VsyncSignalled.wakeAll();
        m_RenderQueueNotEmpty.wakeAll();
    }

    // Stop the V-sync thread
    if (m_VsyncThread != nullptr) {
        SDL_WaitThread(m_VsyncThread, nullptr);
    }

    // Stop V-sync callbacks
    delete m_VsyncSource;
    m_VsyncSource = nullptr;

    // Stop the render thread
    if (m_RenderThread != nullptr) {
        SDL_WaitThread(m_RenderThread, nullptr);
    }
    else {
        // Stop any further overlay callbacks
        Session::get()->getOverlayManager().setOverlayRenderer(nullptr);

        // Notify the renderer that it is being destroyed soon
        // NB: This must happen on the same thread that calls renderFrame().
        m_VsyncRenderer->cleanupRenderContext();
    }

#ifdef HAVE_LOCAL_UPDATES
    if (m_Updates) m_Updates->stop();
#endif
    // Delete any remaining unconsumed frames
    while (!m_RenderQueue.isEmpty()) {
        AVFrame* frame = m_RenderQueue.dequeue().av;
        av_frame_free(&frame);
    }
    while (!m_PacingQueue.isEmpty()) {
        AVFrame* frame = m_PacingQueue.dequeue().av;
        av_frame_free(&frame);
    }
    av_frame_free(&m_DeferredFreeFrame.av);
}

void Pacer::renderOnMainThread()
{
    // Ignore this call for renderers that work on a dedicated render thread
    if (m_RenderThread != nullptr) {
        return;
    }

    Frame frame;
    {
        QMutexLocker locker(&m_FrameQueueLock);
        if (!m_RenderQueue.isEmpty()) frame = m_RenderQueue.dequeue();
        else if (!m_Redraw) return;
        m_Redraw = false;
    }
    if (frame.av) renderFrame(frame);
    else redraw();
}

int Pacer::vsyncThread(void *context)
{
    Pacer* me = reinterpret_cast<Pacer*>(context);

#if SDL_VERSION_ATLEAST(2, 0, 9)
    SDL_SetThreadPriority(SDL_THREAD_PRIORITY_TIME_CRITICAL);
#else
    SDL_SetThreadPriority(SDL_THREAD_PRIORITY_HIGH);
#endif

    bool async = me->m_VsyncSource->isAsync();
    for (;;) {
        bool stopping;
        if (async) {
            // Wait for the VSync source to invoke signalVsync() or 100ms to elapse
            QMutexLocker locker(&me->m_FrameQueueLock);
            while (!me->m_Stopping && !me->m_VsyncPending) {
                if (!me->m_VsyncSignalled.wait(&me->m_FrameQueueLock, 100)) {
                    break;
                }
            }
            me->m_VsyncPending = false;
            stopping = me->m_Stopping;
        }
        else {
            // Let the VSync source wait in the context of our thread
            if (!me->m_VsyncSource->waitForVsync()) {
                // Fall back to a fixed delay if the VSync source fails
                //
                // NB: We don't actually expect signalVsync() to be called, since
                // this is a synchronous VSync source, but we wait on m_VsyncSignalled
                // anyway so that the destructor can immediately wake us on shutdown.
                QMutexLocker locker(&me->m_FrameQueueLock);
                if (!me->m_Stopping) {
                    me->m_VsyncSignalled.wait(&me->m_FrameQueueLock, 1000 / me->m_DisplayFps);
                }
                stopping = me->m_Stopping;
            }
            else {
                QMutexLocker locker(&me->m_FrameQueueLock);
                stopping = me->m_Stopping;
            }
        }

        if (stopping) {
            break;
        }

        me->handleVsync(1000 / me->m_DisplayFps);
    }

    return 0;
}

int Pacer::renderThread(void* context)
{
    Pacer* me = reinterpret_cast<Pacer*>(context);

    if (SDL_SetThreadPriority(SDL_THREAD_PRIORITY_HIGH) < 0) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                    "Unable to set render thread to high priority: %s",
                    SDL_GetError());
    }

    for (;;) {
        // Wait for the renderer to be ready for the next frame
        me->m_VsyncRenderer->waitToRender();

        Frame frame;
        {
            // Acquire the frame queue lock to protect the queue and
            // the not empty condition
            QMutexLocker locker(&me->m_FrameQueueLock);

            // Wait for a frame to be ready to render
            while (!me->m_Stopping && me->m_RenderQueue.isEmpty() && !me->m_Redraw) {
                me->m_RenderQueueNotEmpty.wait(&me->m_FrameQueueLock);
            }

            if (me->m_Stopping) {
                // Exit this thread
                break;
            }

            if (!me->m_RenderQueue.isEmpty()) frame = me->m_RenderQueue.dequeue();
            me->m_Redraw = false;
        }

        if (frame.av) me->renderFrame(frame);
        else me->redraw();
    }

    // Stop any further overlay callbacks
    Session::get()->getOverlayManager().setOverlayRenderer(nullptr);

    // Notify the renderer that it is being destroyed soon
    // NB: This must happen on the same thread that calls renderFrame().
    me->m_VsyncRenderer->cleanupRenderContext();

    return 0;
}

void Pacer::enqueueFrameForRenderingAndUnlock(Frame frame)
{
    dropFrameForEnqueue(m_RenderQueue);
    m_RenderQueue.enqueue(frame);

    m_FrameQueueLock.unlock();
    wakeRenderer();
}

void Pacer::wakeRenderer()
{
    if (m_RenderThread != nullptr) {
        m_RenderQueueNotEmpty.wakeOne();
    }
    else {
        SDL_Event event{};

        // For main thread rendering, we'll push an event to trigger a callback
        event.type = SDL_USEREVENT;
        event.user.code = SDL_CODE_FRAME_READY;
        SDL_PushEvent(&event);
    }
}

// Called in an arbitrary thread by the IVsyncSource on V-sync
// or an event synchronized with V-sync
void Pacer::handleVsync(int timeUntilNextVsyncMillis)
{
    // Make sure initialize() has been called
    SDL_assert(m_MaxVideoFps != 0);

    m_FrameQueueLock.lock();

    // If the queue length history entries are large, be strict
    // about dropping excess frames.
    int frameDropTarget = 1;

    // If we may get more frames per second than we can display, use
    // frame history to drop frames only if consistently above the
    // one queued frame mark.
    if (m_MaxVideoFps >= m_DisplayFps) {
        for (int queueHistoryEntry : std::as_const(m_PacingQueueHistory)) {
            if (queueHistoryEntry <= 1) {
                // Be lenient as long as the queue length
                // resolves before the end of frame history
                frameDropTarget = 3;
                break;
            }
        }

        // Keep a rolling 500 ms window of pacing queue history
        if (m_PacingQueueHistory.count() == m_DisplayFps / 2) {
            m_PacingQueueHistory.dequeue();
        }

        m_PacingQueueHistory.enqueue(m_PacingQueue.count());
    }

    // Catch up if we're several frames ahead
    while (!m_PreserveQueue && m_PacingQueue.count() > frameDropTarget) {
        AVFrame* frame = m_PacingQueue.dequeue().av;

        // Drop the lock while we call av_frame_free()
        m_FrameQueueLock.unlock();
        m_VideoStats->pacerDroppedFrames++;
        av_frame_free(&frame);
        m_FrameQueueLock.lock();
    }

    if (m_PacingQueue.isEmpty()) {
        // Wait for a frame to arrive or our V-sync timeout to expire
        unsigned long waitTimeMs = timeUntilNextVsyncMillis > 0
            ? SDL_max(timeUntilNextVsyncMillis - TIMER_SLACK_MS, 1)
            : 0;
        if (!m_PacingQueueNotEmpty.wait(&m_FrameQueueLock, waitTimeMs)) {
            // Wait timed out - unlock and bail
            m_FrameQueueLock.unlock();
            return;
        }

        if (m_Stopping || m_PacingQueue.isEmpty()) {
            m_FrameQueueLock.unlock();
            return;
        }
    }

    // Place the first frame on the render queue
    enqueueFrameForRenderingAndUnlock(m_PacingQueue.dequeue());
}

bool Pacer::initialize(SDL_Window* window, int maxVideoFps, bool enablePacing)
{
    m_MaxVideoFps = maxVideoFps;
    m_DisplayFps = StreamUtils::getDisplayRefreshRate(window);
    m_RendererAttributes = m_VsyncRenderer->getRendererAttributes();

    if (enablePacing) {
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                    "Frame pacing: target %d Hz with %d FPS stream",
                    m_DisplayFps, m_MaxVideoFps);

        SDL_SysWMinfo info;
        SDL_VERSION(&info.version);
        if (!SDL_GetWindowWMInfo(window, &info)) {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                         "SDL_GetWindowWMInfo() failed: %s",
                         SDL_GetError());
            return false;
        }

        switch (info.subsystem) {
    #ifdef Q_OS_WIN32
        case SDL_SYSWM_WINDOWS:
            m_VsyncSource = new DxVsyncSource(this);
            break;
    #endif

    #if defined(SDL_VIDEO_DRIVER_WAYLAND) && defined(HAS_WAYLAND)
        case SDL_SYSWM_WAYLAND:
            m_VsyncSource = new WaylandVsyncSource(this);
            break;
    #endif

        default:
            // Platforms without a VsyncSource will just render frames
            // immediately like they used to.
            break;
        }

        SDL_assert(m_VsyncSource != nullptr || !(m_RendererAttributes & RENDERER_ATTRIBUTE_FORCE_PACING));

        if (m_VsyncSource != nullptr && !m_VsyncSource->initialize(window, m_DisplayFps)) {
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                        "Vsync source failed to initialize. Frame pacing will not be available!");
            delete m_VsyncSource;
            m_VsyncSource = nullptr;
        }
    }
    else {
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                    "Frame pacing disabled: target %d Hz with %d FPS stream",
                    m_DisplayFps, m_MaxVideoFps);
    }

    if (m_VsyncSource != nullptr) {
        m_VsyncThread = SDL_CreateThread(Pacer::vsyncThread, "PacerVsync", this);
    }

    // Allow the renderer to perform final preparations for rendering
    m_VsyncRenderer->prepareToRender();

    // Tell overlay manager to use this frontend renderer
    Session::get()->getOverlayManager().setOverlayRenderer(m_VsyncRenderer);

    if (m_VsyncRenderer->isRenderThreadSupported()) {
        m_RenderThread = SDL_CreateThread(Pacer::renderThread, "PacerRender", this);
    }

    return true;
}

void Pacer::signalVsync()
{
    QMutexLocker locker(&m_FrameQueueLock);
    m_VsyncPending = true;
    m_VsyncSignalled.wakeOne();
}

#ifdef HAVE_LOCAL_UPDATES
void Pacer::enableLocalUpdates(unsigned width, unsigned height)
{
    auto& receiver = Session::get()->localUpdates();
    if (m_VsyncRenderer->supportsLocalUpdates() &&
        receiver.start(width, height, [this] { requestRedraw(); })) {
        m_Width = int(width);
        m_Height = int(height);
        m_Updates = &receiver;
    }
}

void Pacer::requestRedraw()
{
    {
        QMutexLocker locker(&m_FrameQueueLock);
        if (m_Redraw || m_Stopping) return;
        m_Redraw = true;
    }
    wakeRenderer();
}

static LocalUpdate::Color checkedColor(AVFrame* frame, LocalUpdate::Color output)
{
    using Color = LocalUpdate::Color;
    if (LiGetCurrentHostDisplayHdrMode()) {
        if (frame->color_trc == AVCOL_TRC_SMPTE2084 && frame->color_primaries == AVCOL_PRI_BT2020 &&
            output == Color::Hdr) return Color::Hdr;
    } else if (output == Color::Sdr && frame->color_trc != AVCOL_TRC_SMPTE2084 &&
               frame->color_trc != AVCOL_TRC_ARIB_STD_B67 && frame->color_primaries != AVCOL_PRI_BT2020) {
        return Color::Sdr;
    }
    return Color::Blocked;
}
#endif

// Reuse the frame already retained for the GPU. Repaints do not consume a
// decode surface, advance the video frame number, or count toward video FPS.
void Pacer::redraw()
{
#ifdef HAVE_LOCAL_UPDATES
    const Frame& last = m_DeferredFreeFrame;
    if (!last.av) return;
    m_VsyncRenderer->acquireRenderLock();
    // The host may stop sending video even without a patch channel.
    auto picture = m_Updates ? m_Updates->acquire(last.number) : LocalUpdate::Picture{};
    auto output = m_VsyncRenderer->present(last.av, picture, true);
    if (picture) {
        auto expected = picture->hdr ? LocalUpdate::Color::Hdr : LocalUpdate::Color::Sdr;
        m_Updates->presented(picture, checkedColor(last.av, output) == expected);
    }
    m_VsyncRenderer->releaseRenderLock();
#endif
}

void Pacer::renderFrame(Frame next)
{
    auto* frame = next.av;
    // Count time spent in Pacer's queues
    uint64_t beforeRender = LiGetMicroseconds();
    m_VideoStats->totalPacerTimeUs += (beforeRender - (uint64_t)frame->pkt_dts);

    // Render it
    m_VsyncRenderer->acquireRenderLock();
#ifdef HAVE_LOCAL_UPDATES
    if (m_Updates) {
        auto output = m_VsyncRenderer->present(frame, {}, false);
        auto color = frame->width == m_Width && frame->height == m_Height
                   ? checkedColor(frame, output) : LocalUpdate::Color::Blocked;
        m_Updates->videoPresented(next.number, next.inputUs, color);
    }
    else
#endif
    {
        m_VsyncRenderer->renderFrame(frame);
    }
    m_VsyncRenderer->releaseRenderLock();
    uint64_t afterRender = LiGetMicroseconds();
#ifdef Q_OS_WIN
    if (!m_NotifiedFirstFrame) {
        SDL_Event event = {};
        event.type = SDL_USEREVENT;
        event.user.code = SDL_CODE_FIRST_FRAME_PRESENTED;
        m_NotifiedFirstFrame = SDL_PushEvent(&event) == 1;
    }
#endif

    m_VideoStats->totalRenderTimeUs += (afterRender - beforeRender);
#if defined(Q_OS_WIN) || defined(Q_OS_LINUX)
    MoonbeamFrameRendered();
#endif
    m_VideoStats->renderedFrames++;

    // Wait until after next frame to free this one to ensure the GPU
    // doesn't stall or read garbage if the backing buffer gets returned
    // to the pool and the decoder tries to write a new frame into it
    std::swap(next, m_DeferredFreeFrame);
    av_frame_free(&next.av);

    // Smoothness and cap modes keep buffered frames in presentation order.
    // dropFrameForEnqueue still bounds decoder resources on a stalled display.
    if (m_PreserveQueue) return;

    // Drop frames if we have too many queued up for a while
    QMutexLocker frameQueueLocker(&m_FrameQueueLock);

    int frameDropTarget;

    if (m_RendererAttributes & RENDERER_ATTRIBUTE_NO_BUFFERING) {
        // Renderers that don't buffer any frames but don't support waitToRender() need us to buffer
        // an extra frame to ensure they don't starve while waiting to present.
        frameDropTarget = 1;
    }
    else {
        frameDropTarget = 0;
        for (int queueHistoryEntry : std::as_const(m_RenderQueueHistory)) {
            if (queueHistoryEntry == 0) {
                // Be lenient as long as the queue length
                // resolves before the end of frame history
                frameDropTarget = 2;
                break;
            }
        }

        // Keep a rolling 500 ms window of render queue history
        if (m_RenderQueueHistory.count() == m_MaxVideoFps / 2) {
            m_RenderQueueHistory.dequeue();
        }

        m_RenderQueueHistory.enqueue(m_RenderQueue.count());
    }

    // Catch up if we're several frames ahead
    while (m_RenderQueue.count() > frameDropTarget) {
        AVFrame* frame = m_RenderQueue.dequeue().av;

        // Drop the lock while we call av_frame_free()
        frameQueueLocker.unlock();
        m_VideoStats->pacerDroppedFrames++;
        av_frame_free(&frame);
        frameQueueLocker.relock();
    }
}

void Pacer::dropFrameForEnqueue(QQueue<Frame>& queue)
{
    SDL_assert(queue.size() <= MAX_QUEUED_FRAMES);
    if (queue.size() == MAX_QUEUED_FRAMES) {
        AVFrame* frame = queue.dequeue().av;

        // Drop the lock while we call av_frame_free()
        m_FrameQueueLock.unlock();
        m_VideoStats->pacerDroppedFrames++;
        av_frame_free(&frame);
        m_FrameQueueLock.lock();
    }
}

void Pacer::submitFrame(AVFrame* av, uint32_t number, uint64_t inputUs)
{
    Frame frame{av, number, inputUs};
#ifdef HAVE_LOCAL_UPDATES
    if (m_Updates && number) m_Updates->submitted(number);
#endif
    // Make sure initialize() has been called
    SDL_assert(m_MaxVideoFps != 0);

    // Queue the frame and possibly wake up the render thread
    m_FrameQueueLock.lock();
    if (m_VsyncSource != nullptr) {
        dropFrameForEnqueue(m_PacingQueue);
        m_PacingQueue.enqueue(frame);
        m_FrameQueueLock.unlock();
        m_PacingQueueNotEmpty.wakeOne();
    }
    else {
        enqueueFrameForRenderingAndUnlock(frame);
    }
}
