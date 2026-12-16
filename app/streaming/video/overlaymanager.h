#pragma once

#include <QString>
#include <atomic>
#include <QPoint>
#include <QSize>
#include <QMutex>
#include <QAtomicInt>
#include <QReadWriteLock>

#include "SDL_compat.h"
#include <SDL_ttf.h>

namespace Overlay {

enum OverlayType {
    OverlayDebug,
    OverlayStatusUpdate,
#ifdef Q_OS_WIN
    OverlayTouchGamepad,
    OverlayStreamCover,
    OverlayControlIsland,
#endif
    OverlayMax
};

#ifdef Q_OS_WIN
struct StreamSample {
    quint64 timeMs = 0;
    QSize size;
    QString decoder;
    double received = -1, rendered = -1, loss = -1;
    double receiveMbps = -1, localUpdates = -1;
    double hostMs = -1, networkMs = -1, jitterMs = -1, decodeMs = -1;
    double intervalMs() const { return rendered > 0 ? 1000.0 / rendered : -1; }
};
#endif

class IOverlayRenderer
{
public:
    virtual ~IOverlayRenderer() = default;

    virtual void notifyOverlayUpdated(OverlayType type) = 0;
};

class OverlayManager
{
public:
    OverlayManager();
    ~OverlayManager();

    bool isOverlayEnabled(OverlayType type);
    char* getOverlayText(OverlayType type);
    void updateOverlayText(OverlayType type, const char* text);
    int getOverlayMaxTextLength();
    void setOverlayTextUpdated(OverlayType type);
    void setOverlayState(OverlayType type, bool enabled);
    SDL_Color getOverlayColor(OverlayType type);
    int getOverlayFontSize(OverlayType type);
    SDL_Surface* getUpdatedOverlaySurface(OverlayType type);

#ifdef Q_OS_WIN
    void publishSample(const StreamSample& sample);
    StreamSample latestSample() const;
    bool takeRedraw() { return m_RedrawPending.exchange(false); }
    void setGraphicSurface(OverlayType type, SDL_Surface* surface, QPoint origin = {});
    QPoint islandOrigin() const { return QPoint(m_IslandX.loadRelaxed(), m_IslandY.loadRelaxed()); }

#endif
    void setOverlayRenderer(IOverlayRenderer* renderer);

private:
    void notifyOverlayUpdated(OverlayType type);
    SDL_Surface* RenderTextOutlinedWrapped(TTF_Font* font, const char* text, SDL_Color textColor, SDL_Color outlineColor, int outlineWidth, int wrapWidth);

    struct {
        std::atomic_bool enabled{false};
        int fontSize;
        SDL_Color color;
        char text[1024];

        TTF_Font* font;
        SDL_Surface* surface;
    } m_Overlays[OverlayMax]{};
#ifdef Q_OS_WIN
    mutable QMutex m_SampleLock;
    std::atomic_bool m_RedrawPending{false};
    StreamSample m_Sample;
    QAtomicInt m_IslandX{0}, m_IslandY{0};
#endif
    IOverlayRenderer* m_Renderer;
    QByteArray m_FontData;
    QReadWriteLock m_OverlayRendererLock;
};

}
