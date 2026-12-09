#pragma once

#include "streamtelemetry.h"
#include <QSemaphore>
#include <QElapsedTimer>
#include <QQuickWindow>
#include <QQuickView>

#include <Limelight.h>
#include <opus_multistream.h>
#include "settings/streamingpreferences.h"
#include "input/input.h"
#include "video/decoder.h"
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

    friend class SdlInputHandler;
    friend class DeferredSessionCleanupTask;
    friend class AsyncConnectionStartThread;

public:
    StreamTelemetry telemetry;
    Q_PROPERTY(bool hasSuperScreen READ hasSuperScreen CONSTANT)
    Q_INVOKABLE qint64 elapsedStreamSeconds() const {
        return m_StreamClock.isValid() ? m_StreamClock.elapsed() / 1000 : 0;
    }
    Q_PROPERTY(QString sessionHost READ sessionHost CONSTANT)
    QString sessionHost() const { return m_Computer->name; }
    Q_PROPERTY(QString sessionApp READ sessionApp CONSTANT)
    QString sessionApp() const { return m_App.name; }
    Q_INVOKABLE void setCoverRevealing(bool revealing) { m_CoverRevealing = revealing; }
    Q_PROPERTY(QVariantMap cachedCover READ cachedCover CONSTANT)
    QVariantMap cachedCover() const;
    Q_PROPERTY(QString islandShortcut READ islandShortcut CONSTANT)
    QString islandShortcut() const { return m_Preferences->islandF8 ? "F8" : "Ctrl+Alt+Shift+M"; }
    Q_INVOKABLE void reconnectCurrent(const QVariantMap& pendingPictureSettings = {}) {
        if (m_RemoteQuitPending) return;
        m_PendingPictureSettings = pendingPictureSettings;
        if (m_DisplayPending) {
            m_ReconnectAfterDisplay = true;
            return;
        }
        m_ReconnectRequested = true;
        endFromIsland(false);
    }
    Q_PROPERTY(bool connectionPoor READ connectionPoor NOTIFY connectionPoorChanged)
    bool connectionPoor() const { return m_ConnectionPoor; }
    Q_PROPERTY(bool islandWarningsEnabled READ islandWarningsEnabled CONSTANT)
    bool islandWarningsEnabled() const { return m_Preferences->connectionWarnings; }
    Q_PROPERTY(int targetFps READ targetFps CONSTANT)
    int targetFps() const { return m_StreamConfig.fps; }
    Q_PROPERTY(QString videoMode READ videoMode CONSTANT)
    bool hasSuperScreen() const { return m_Computer->supportsSuperScreen; }
    QString videoMode() const { return QString("%1 × %2 · %3 fps").arg(m_StreamConfig.width).arg(m_StreamConfig.height).arg(m_StreamConfig.fps); }
    Q_INVOKABLE QVariantMap displayConfig() const;
    Q_INVOKABLE QVariantMap streamReadings() { return telemetry.readings(); }
    Q_INVOKABLE void applyDisplay(bool enabled, QString mode, int width, int height, int hz);
    Q_INVOKABLE void moveIsland(int dx, int dy);
    Q_INVOKABLE void saveIslandPosition();
    Q_INVOKABLE void setIslandExpanded(bool expanded);
    Q_INVOKABLE void toggleIslandMouse();
    Q_INVOKABLE void setKeyCaptureMode(int mode);
    Q_INVOKABLE int keyCaptureMode() const { return int(m_Preferences->captureSysKeysMode); }
    Q_INVOKABLE bool systemKeysBeforeIsland() const { return m_SystemKeysBeforeIsland; }
    Q_INVOKABLE void setVolumeKeysToHost(bool enabled);
    Q_INVOKABLE bool supportsScreenKeyboard() const;
    Q_PROPERTY(bool hasTouchscreen READ hasTouchscreen CONSTANT)
    bool hasTouchscreen() const;
    Q_INVOKABLE void openScreenKeyboard();

    Q_INVOKABLE QVariantMap inputOptions() const;
    Q_INVOKABLE void setInputOptions(bool swapFaces, bool swapMouse, bool reverseScroll);
    Q_INVOKABLE int controllerOpacity() const { return QSettings().value("controller/opacity", 90).toInt(); }
    Q_INVOKABLE void setControllerOpacity(int value);
    Q_PROPERTY(bool supportsTouchController READ supportsTouchController CONSTANT)
    bool supportsTouchController() const { return SDL_VERSION_ATLEAST(2, 0, 14) && hasTouchscreen(); }
    Q_INVOKABLE bool controllerEnabled() const { return QSettings().value("controller/enabled", false).toBool(); }
    void applyTouchController(bool enabled, bool edit);
    Q_INVOKABLE void setTouchController(bool enabled, bool edit);
    Q_INVOKABLE void controllerMask(QVariantList rectangles);
    Q_INVOKABLE void controllerInput(QString name, bool down, double x, double y);
    Q_INVOKABLE bool compactController() const { return QSettings().value("controller/compact", false).toBool(); }
    Q_INVOKABLE bool controllerGuide() const { return QSettings().value("controller/guide", true).toBool(); }
    Q_INVOKABLE void setControllerButtons(bool compact, bool guide);
    Q_INVOKABLE QVariantMap controllerLayout() const { return QSettings().value("controller/layout").toMap(); }
    Q_INVOKABLE void saveControllerLayout(QVariantMap layout) { QSettings().setValue("controller/layout", layout); }
    Q_INVOKABLE void endFromIsland(bool quit);
    Q_PROPERTY(bool reconnectRequested READ reconnectRequested)
    bool reconnectRequested() const { return m_ReconnectRequested; }
    Q_INVOKABLE Session* replacementSession(bool afterError = false) {
        auto next = new Session(m_Computer, m_App, m_Preferences);
        next->m_ResumeRequested = !afterError || m_ResumeRequested || m_StreamClock.isValid();
        next->m_ReopenControls = !afterError;
        next->m_StreamClock = m_StreamClock;
        next->m_ReconnectTab = m_ReconnectTab;
        next->m_PendingPictureSettings = m_PendingPictureSettings;
        return next;
    }
    Q_INVOKABLE QVariantMap videoSettings() const;
    Q_INVOKABLE void reconnectVideo(int width, int height, int fps, int bitrate, int codec, QVariantMap options);
    Q_INVOKABLE bool stretchVideo() const;
    Q_INVOKABLE void setStretchVideo(bool enabled);
    Q_INVOKABLE bool toggleMiniWindow();
    Q_INVOKABLE void setLocalVibration(bool fallback, int strength, bool screenGamepad);
    Q_INVOKABLE int rumbleStrength() const { return QSettings().value("input/rumbleStrength", 100).toInt(); }
    Q_INVOKABLE void setMouseControls(bool gamepad, int stick, bool sideButtons);
    Q_INVOKABLE void setRumbleStrength(int percent);
    Q_INVOKABLE void setTrackpad(bool enabled);
    Q_INVOKABLE bool trackpadEnabled() const { return !m_Preferences->absoluteTouchMode; }
    Q_INVOKABLE void setPinned(bool pinned) { QSettings().setValue("island/pinned", pinned); }
    Q_INVOKABLE bool isPinned() const { return QSettings().value("island/pinned", false).toBool(); }
    explicit Session(NvComputer* computer, NvApp& app, StreamingPreferences *preferences = nullptr);
    virtual ~Session();

    Q_INVOKABLE bool initialize(QQuickWindow* qtWindow);
    Q_INVOKABLE void start();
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
    void connectionPoorChanged();
    void screenApplied(QString message);
    void stageStarting(QString stage);
    void connectionStepCompleted(int bit);

    void stageFailed(QString stage, int errorCode, QString failingPorts);

    void connectionStarted();
    void videoWindowReady(QRect bounds, bool waitingForFrame);
    void videoGeometryChanged(QRect bounds);
    void firstFramePresented();
    void postStreamLatency(QString message);
    void leavingVideo(QRect bounds);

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

    void getWindowDimensions(int& x, int& y,
                             int& width, int& height);

    void toggleFullscreen();

    void notifyMouseEmulationMode(bool enabled);

    int windowDisplayIndex() const;
    bool optimalDisplayMode(int displayIndex, int videoWidth, int videoHeight, SDL_DisplayMode& bestMode) const;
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
                       IVideoDecoder*& chosenDecoder, bool preserveFrames = false,
                       int colorRange = COLOR_RANGE_LIMITED);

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
    int m_LaunchFps = 0;
    bool m_PreserveFrames = false;
    STREAM_CONFIGURATION m_StreamConfig{};
    QString m_DisplayQuery;
    QQuickView* m_Island = nullptr;
    static QRect streamWindowGeometry(SDL_Window* window);
    void restoreIslandPosition();
    QPointF m_IslandFraction{1.0, 0.5};
    bool m_IslandExpanded = false;
    bool m_MiniWindow = false;
    bool m_CaptureBeforeMini = false;
    Uint32 m_PreviousWindowFlags = 0;
    SDL_Rect m_PreviousWindowRect{};
    bool m_ScreenKeyboardOpen = false;
    bool m_ConnectionPoor = false;
    bool m_SystemKeysBeforeIsland = false;
    bool m_RestoreCapture = false;
    bool m_DisplayPending = false;
    bool m_ReconnectAfterDisplay = false;
    std::atomic_bool m_RemoteQuitPending{false};
    bool m_TerminatedDuringQuit = false;
    QString m_RemoteQuitError;
    void requestRemoteQuit();
    bool m_DisconnectOnly = false;
    bool m_CoverRevealing = false;
    QElapsedTimer m_StreamClock;
    int m_ReconnectTab = 0;
    QVariantMap m_PendingPictureSettings;
    bool m_ReconnectRequested = false;
    bool m_ResumeRequested = false;
    bool m_ReopenControls = false;
    bool handleIslandEvent(const SDL_Event& event);
    void createIsland();
    QQuickView* m_ControllerView = nullptr;
    SDL_Joystick* m_VirtualJoystick = nullptr;
    void positionController();
    DECODER_RENDERER_CALLBACKS m_VideoCallbacks;
    AUDIO_RENDERER_CALLBACKS m_AudioCallbacks;
    NvComputer* m_Computer;
    NvApp m_App;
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
