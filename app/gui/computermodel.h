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
        WakeableRole, WakeStateRole,
        StatusUnknownRole,
        ServerSupportedRole,
        UuidRole, RunningIdRole, DesktopIdRole, RunningNameRole,
        SuperScreenRole, DetailsRole, AppListLoadedRole, AppListFailedRole
    };

public:
    explicit ComputerModel(QObject* object = nullptr);

    // Must be called before any QAbstractListModel functions
    Q_INVOKABLE void initialize(ComputerManager* computerManager);

    QVariant data(const QModelIndex &index, int role) const override;

    int rowCount(const QModelIndex &parent) const override;

    virtual QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE void retryApps(int index);
    Q_INVOKABLE Session* desktopSession(QString uuid, int desktopId, int confirmedId);
    Q_INVOKABLE QVariantMap desktopSettings(QString uuid);
    Q_INVOKABLE void saveDesktopSettings(QString uuid, bool enabled, QString mode, int width, int height, int hz);
    Q_INVOKABLE void deleteComputer(int computerIndex);

    Q_INVOKABLE QString selectedHost() const;
    Q_INVOKABLE void selectHost(const QString& uuid);
    Q_INVOKABLE QString generatePinString();

    enum HostAction { QuitApplication, UnpairHost };
    Q_ENUM(HostAction)
    Q_INVOKABLE void runHostAction(const QString& uuid, HostAction action, int confirmedAppId);
    Q_INVOKABLE void cancelPairing();
    Q_INVOKABLE void pairComputer(int computerIndex, QString pin);

    Q_INVOKABLE void testConnectionForComputer(int computerIndex);

    Q_INVOKABLE void wakeComputer(int computerIndex);

    Q_INVOKABLE void renameComputer(int computerIndex, QString name);

    Q_INVOKABLE Session* createSessionForCurrentGame(int computerIndex);

signals:
    void pairingCompleted(QVariant error);
    void hostActionFinished(QString uuid, QString message);
    void wakeFinished(QString uuid, QString message);
    void connectionTestCompleted(int result, QString blockedPorts);

private slots:
    void handleComputerStateChanged(NvComputer* computer);

    void handlePairingCompleted(NvComputer* computer, QString error);

private:
    std::shared_ptr<std::atomic_bool> m_PairCancelled;
    NvComputer* m_PairHost = nullptr;
    struct WakeAttempt { quint64 serial; bool waiting; };
    QHash<QString,WakeAttempt> m_Wakes;
    quint64 m_WakeSerial = 0;
    void finishWake(const QString& uuid, quint64 serial, const QString& message);
    void notifyWake(const QString& uuid);
    QVector<NvComputer*> m_Computers;
    ComputerManager* m_ComputerManager;
};
