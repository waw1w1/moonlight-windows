#include "computermodel.h"

#include <QThreadPool>
#include "settings/superscreen.h"

static int desktopIndex(const NvComputer* computer)
{
    int first = -1;
    for (int i = 0; i < computer->appList.size(); ++i) {
        const auto& app = computer->appList[i];
        QString name = app.name.trimmed().toLower();
        if (name == "desktop" || name == "windows desktop" || name == QStringLiteral("桌面") || name == QStringLiteral("windows 桌面")) {
            if (app.id == computer->currentGameId) return i;
            if (first < 0) first = i;
        }
    }
    return first;
}

QVariantMap ComputerModel::superScreen(QString uuid) const
{
    return SuperScreen::load(uuid).values();
}

void ComputerModel::saveSuperScreen(QString uuid, bool enabled, QString mode, int width, int height, int hz)
{
    SuperScreen config{enabled, mode, width, height, hz};
    if (config.valid() && !uuid.isEmpty()) QSettings().setValue("superScreen/" + uuid, config.values());
}

void ComputerModel::retryApps(int index)
{
    if (index < 0 || index >= m_Computers.size()) return;
    auto host = m_Computers[index];
    QWriteLocker lock(&host->lock);
    host->retryAppList = true;
    host->appListFailed = false;
    lock.unlock();
    emit dataChanged(this->index(index, 0), this->index(index, 0), {AppListFailedRole});
}

Session* ComputerModel::desktopSession(int index)
{
    if (index < 0 || index >= m_Computers.size()) return nullptr;
    auto computer = m_Computers[index];
    QReadLocker locker(&computer->lock);
    int app = desktopIndex(computer);
    if (app < 0 || (computer->currentGameId && computer->currentGameId != computer->appList[app].id)) return nullptr;
    NvApp desktop = computer->appList[app];
    locker.unlock();
    return new Session(computer, desktop);
}

ComputerModel::ComputerModel(QObject* object)
    : QAbstractListModel(object) {}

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
    case NameRole:
        return computer->name;
    case OnlineRole:
        return computer->state == NvComputer::CS_ONLINE;
    case PairedRole:
        return computer->pairState == NvComputer::PS_PAIRED;
    case AppListLoadedRole: return computer->appListLoaded;
    case RunningNameRole:
        for (const auto& app : computer->appList)
            if (app.id == computer->currentGameId) return app.name;
        return QString();
    case AppListFailedRole: return computer->appListFailed;
    case CurrentGameRole: return computer->currentGameId;
    case BusyRole:
        return computer->currentGameId != 0;
    case WakeableRole:
        return computer->macAddress.size() == 6;
    case WakeStatusRole:
        return int(m_WakeStatus.value(computer->uuid, Idle));
    case StatusUnknownRole:
        return computer->state == NvComputer::CS_UNKNOWN;
    case ServerSupportedRole:
        return computer->isSupportedServerVersion;
    case UuidRole: return computer->uuid;
    case NvidiaServerRole: return computer->isNvidiaServerSoftware;
    case SuperScreenRole: return computer->supportsSuperScreen || SuperScreen::load(computer->uuid).enabled;
    case DesktopRole: return desktopIndex(computer) >= 0;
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

    names[NameRole] = "name";
    names[OnlineRole] = "online";
    names[PairedRole] = "paired";
    names[AppListLoadedRole] = "appListLoaded";
    names[RunningNameRole] = "runningName";
    names[AppListFailedRole] = "appListFailed";
    names[CurrentGameRole] = "currentGameId";
    names[BusyRole] = "busy";
    names[WakeStatusRole] = "wakeStatus";
    names[WakeableRole] = "wakeable";
    names[StatusUnknownRole] = "statusUnknown";
    names[ServerSupportedRole] = "serverSupported";
    names[UuidRole] = "uuid";
    names[NvidiaServerRole] = "nvidiaServer";
    names[SuperScreenRole] = "supportsSuperScreen";
    names[DesktopRole] = "hasDesktop";
    names[DetailsRole] = "details";

    return names;
}

Session* ComputerModel::createSessionForCurrentGame(int computerIndex)
{
    if (computerIndex < 0 || computerIndex >= m_Computers.size()) return nullptr;
    auto host = m_Computers[computerIndex];
    QReadLocker locker(&host->lock);
    if (!host->currentGameId) return nullptr;
    for (const auto& app : host->appList) {
        if (app.id == host->currentGameId) {
            auto selected = app;
            locker.unlock();
            return new Session(host, selected);
        }
    }
    return nullptr;
}

void ComputerModel::deleteComputer(int computerIndex)
{
    Q_ASSERT(computerIndex >= 0 && computerIndex < m_Computers.count());

    updateWakeStatus(m_Computers[computerIndex]->uuid, Idle);
    beginRemoveRows(QModelIndex(), computerIndex, computerIndex);

    // m_Computer[computerIndex] will be deleted by this call
    m_ComputerManager->deleteHost(m_Computers[computerIndex]);

    // Remove the now invalid item
    m_Computers.removeAt(computerIndex);

    endRemoveRows();
}

void ComputerModel::updateWakeStatus(const QString& uuid, WakeStatus status)
{
    if (status == Idle || status == SendFailed || status == TimedOut) {
        if (auto timer = m_WakeTimers.take(uuid)) {
            timer->stop();
            timer->deleteLater();
        }
    }
    if (m_WakeStatus.value(uuid, Idle) == status) return;
    if (status == Idle) m_WakeStatus.remove(uuid);
    else m_WakeStatus.insert(uuid, status);
    for (int i = 0; i < m_Computers.size(); ++i) {
        if (m_Computers[i]->uuid == uuid) {
            emit dataChanged(index(i, 0), index(i, 0), {WakeStatusRole});
            break;
        }
    }
}

void ComputerModel::wakeComputer(int computerIndex)
{
    if (computerIndex < 0 || computerIndex >= m_Computers.size()) return;
    auto computer = m_Computers[computerIndex];
    QReadLocker lock(&computer->lock);
    if (computer->state != NvComputer::CS_OFFLINE || computer->macAddress.size() != 6 ||
        m_WakeTimers.contains(computer->uuid)) return;
    const NvComputer host = *computer;
    lock.unlock();

    auto timer = new QTimer(this);
    timer->setSingleShot(true);
    m_WakeTimers.insert(host.uuid, timer);
    updateWakeStatus(host.uuid, Sending);
    connect(timer, &QTimer::timeout, this, [this, uuid = host.uuid] {
        updateWakeStatus(uuid, TimedOut);
    });

    auto sent = std::make_shared<bool>(false);
    auto worker = QThread::create([host, sent] { *sent = host.wake(); });
    // Tying the callback to this attempt also handles host deletion during DNS lookup.
    connect(worker, &QThread::finished, timer, [this, uuid = host.uuid, timer, sent] {
        if (m_WakeTimers.value(uuid) != timer) return;
        updateWakeStatus(uuid, *sent ? Waiting : SendFailed);
        if (*sent) timer->start(30000);
    });
    connect(worker, &QThread::finished, worker, &QObject::deleteLater);
    worker->start();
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

void ComputerModel::pairComputer(int computerIndex, QString pin)
{
    Q_ASSERT(computerIndex >= 0 && computerIndex < m_Computers.count());

    if (m_PairCancellation) return;
    m_PairHost = m_Computers[computerIndex];
    m_PairCancellation = std::make_shared<std::atomic_bool>(false);
    m_ComputerManager->pairHost(m_PairHost, pin, m_PairCancellation);
}

void ComputerModel::handlePairingCompleted(NvComputer* host, QString error)
{
    if (host != m_PairHost) return;
    if (m_PairCancellation->load()) error.clear();
    m_PairHost = nullptr;
    m_PairCancellation.reset();
    emit pairingCompleted(error.isEmpty() ? QVariant() : error);
}

void ComputerModel::handleComputerStateChanged(NvComputer* computer)
{
    QVector<NvComputer*> newComputerList = m_ComputerManager->getComputers();

    if (newComputerList.contains(computer) && m_WakeStatus.contains(computer->uuid)) {
        QReadLocker lock(&computer->lock);
        bool online = computer->state == NvComputer::CS_ONLINE;
        lock.unlock();
        if (online) updateWakeStatus(computer->uuid, Idle);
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
