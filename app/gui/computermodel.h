#include "backend/computermanager.h"
#include "streaming/session.h"

#include <QAbstractListModel>

class ComputerModel : public QAbstractListModel
{
    Q_OBJECT

    enum Roles
    {
        NameRole = Qt::UserRole,
        OnlineRole,
        PairedRole,
        BusyRole,
        WakeableRole,
        WakeStatusRole,
        StatusUnknownRole,
        ServerSupportedRole,
        UuidRole,
        SuperScreenRole,
        NvidiaServerRole,
        DesktopRole,
        AppListLoadedRole,
        RunningNameRole,
        AppListFailedRole,
        CurrentGameRole,
        DetailsRole
    };

public:
    enum WakeStatus { Idle, Sending, Waiting, TimedOut, SendFailed };
    Q_ENUM(WakeStatus)

    explicit ComputerModel(QObject* object = nullptr);

    // Must be called before any QAbstractListModel functions
    Q_INVOKABLE void initialize(ComputerManager* computerManager);

    QVariant data(const QModelIndex &index, int role) const override;

    int rowCount(const QModelIndex &parent) const override;

    virtual QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE void deleteComputer(int computerIndex);

    Q_INVOKABLE QString rememberedHost() const { return QSettings().value("selectedHost").toString(); }
    Q_INVOKABLE void rememberHost(QString uuid) { QSettings().setValue("selectedHost", uuid); }
    Q_INVOKABLE QString detailsFor(int row) const { return data(index(row, 0), DetailsRole).toString(); }
    Q_INVOKABLE QString generatePinString();
    Q_INVOKABLE QVariantMap superScreen(QString uuid) const;
    Q_INVOKABLE void saveSuperScreen(QString uuid, bool enabled, QString mode, int width, int height, int hz);
    Q_INVOKABLE void retryApps(int index);
    Q_INVOKABLE Session* desktopSession(int computerIndex);

    Q_INVOKABLE void cancelPairing() { if (m_PairCancellation) m_PairCancellation->store(true); }
    Q_INVOKABLE void pairComputer(int computerIndex, QString pin);

    Q_INVOKABLE void testConnectionForComputer(int computerIndex);

    Q_INVOKABLE void wakeComputer(int computerIndex);

    Q_INVOKABLE void renameComputer(int computerIndex, QString name);

    Q_INVOKABLE Session* createSessionForCurrentGame(int computerIndex);

signals:
    void pairingCompleted(QVariant error);
    void connectionTestCompleted(int result, QString blockedPorts);

private slots:
    void handleComputerStateChanged(NvComputer* computer);

    void handlePairingCompleted(NvComputer* computer, QString error);

private:
    void updateWakeStatus(const QString& uuid, WakeStatus status);
    QHash<QString, WakeStatus> m_WakeStatus;
    QHash<QString, QTimer*> m_WakeTimers;
    std::shared_ptr<std::atomic_bool> m_PairCancellation;
    NvComputer* m_PairHost = nullptr;
    QVector<NvComputer*> m_Computers;
    ComputerManager* m_ComputerManager;
};
