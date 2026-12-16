// Link against the application objects. Inject one SDL upload error without
// replacing the software renderer, frame queue or presentation code.
#include <QGuiApplication>
#include "streaming/session.h"
#include "streaming/video/ffmpeg-renderers/pacer/pacer.h"
#include "streaming/video/ffmpeg-renderers/sdlvid.h"

#include <cassert>
#include <cstdio>

QAtomicInt g_AsyncLoggingEnabled;
static unsigned uploads, presents;
static bool failUpload;

extern "C" decltype(SDL_UpdateYUVTexture) __real_SDL_UpdateYUVTexture;
extern "C" int __wrap_SDL_UpdateYUVTexture(SDL_Texture* t, const SDL_Rect* rect,
        const Uint8* y, int yp, const Uint8* u, int up, const Uint8* v, int vp)
{
    ++uploads;
    if (failUpload) return SDL_SetError("simulated YUV upload failure");
    return __real_SDL_UpdateYUVTexture(t, rect, y, yp, u, up, v, vp);
}

extern "C" void __real_SDL_RenderPresent(SDL_Renderer*);
extern "C" void __wrap_SDL_RenderPresent(SDL_Renderer* renderer)
{
    ++presents;
    __real_SDL_RenderPresent(renderer);
}

static AVFrame* frame(int luma)
{
    auto* f = av_frame_alloc();
    assert(f);
    f->width = 96;
    f->height = 54;
    f->format = AV_PIX_FMT_YUV420P;
    assert(av_frame_get_buffer(f, 32) == 0);
    for (int i = 0; i < 3; ++i)
        memset(f->data[i], i ? 128 : luma, f->linesize[i] * (f->height >> (i != 0)));
    f->pkt_dts = LiGetMicroseconds();
    return f;
}

int main(int argc, char** argv)
{
    QGuiApplication app(argc, argv);
    assert(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) == 0);
    auto* window = SDL_CreateWindow("Repaint", 0, 0, 96, 54, SDL_WINDOW_HIDDEN);
    assert(window);
    NvApp selection;
    {
        Session session(nullptr, selection);
        Session::s_ActiveSession = &session;
        SdlRenderer renderer;
        renderer.m_VideoFormat = VIDEO_FORMAT_H264;
        renderer.m_Renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
        assert(renderer.m_Renderer);
        VIDEO_STATS stats{};
        Pacer pacer(&renderer, &stats, false);
        assert(pacer.initialize(window, 60, false));
        assert(!pacer.usesLocalUpdates());
        pacer.submitFrame(frame(16), 1, LiGetMicroseconds());
        pacer.renderOnMainThread();
        assert(stats.renderedFrames == 1 && uploads == 1);
        const auto before = presents;
        pacer.requestRedraw();
        pacer.requestRedraw();
        pacer.renderOnMainThread();
        pacer.renderOnMainThread();
        const bool repainted = presents == before + 1 && stats.renderedFrames == 1 && uploads == 1;
        std::fprintf(stderr, "Static UI without receiver: %s\n", repainted ? "PASS" : "FAIL");

        using LocalUpdate::Color;
        auto* next = frame(235);
        failUpload = true;
        const auto old = presents;
        const auto failed = renderer.present(next, {}, false);
        const auto retry = renderer.present(next, {}, true);
        const bool blocked = failed == Color::Blocked && retry == Color::Blocked && presents == old;
        failUpload = false;
        const auto attempts = uploads;
        const bool recovered = renderer.present(next, {}, true) == Color::Sdr && uploads == attempts + 1;
        std::fprintf(stderr, "Failed upload and retry: %s\n", blocked && recovered ? "PASS" : "FAIL");
        av_frame_free(&next);
        assert(repainted && blocked && recovered);
    }
    Session::s_ActiveSession = nullptr;
    SDL_DestroyWindow(window);
    SDL_Quit();
}
