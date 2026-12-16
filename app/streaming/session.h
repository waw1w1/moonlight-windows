#pragma once

#include <atomic>
#include <future>
#include <QElapsedTimer>
#include <QSemaphore>
#include <QQuickWindow>
#ifdef Q_OS_WIN
#include <QPicture>
#include "islandmotion.h"
#include "touchgamepad.h"
#include "audio/streammicrophone.h"
class WindowsPenInput;
#endif

#include <Limelight.h>
#include <opus_multistream.h>
#include "settings/streamingpreferences.h"
#include "input/input.h"
#include "video/decoder.h"
#ifdef HAVE_LOCAL_UPDATES
#include "video/localreceiver.h"
#endif
#include "audio/renderers/renderer.h"
#include "video/overlaymanager.h"

class SupportedVideoFormatList : public QList<int>
{
public:
    operator int() const
    {
        int value = 0;

        for (const int v : *this) {
            value |= v;
        }

        return value;
    }

    void
    removeByMask(int mask)
    {
        int i = 0;
        while (i < this->length()) {
            if (this->value(i) & mask) {
                this->removeAt(i);
            }
            else {
                i++;
            }
        }
    }

    void
    deprioritizeByMask(int mask)
    {
        QList<int> deprioritizedList;

        int i = 0;
        while (i < this->length()) {
            if (this->value(i) & mask) {
                deprioritizedList.append(this->takeAt(i));
            }
            else {
                i++;
            }
        }

        this->append(std::move(deprioritizedList));
    }

    int maskByServerCodecModes(int serverCodecModes)
    {
        int mask = 0;

        const QMap<int, int> mapping = {
            {SCM_H264, VIDEO_FORMAT_H264},
            {SCM_H264_HIGH8_444, VIDEO_FORMAT_H264_HIGH8_444},
            {SCM_HEVC, VIDEO_FORMAT_H265},
            {SCM_HEVC_MAIN10, VIDEO_FORMAT_H265_MAIN10},
            {SCM_HEVC_REXT8_444, VIDEO_FORMAT_H265_REXT8_444},
            {SCM_HEVC_REXT10_444, VIDEO_FORMAT_H265_REXT10_444},
            {SCM_AV1_MAIN8, VIDEO_FORMAT_AV1_MAIN8},
            {SCM_AV1_MAIN10, VIDEO_FORMAT_AV1_MAIN10},
            {SCM_AV1_HIGH8_444, VIDEO_FORMAT_AV1_HIGH8_444},
            {SCM_AV1_HIGH10_444, VIDEO_FORMAT_AV1_HIGH10_444},
        };

        for (QMap<int, int>::const_iterator it = mapping.cbegin(); it != mapping.cend(); ++it) {
            if (serverCodecModes & it.key()) {
                mask |= it.value();
                serverCodecModes &= ~it.key();
            }
        }

        // Make sure nobody forgets to update this for new SCM values
        SDL_assert(serverCodecModes == 0);

        int val = *this;
        return val & mask;
    }
};

class Session : public QObject
{
    Q_OBJECT
#ifdef HAVE_LOCAL_UPDATES
public:
    LocalUpdate::Receiver& localUpdates() { return m_LocalUpdates; }
private:
    LocalUpdate::Receiver m_LocalUpdates;
#endif

    friend class SdlInputHandler;
#ifdef Q_OS_WIN
    friend class WindowsPenInput;
    std::unique_ptr<WindowsPenInput> m_PenInput;
#endif
    friend class DeferredSessionCleanupTask;
    friend class AsyncConnectionStartThread;

public:
    explicit Session(NvComputer* computer, NvApp& app, StreamingPreferences *preferences = nullptr);
    virtual ~Session();

    Q_PROPERTY(QUrl cachedCover READ cachedCover CONSTANT)
    QUrl cachedCover() const;
    Q_INVOKABLE bool initialize(QQuickWindow* qtWindow);
    Q_INVOKABLE void start();
#ifdef Q_OS_WIN
    void addLatencyTotals(const VIDEO_STATS& stats);
    Q_INVOKABLE QString latencySummary() const;
    Q_INVOKABLE void setConnectionCover(const QImage& image) {
        if (!m_ReturnToControls && !m_ReducedMotion) m_ConnectionCover=image.convertToFormat(QImage::Format_ARGB32);
    }
#endif
    Q_INVOKABLE Session* reconnectSession();
    Q_INVOKABLE void saveReconnectedFps();
    Q_PROPERTY(bool reconnectRequested READ reconnectRequested CONSTANT)
    bool reconnectRequested() const { return m_ReconnectFps > 0; }
    Q_INVOKABLE void confirmReplacement(int id) { m_ConfirmedApp = id; }

    Q_INVOKABLE void interrupt();
    Q_PROPERTY(QStringList launchWarnings MEMBER m_LaunchWarnings NOTIFY launchWarningsChanged);

    static
    void getDecoderInfo(SDL_Window* window,
                        bool& isHardwareAccelerated, bool& isFullScreenOnly,
                        bool& isHdrSupported, QSize& maxResolution);

    static Session* get()
    {
        return s_ActiveSession;
    }

    Overlay::OverlayManager& getOverlayManager()
    {
        return m_OverlayManager;
    }

    void flushWindowEvents();

    void setShouldExit(bool quitHostApp = false);

signals:
    void stageStarting(QString stage);
    void connectionPhaseCompleted(int phase);

    void stageFailed(QString stage, int errorCode, QString failingPorts);

    void connectionStarted();

    void displayLaunchError(QString text);

    void quitStarting();

    void sessionFinished(int portTestResult);

    // Emitted after sessionFinished() when the session is ready to be destroyed
    void readyForDeletion();

    void launchWarningsChanged();

private:
    void exec();

    bool startConnectionAsync();

    bool validateLaunch(SDL_Window* testWindow);

    void emitLaunchWarning(QString text);

    bool populateDecoderProperties(SDL_Window* window);

    IAudioRenderer* createAudioRenderer(const POPUS_MULTISTREAM_CONFIGURATION opusConfig);

    bool initializeAudioRenderer();

    bool testAudio(int audioConfiguration);

    int getAudioRendererCapabilities(int audioConfiguration);

    int getWindowDimensions(int& x, int& y,
                             int& width, int& height);

    void toggleFullscreen();

    void notifyMouseEmulationMode(bool enabled);
#ifdef Q_OS_WIN
    void toggleStreamKeyboard();
    void stopStreamTextInput();
    bool handleStreamTextInput(const SDL_Event& event);
#endif

    SDL_DisplayMode optimalDisplayMode(int displayIndex, int videoWidth, int videoHeight) const;
    void updateOptimalWindowDisplayMode();

    enum class DecoderAvailability {
        None,
        Software,
        Hardware
    };

    static
    DecoderAvailability getDecoderAvailability(SDL_Window* window,
                                               StreamingPreferences::VideoDecoderSelection vds,
                                               int videoFormat, int width, int height, int frameRate);

    static
    bool chooseDecoder(StreamingPreferences::VideoDecoderSelection vds,
                       StreamingPreferences::RendererSelection renderer,
                       SDL_Window* window, int videoFormat, int width, int height,
                       int frameRate, bool enableVsync, bool enableFramePacing,
                       bool testOnly,
                       IVideoDecoder*& chosenDecoder, bool preserveFrameQueue = false);

    static
    void clStageStarting(int stage);
    static void clStageComplete(int stage);

    static
    void clStageFailed(int stage, int errorCode);

    static
    void clConnectionTerminated(int errorCode);

    static
    void clLogMessage(const char* format, ...);

    static
    void clRumble(unsigned short controllerNumber, unsigned short lowFreqMotor, unsigned short highFreqMotor);

    static
    void clConnectionStatusUpdate(int connectionStatus);

    static
    void clSetHdrMode(bool enabled);

    static
    void clRumbleTriggers(uint16_t controllerNumber, uint16_t leftTrigger, uint16_t rightTrigger);

    static
    void clSetMotionEventState(uint16_t controllerNumber, uint8_t motionType, uint16_t reportRateHz);

    static
    void clSetControllerLED(uint16_t controllerNumber, uint8_t r, uint8_t g, uint8_t b);

    static
    void clSetAdaptiveTriggers(uint16_t controllerNumber, uint8_t eventFlags, uint8_t typeLeft, uint8_t typeRight, uint8_t *left, uint8_t *right);

    static
    int arInit(int audioConfiguration,
               const POPUS_MULTISTREAM_CONFIGURATION opusConfig,
               void* arContext, int arFlags);

    static
    void arCleanup();

    static
    void arDecodeAndPlaySample(char* sampleData, int sampleLength);

    static
    int drSetup(int videoFormat, int width, int height, int frameRate, void*, int);

    static
    void drCleanup();

    static
    int drSubmitDecodeUnit(PDECODE_UNIT du);

    StreamingPreferences* m_Preferences;
    bool m_IsFullScreen;
    SupportedVideoFormatList m_SupportedVideoFormats; // Sorted in order of descending priority
    STREAM_CONFIGURATION m_StreamConfig;
    FramePacing::Plan m_PacingPlan{FramePacing::MinimumLatency, 0};
    DECODER_RENDERER_CALLBACKS m_VideoCallbacks;
    AUDIO_RENDERER_CALLBACKS m_AudioCallbacks;
    NvComputer* m_Computer;
    NvApp m_App;
    int m_ConfirmedApp = 0;
    int m_ReconnectFps = 0;
    int m_RequestedFps = 0;
    bool m_SuperEnabled = false;
    QString m_SuperMode;
    QSize m_DesktopSize;
    bool m_AudioExitUnavailable = false;
    bool m_MuteOnExit = false;
    std::atomic_bool m_Cancelled{false};
    bool m_IslandOpen = false;
    bool m_PreviousCapture = false;
    bool m_ExitOnQuitConfirmation = false;
    bool m_KeepHostApp = false;
    bool m_ConfirmQuit = false;
    int m_IslandRow = 0;
    int m_DraftFps = 0;
    int m_DraftBitrate = 0;
    int m_RequestedBitrate = 0;
    QSize m_DraftDesktopSize;
    QSize m_ClientSize;
    bool m_SupportsSuper = false;
    QString m_IslandMessage;
    std::future<std::pair<bool, QString>> m_DisplayUpdate;
    void updateLiveDesktop(bool enabled);
    void pollIsland();
#ifdef Q_OS_WIN
    enum class IslandPage { Status, Picture, Input, End };
    enum class StreamAlert { None, Network, Decode, Host };
    struct IslandHit { int action; QRectF rect; };
    IslandPage m_Page = IslandPage::Status;
    StreamAlert m_Alert = StreamAlert::None;
    Overlay::StreamSample m_Sample;
    QList<QPair<quint64, double>> m_History;
    std::atomic_bool m_PoorConnection{false};
    bool m_Pinned = false;
    bool m_PinTraffic = true;
    StreamMicrophone m_Microphone;
    bool m_EditingPicture = false;
    int m_ExpandedChoice = -1;
    int m_VisibleChoices = -1;
    IslandSpring m_ChoiceReveal;
    QHash<int, IslandSpring> m_SwitchPositions;
    QPicture paintIslandPage(qreal width, qreal dt, qreal& contentHeight);
    int m_DragSlider = -1, m_SliderPreview = 0;
    QString m_DraftSuperMode;
    int m_DesktopHz = 60;
    int m_DraftDesktopHz = 60;
    int m_NumberField = -1;
    QString m_NumberText;
    bool handleIslandNumber(SDL_Keycode key);
    QVariant islandChoiceValue(int row) const;
    QVariantList islandChoices(int row) const;
    QString islandChoiceLabel(int row, const QVariant& value) const;
    void selectIslandChoice(int row, const QVariant& value);
    void moveIslandSlider(qreal localX, bool commit);
    void setInputSlider(int row, int value);
    bool m_IslandReady = false;
    bool m_ReducedMotion = false;
    QImage m_ConnectionCover;
    QElapsedTimer m_CoverFade;
    void drawConnectionCover(double opacity);
    bool m_ShowFocus = false;
    QElapsedTimer m_SessionTime;
    QElapsedTimer m_PageTransition;
    IslandSpring m_TabSpring, m_HeightSpring, m_AlertSpring, m_OriginX, m_OriginY;
    IslandSpring m_Appearance, m_IdleOpacity, m_FocusY, m_FocusHeight;
    IslandSpring m_DragStretchX, m_DragStretchY;
    QPointF m_DragVelocity;
    QElapsedTimer m_DragClock;
    QPoint m_LastDragPos;
    QPicture m_CurrentPagePicture, m_OutgoingPage;
    qreal m_OutgoingScroll = 0;
    bool m_MotionActive = false;
    bool m_AppearanceStarted = false;
    int m_PageDirection = 1;
    QPointF m_IslandAnchor{1.0, 0.5};
    QPoint m_LegacyIslandPosition{-1, -1};
    QSize m_IslandExtent;
    QSize m_LastWindowSize;
    qreal m_IslandScale = 1;
    QRectF m_ContentClip;
    qreal m_Scroll = 0;
    qreal m_MaxScroll = 0;
    QList<IslandHit> m_Hits;
    QVariantMap m_PictureChanges;
    QVariantMap m_AppliedChanges;
    StreamingPreferences* m_SharedPreferences = nullptr;
    bool m_ReturnToControls = false;
    bool m_SupportsExitMute = false;
    SDL_FingerID m_IslandFinger = -1;
    bool m_TouchScrolling = false;
    bool m_TouchMoved = false;
    qreal m_TouchScrollOrigin = 0;
    qint64 m_LastSamplePoll = -500;
    QPoint m_TouchStart;
    void refreshIslandSample();
    void drawPinnedStats();
    void drawMouseModeStatus();
    void togglePinnedStats();
    void changeIslandPage(int page);
    void activateIslandRow(int row, int direction);
    void setIslandAnchor(QPoint position);
    void focusIslandRow(int direction);
    void setIslandOpen(bool open);
    void applyLivePreference(const char* key, bool value);
#endif
    void snapshotIslandInputs();
    bool consumeHeldInput(const SDL_Event& event);
    QSet<int> m_HeldKeys;
    Uint32 m_HeldMouse = 0;
    QSet<QPair<int,int>> m_HeldPadButtons;
    QHash<SDL_JoystickID, Uint32> m_IslandChordButtons;
    QSet<QPair<int,int>> m_HeldAxes;
    QSet<QPair<int,int>> m_NavAxes;

    QElapsedTimer m_QuitTimer;
    bool handleIslandEvent(const SDL_Event& event);
    void drawIsland();
#ifdef Q_OS_WIN
    void drawTouchGamepad();
    VIDEO_STATS m_FinalStats{};
    TouchGamepad m_TouchGamepad;
    bool m_Compact = false, m_PreCompactFullscreen = false;
    SDL_Rect m_PreCompactWindow{};
    QElapsedTimer m_KeyboardOpened;
    QSet<SDL_Scancode> m_TextKeys;
    bool m_ImeComposing = false, m_KeyboardSeen = false;
    bool m_CaptureBeforeCompact = false;
    QVariantList m_DisplayFrameRates;
    void refreshDisplayFrameRates();
    QElapsedTimer m_CompactFocusLoss;
    void enterCompactAfterFocusLoss();
    void toggleCompactWindow();
#endif
    QPoint m_IslandOrigin{24, 24};
    QPoint m_DragStart;
    QPoint m_DragOrigin;
    bool m_IslandDragging = false;
    bool m_DragMoved = false;
    QElapsedTimer m_IslandTransition;
    QElapsedTimer m_IslandIdle;
    qint64 m_LastAnimationFrame = 0;
    float m_TransitionFrom = 0;
    float m_Expansion = 0;
    bool m_OrbDimmed = false;



    SDL_Window* m_Window;
    IVideoDecoder* m_VideoDecoder;
    SDL_mutex* m_DecoderLock;
    bool m_AudioMuted;
    Uint32 m_FullScreenFlag;
    QQuickWindow* m_QtWindow;
    bool m_UnexpectedTermination;
    SdlInputHandler* m_InputHandler;
    int m_MouseEmulationRefCount;
    int m_FlushingWindowEventsRef;
    QStringList m_LaunchWarnings;
    bool m_ShouldExit;

    bool m_AsyncConnectionSuccess;
    int m_PortTestResults;

    int m_ActiveVideoFormat;
    int m_ActiveVideoWidth;
    int m_ActiveVideoHeight;
    int m_ActiveVideoFrameRate;

    OpusMSDecoder* m_OpusDecoder;
    IAudioRenderer* m_AudioRenderer;
    OPUS_MULTISTREAM_CONFIGURATION m_ActiveAudioConfig;
    OPUS_MULTISTREAM_CONFIGURATION m_OriginalAudioConfig;
    int m_AudioSampleCount;
    Uint32 m_DropAudioEndTime;

    Overlay::OverlayManager m_OverlayManager;

    static CONNECTION_LISTENER_CALLBACKS k_ConnCallbacks;
    static Session* s_ActiveSession;
    static QSemaphore s_ActiveSessionSemaphore;
};
