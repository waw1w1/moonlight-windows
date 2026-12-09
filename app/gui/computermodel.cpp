#include "computermodel.h"

#include <QThreadPool>
#include <QSettings>
#include <QTimer>

ComputerModel::ComputerModel(QObject* object)
    : QAbstractListModel(object) {}

QString ComputerModel::selectedHost() const
{
    return QSettings().value("desktopHome/selectedHost").toString();
}

void ComputerModel::selectHost(const QString& uuid)
{
    QSettings().setValue("desktopHome/selectedHost", uuid);
}

void ComputerModel::initialize(ComputerManager* computerManager)
{
    m_ComputerManager = computerManager;
    connect(m_ComputerManager, &ComputerManager::computerStateChanged,
            this, &ComputerModel::handleComputerStateChanged);
    connect(m_ComputerManager, &ComputerManager::pairingCompleted,
            this, &ComputerModel::handlePairingCompleted);

    m_Computers = m_ComputerManager->getComputers();
}

QVariant ComputerModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid()) {
        return QVariant();
    }

    Q_ASSERT(index.row() >= 0 && index.row() < m_Computers.count());

    NvComputer* computer = m_Computers[index.row()];
    QReadLocker lock(&computer->lock);

    switch (role) {
    case SuperScreenRole: return computer->supportsSuperScreen;
    case UuidRole: return computer->uuid;
    case RunningIdRole: return computer->currentGameId;
    case RunningNameRole:
        for (const auto& app : computer->appList)
            if (app.id == computer->currentGameId) return app.name;
        return QString::number(computer->currentGameId);
    case AppListLoadedRole: return computer->appListLoaded;
    case AppListFailedRole: return computer->appListFailed;
    case DesktopIdRole: {
        int first = 0;
        for (const auto& app : computer->appList) {
            const QString name = app.name.trimmed().toCaseFolded();
            if (name == "desktop" || name == "windows desktop" ||
                    name == QStringLiteral("桌面") || name == QStringLiteral("windows 桌面")) {
                if (app.id == computer->currentGameId) return app.id;
                if (!first) first = app.id;
            }
        }
        return first;
    }
    case NameRole:
        return computer->name;
    case OnlineRole:
        return computer->state == NvComputer::CS_ONLINE;
    case PairedRole:
        return computer->pairState == NvComputer::PS_PAIRED;
    case BusyRole:
        return computer->currentGameId != 0;
    case WakeStateRole: {
        auto it=m_Wakes.constFind(computer->uuid);
        return it==m_Wakes.cend() ? 0 : it->waiting ? 2 : 1;
    }
    case WakeableRole:
        return !computer->macAddress.isEmpty();
    case StatusUnknownRole:
        return computer->state == NvComputer::CS_UNKNOWN;
    case ServerSupportedRole:
        return computer->isSupportedServerVersion;
    case DetailsRole: {
        QString state, pairState;

        switch (computer->state) {
        case NvComputer::CS_ONLINE:
            state = tr("Online");
            break;
        case NvComputer::CS_OFFLINE:
            state = tr("Offline");
            break;
        default:
            state = tr("Unknown");
            break;
        }

        switch (computer->pairState) {
        case NvComputer::PS_PAIRED:
            pairState = tr("Paired");
            break;
        case NvComputer::PS_NOT_PAIRED:
            pairState = tr("Unpaired");
            break;
        default:
            pairState = tr("Unknown");
            break;
        }

        return tr("Name: %1").arg(computer->name) + '\n' +
               tr("Status: %1").arg(state) + '\n' +
               tr("Active Address: %1").arg(computer->activeAddress.toString()) + '\n' +
               tr("UUID: %1").arg(computer->uuid) + '\n' +
               tr("Local Address: %1").arg(computer->localAddress.toString()) + '\n' +
               tr("Remote Address: %1").arg(computer->remoteAddress.toString()) + '\n' +
               tr("IPv6 Address: %1").arg(computer->ipv6Address.toString()) + '\n' +
               tr("Manual Address: %1").arg(computer->manualAddress.toString()) + '\n' +
               tr("MAC Address: %1").arg(computer->macAddress.isEmpty() ? tr("Unknown") : QString(computer->macAddress.toHex(':'))) + '\n' +
               tr("Pair State: %1").arg(pairState) + '\n' +
               tr("Running Game ID: %1").arg(computer->state == NvComputer::CS_ONLINE ? QString::number(computer->currentGameId) : tr("Unknown")) + '\n' +
               tr("HTTPS Port: %1").arg(computer->state == NvComputer::CS_ONLINE ? QString::number(computer->activeHttpsPort) : tr("Unknown"));
    }
    default:
        return QVariant();
    }
}

int ComputerModel::rowCount(const QModelIndex& parent) const
{
    // We should not return a count for valid index values,
    // only the parent (which will not have a "valid" index).
    if (parent.isValid()) {
        return 0;
    }

    return m_Computers.count();
}

QHash<int, QByteArray> ComputerModel::roleNames() const
{
    QHash<int, QByteArray> names;

    names[UuidRole] = "hostUuid";
    names[RunningIdRole] = "runningId";
    names[RunningNameRole] = "runningName";
    names[SuperScreenRole] = "supportsSuperScreen";
    names[AppListLoadedRole] = "appListLoaded";
    names[AppListFailedRole] = "appListFailed";
    names[DesktopIdRole] = "desktopId";
    names[NameRole] = "name";
    names[OnlineRole] = "online";
    names[PairedRole] = "paired";
    names[BusyRole] = "busy";
    names[WakeableRole] = "wakeable";
    names[WakeStateRole] = "wakeState";
    names[StatusUnknownRole] = "statusUnknown";
    names[ServerSupportedRole] = "serverSupported";
    names[DetailsRole] = "details";

    return names;
}

Session* ComputerModel::createSessionForCurrentGame(int computerIndex)
{
    Q_ASSERT(computerIndex >= 0 && computerIndex < m_Computers.count());

    NvComputer* computer = m_Computers[computerIndex];

    // We must currently be streaming a game to use this function
    Q_ASSERT(computer->currentGameId != 0);

    for (NvApp& app : computer->appList) {
        if (app.id == computer->currentGameId) {
            return new Session(computer, app);
        }
    }

    // We have a current running app but it's not in our app list
    Q_ASSERT(false);
    return nullptr;
}

void ComputerModel::retryApps(int index)
{
    if (index < 0 || index >= m_Computers.size()) return;
    auto host = m_Computers[index];
    QWriteLocker lock(&host->lock);
    host->retryAppList = true;
    host->appListFailed = false;
    host->appListLoaded = false;
    lock.unlock();
    emit dataChanged(this->index(index, 0), this->index(index, 0), {AppListFailedRole, AppListLoadedRole});
}

Session* ComputerModel::desktopSession(QString uuid, int desktopId, int confirmedId)
{
    for (auto* computer : m_Computers) {
        QReadLocker lock(&computer->lock);
        if (computer->uuid != uuid) continue;
        for (auto& app : computer->appList) {
            if (app.id == desktopId) {
                auto* session = new Session(computer, app);
                session->confirmReplacement(confirmedId);
                return session;
            }
        }
    }
    return nullptr;
}

QVariantMap ComputerModel::desktopSettings(QString uuid)
{
    QSettings settings;
    settings.beginGroup("superScreen/" + uuid);
    QSize size = settings.value("size", QSize(1920, 1080)).toSize();
    return {{"enabled", settings.value("enabled", false)}, {"mode", settings.value("mode", "host")},
            {"width", size.width()}, {"height", size.height()}, {"hz", settings.value("hz", 60)}};
}

void ComputerModel::saveDesktopSettings(QString uuid, bool enabled, QString mode, int width, int height, int hz)
{
    if (uuid.isEmpty() || (mode != "host" && mode != "client" && mode != "custom") ||
            width < 1 || width > 16384 || height < 1 || height > 16384 || hz < 1 || hz > 1000) return;
    QSettings settings;
    settings.beginGroup("superScreen/" + uuid);
    settings.setValue("enabled", enabled);
    settings.setValue("mode", mode);
    settings.setValue("size", QSize(width, height));
    settings.setValue("hz", hz);
}

void ComputerModel::deleteComputer(int computerIndex)
{
    Q_ASSERT(computerIndex >= 0 && computerIndex < m_Computers.count());

    beginRemoveRows(QModelIndex(), computerIndex, computerIndex);

    m_Wakes.remove(m_Computers[computerIndex]->uuid);
    // m_Computer[computerIndex] will be deleted by this call
    m_ComputerManager->deleteHost(m_Computers[computerIndex]);

    // Remove the now invalid item
    m_Computers.removeAt(computerIndex);

    endRemoveRows();
}

class DeferredWakeHostTask : public QObject, public QRunnable
{
    Q_OBJECT
public:
    explicit DeferredWakeHostTask(const NvComputer& host) : m_Host(host) {}
    void run() override { emit sent(m_Host.wake()); }
signals:
    void sent(bool ok);
private:
    NvComputer m_Host;
};

void ComputerModel::notifyWake(const QString& uuid)
{
    for (int row=0;row<m_Computers.size();++row) {
        if (m_Computers[row]->uuid!=uuid) continue;
        emit dataChanged(index(row),index(row),{WakeStateRole});
        return;
    }
}

void ComputerModel::finishWake(const QString& uuid, quint64 serial, const QString& message)
{
    auto it=m_Wakes.find(uuid);
    if (it==m_Wakes.end() || it->serial!=serial) return;
    m_Wakes.erase(it);
    notifyWake(uuid);
    emit wakeFinished(uuid,message);
}

void ComputerModel::wakeComputer(int computerIndex)
{
    if (computerIndex<0 || computerIndex>=m_Computers.size()) return;
    auto* host=m_Computers[computerIndex];
    QReadLocker lock(&host->lock);
    const QString uuid=host->uuid;
    if (m_Wakes.contains(uuid) || host->state==NvComputer::CS_ONLINE || host->macAddress.isEmpty()) return;
    auto* task=new DeferredWakeHostTask(*host);
    lock.unlock();
    const quint64 serial=++m_WakeSerial;
    m_Wakes.insert(uuid,{serial,false});
    notifyWake(uuid);
    connect(task,&DeferredWakeHostTask::sent,this,[this,uuid,serial](bool ok) {
        auto it=m_Wakes.find(uuid);
        if (it==m_Wakes.end() || it->serial!=serial) return;
        if (!ok) { finishWake(uuid,serial,tr("Could not send the wake request.")); return; }
        it->waiting=true;
        notifyWake(uuid);
        QTimer::singleShot(30000,this,[this,uuid,serial] {
            finishWake(uuid,serial,tr("The host did not come online within 30 seconds."));
        });
    },Qt::QueuedConnection);
    QThreadPool::globalInstance()->start(task);
}

void ComputerModel::renameComputer(int computerIndex, QString name)
{
    Q_ASSERT(computerIndex >= 0 && computerIndex < m_Computers.count());

    m_ComputerManager->renameHost(m_Computers[computerIndex], name);
}

QString ComputerModel::generatePinString()
{
    return m_ComputerManager->generatePinString();
}

class DeferredTestConnectionTask : public QObject, public QRunnable
{
    Q_OBJECT
public:
    void run()
    {
        unsigned int portTestResult = LiTestClientConnectivity("qt.conntest.moonlight-stream.org", 443, ML_PORT_FLAG_ALL);
        if (portTestResult == ML_TEST_RESULT_INCONCLUSIVE) {
            emit connectionTestCompleted(-1, QString());
        }
        else {
            char blockedPorts[512];
            LiStringifyPortFlags(portTestResult, "\n", blockedPorts, sizeof(blockedPorts));
            emit connectionTestCompleted(portTestResult, QString(blockedPorts));
        }
    }

signals:
    void connectionTestCompleted(int result, QString blockedPorts);
};

void ComputerModel::testConnectionForComputer(int)
{
    DeferredTestConnectionTask* testConnectionTask = new DeferredTestConnectionTask();
    QObject::connect(testConnectionTask, &DeferredTestConnectionTask::connectionTestCompleted,
                     this, &ComputerModel::connectionTestCompleted);
    QThreadPool::globalInstance()->start(testConnectionTask);
}

// Snapshot the destination on the model thread. Host polling can reorder rows
// and users can remove the entry while its HTTP request is in flight.
class HostActionTask : public QObject, public QRunnable
{
    Q_OBJECT
public:
    HostActionTask(const NvComputer& computer, ComputerModel::HostAction action, int appId)
        : m_Address(computer.activeAddress), m_Port(computer.activeHttpsPort),
          m_Cert(computer.serverCert), m_Uuid(computer.uuid), m_UseTrueUid(!computer.isNvidiaServerSoftware),
          m_Action(action), m_AppId(appId) {}

    void run() override
    {
        NvHTTP http(m_Address, m_Port, m_Cert, m_UseTrueUid);
        QString message;
        try {
            const auto info = http.openConnectionToString(http.m_BaseUrlHttps, "serverinfo", {}, 5000, NvHTTP::NVLL_ERROR);
            NvHTTP::verifyResponseStatus(info);
            if (NvHTTP::getXmlString(info, "uniqueid") != m_Uuid || NvHTTP::getXmlString(info, "PairStatus") != "1")
                throw GfeHttpResponseException(409, ComputerModel::tr("Host identity or pairing changed."));
            if (m_Action == ComputerModel::QuitApplication) {
                const int running = NvHTTP::getCurrentGame(info);
                if (m_AppId <= 0 || running != m_AppId)
                    throw GfeHttpResponseException(409, ComputerModel::tr("The running application changed after confirmation."));
                http.quitApp();
                message = ComputerModel::tr("Application stopped.");
            } else {
                // GameStream specifies HTTP for unpair. Verify the resulting
                // pairing state before reporting success, as the Android client does.
                http.openConnectionToString(http.m_BaseUrlHttp, "unpair", {}, 5000, NvHTTP::NVLL_ERROR);
                const auto after = http.getServerInfo(NvHTTP::NVLL_ERROR);
                if (NvHTTP::getXmlString(after, "uniqueid") != m_Uuid || NvHTTP::getXmlString(after, "PairStatus") != "0")
                    throw GfeHttpResponseException(409, ComputerModel::tr("The host did not confirm unpairing."));
                message = ComputerModel::tr("Host unpaired.");
            }
        } catch (const GfeHttpResponseException& e) {
            message = e.toQString();
        } catch (const QtNetworkReplyException& e) {
            message = e.toQString();
        }
        emit finished(m_Uuid, message);
    }

signals:
    void finished(QString uuid, QString message);

private:
    NvAddress m_Address;
    uint16_t m_Port;
    QSslCertificate m_Cert;
    QString m_Uuid;
    bool m_UseTrueUid;
    ComputerModel::HostAction m_Action;
    int m_AppId;
};

void ComputerModel::runHostAction(const QString& uuid, HostAction action, int confirmedAppId)
{
    for (const auto* computer : std::as_const(m_Computers)) {
        QReadLocker lock(&computer->lock);
        if (computer->uuid != uuid) continue;
        if (computer->state != NvComputer::CS_ONLINE || computer->pairState != NvComputer::PS_PAIRED ||
                computer->serverCert.isNull() || (action != QuitApplication && action != UnpairHost)) break;
        auto* task = new HostActionTask(*computer, action, confirmedAppId);
        connect(task, &HostActionTask::finished, this, &ComputerModel::hostActionFinished, Qt::QueuedConnection);
        QThreadPool::globalInstance()->start(task);
        return;
    }
    emit hostActionFinished(uuid, tr("Host identity or pairing changed."));
}

void ComputerModel::pairComputer(int computerIndex, QString pin)
{
    Q_ASSERT(computerIndex >= 0 && computerIndex < m_Computers.count());

    if (m_PairHost) return;
    m_PairHost = m_Computers[computerIndex];
    m_PairCancelled = std::make_shared<std::atomic_bool>(false);
    m_ComputerManager->pairHost(m_PairHost, pin, m_PairCancelled);
}

void ComputerModel::cancelPairing()
{
    if (m_PairCancelled) m_PairCancelled->store(true);
}

void ComputerModel::handlePairingCompleted(NvComputer* computer, QString error)
{
    if (computer != m_PairHost) return;
    if (m_PairCancelled->load() && !error.isEmpty())
        error = tr("Pairing cancelled. If the host still shows a pending PIN, dismiss it there before trying again.");
    m_PairHost = nullptr;
    m_PairCancelled.reset();
    emit pairingCompleted(error.isEmpty() ? QVariant() : error);
}

void ComputerModel::handleComputerStateChanged(NvComputer* computer)
{
    QVector<NvComputer*> newComputerList = m_ComputerManager->getComputers();
    if (newComputerList.contains(computer)) {
        QReadLocker lock(&computer->lock);
        const auto uuid=computer->uuid;
        const auto attempt=m_Wakes.constFind(uuid);
        if (attempt!=m_Wakes.cend() && computer->state==NvComputer::CS_ONLINE) {
            const auto serial=attempt->serial;
            const auto name=computer->name;
            lock.unlock();
            finishWake(uuid,serial,tr("%1 is online.").arg(name));
        }
    }


    // Reset the model if the structural layout of the list has changed
    if (m_Computers != newComputerList) {
        beginResetModel();
        m_Computers = newComputerList;
        endResetModel();
    }
    else {
        // Let the view know that this specific computer changed
        int index = m_Computers.indexOf(computer);
        emit dataChanged(createIndex(index, 0), createIndex(index, 0));
    }
}

#include "computermodel.moc"
