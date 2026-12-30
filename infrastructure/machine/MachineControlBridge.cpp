#include "MachineControlBridge.hpp"
#include "../paths/SuitePaths.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QProcess>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace MarcSLM {
namespace Infrastructure {

MachineControlBridge::MachineControlBridge(QObject* parent)
    : QObject(parent)
{
    startSlicerIpcServer();

    m_healthTimer.setInterval(2000);
    connect(&m_healthTimer, &QTimer::timeout, this, &MachineControlBridge::refreshConnectionState);
    m_healthTimer.start();

    // Initial check in case Machine Control was already started standalone before Slicer
    refreshConnectionState();
}

MachineControlBridge::~MachineControlBridge() {
    m_healthTimer.stop();
    if (m_slicerServer) {
        m_slicerServer->close();
    }
}

void MachineControlBridge::startSlicerIpcServer() {
    m_slicerServer = new QLocalServer(this);
    QLocalServer::removeServer(QString::fromLatin1(kSlicerIpcPipeName));
    if (m_slicerServer->listen(QString::fromLatin1(kSlicerIpcPipeName))) {
        connect(m_slicerServer, &QLocalServer::newConnection,
                this, &MachineControlBridge::handleIncomingClientConnection);
    }
}

void MachineControlBridge::handleIncomingClientConnection() {
    if (!m_slicerServer) {
        return;
    }
    while (QLocalSocket* client = m_slicerServer->nextPendingConnection()) {
        connect(client, &QLocalSocket::readyRead, this, [this, client]() {
            while (client->canReadLine()) {
                const QByteArray line = client->readLine().trimmed();
                if (!line.isEmpty()) {
                    processIncomingJsonLine(line);
                }
            }
            const QByteArray rem = client->readAll().trimmed();
            if (!rem.isEmpty()) {
                processIncomingJsonLine(rem);
            }
        });
        connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
    }
}

void MachineControlBridge::processIncomingJsonLine(const QByteArray& line) {
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(line, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        return;
    }

    const QJsonObject obj = doc.object();
    const QString cmd = obj.value(QStringLiteral("cmd")).toString();
    if (obj.contains(QStringLiteral("pid"))) {
        m_remotePid = static_cast<qint64>(obj.value(QStringLiteral("pid")).toDouble(0.0));
    }

    if (cmd == QStringLiteral("raise")) {
        emit raiseSlicerWindowRequested();
    } else if (cmd == QStringLiteral("status")) {
        const QString st = obj.value(QStringLiteral("state")).toString().toLower();
        const QString detail = obj.value(QStringLiteral("detail")).toString();
        m_launchGraceTicks = 0;
        if (st == QStringLiteral("stopped")) {
            m_remotePid = 0;
            setState(MachineRunState::Stopped, detail);
        } else if (st == QStringLiteral("building")) {
            setState(MachineRunState::BuildActive, detail);
        } else if (st == QStringLiteral("simulating")) {
            setState(MachineRunState::Simulating, detail);
        } else {
            setState(MachineRunState::Ready, detail);
        }
    }
}

QString MachineControlBridge::resolveLauncherExecutablePath() const {
    const QString exeDir = SuitePaths::executableDir();
    const QStringList candidates = {
        QDir(exeDir).filePath(QStringLiteral("MarcSLM_Launcher.exe")),
        QDir(exeDir).filePath(QStringLiteral("../MarcSLM/MarcSLM_Launcher.exe")),
        QDir(exeDir).filePath(QStringLiteral("../Machine/install/MarcSLM_Launcher.exe"))
    };
    for (const QString& c : candidates) {
        const QFileInfo fi(c);
        if (fi.exists() && fi.isFile()) {
            return QDir::cleanPath(fi.absoluteFilePath());
        }
    }
    return QDir::cleanPath(candidates.front());
}

bool MachineControlBridge::isLauncherInstalled() const {
    return QFileInfo::exists(resolveLauncherExecutablePath());
}

QString MachineControlBridge::statusText() const {
    switch (m_state) {
    case MachineRunState::Launching:   return tr("Machine: Launching...");
    case MachineRunState::Ready:       return m_lastDetail.isEmpty() ? tr("Machine: Ready") : tr("Machine: %1").arg(m_lastDetail);
    case MachineRunState::Simulating:  return tr("Machine: 3D Sim Active");
    case MachineRunState::BuildActive: return tr("Machine: LASER BUILD ACTIVE");
    case MachineRunState::Stopped:
    default:                           return tr("Machine: Stopped");
    }
}

void MachineControlBridge::setState(MachineRunState next, const QString& detail) {
    if (m_state == next && m_lastDetail == detail) {
        return;
    }
    m_state = next;
    m_lastDetail = detail;
    emit stateChanged(m_state, m_lastDetail);
}

bool MachineControlBridge::sendCommandToRunningMachine(const QByteArray& jsonPayload, int timeoutMs) {
    QLocalSocket sock;
    sock.connectToServer(QString::fromLatin1(kMachineIpcPipeName), QIODevice::WriteOnly);
    if (!sock.waitForConnected(timeoutMs)) {
        return false;
    }

#ifdef _WIN32
    if (m_remotePid > 0) {
        AllowSetForegroundWindow(static_cast<DWORD>(m_remotePid));
    } else {
        AllowSetForegroundWindow(ASFW_ANY);
    }
#endif

    QByteArray packet = jsonPayload;
    if (!packet.endsWith('\n')) {
        packet.append('\n');
    }
    sock.write(packet);
    sock.flush();
    sock.waitForBytesWritten(timeoutMs);
    sock.disconnectFromServer();
    return true;
}

void MachineControlBridge::refreshConnectionState() {
    // Fast check: if we know the OS PID, verify whether the process is still alive
#ifdef _WIN32
    if (m_remotePid > 0) {
        HANDLE hProc = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION,
                                   FALSE,
                                   static_cast<DWORD>(m_remotePid));
        if (!hProc) {
            m_remotePid = 0;
            m_launchGraceTicks = 0;
            setState(MachineRunState::Stopped);
            return;
        }
        const DWORD waitRes = WaitForSingleObject(hProc, 0);
        CloseHandle(hProc);
        if (waitRes == WAIT_OBJECT_0) {
            m_remotePid = 0;
            m_launchGraceTicks = 0;
            setState(MachineRunState::Stopped);
            return;
        }
    }
#endif

    QLocalSocket probe;
    probe.connectToServer(QString::fromLatin1(kMachineIpcPipeName), QIODevice::WriteOnly);
    if (probe.waitForConnected(40)) {
        probe.disconnectFromServer();
        m_launchGraceTicks = 0;
        if (m_state == MachineRunState::Stopped || m_state == MachineRunState::Launching) {
            setState(MachineRunState::Ready);
        }
    } else {
        if (m_state == MachineRunState::Launching && m_launchGraceTicks > 0) {
            --m_launchGraceTicks;
            return;
        }
        m_remotePid = 0;
        setState(MachineRunState::Stopped);
    }
}

bool MachineControlBridge::launchOrFocusMachine(const Core::Machine::MachineProfile& profile,
                                                const QString& marcSlicePath,
                                                const QString& configJsonPath,
                                                QString* outError) {
    QJsonObject cmdObj;
    cmdObj[QStringLiteral("cmd")] = marcSlicePath.isEmpty()
                                        ? QStringLiteral("raise")
                                        : QStringLiteral("load_slice");
    cmdObj[QStringLiteral("machine_id")] = QString::fromStdString(profile.id);
    cmdObj[QStringLiteral("machine_name")] = QString::fromStdString(profile.displayName);
    cmdObj[QStringLiteral("sim_mode")] = profile.defaultSimulationMode;
    cmdObj[QStringLiteral("slicer_ipc")] = QString::fromLatin1(kSlicerIpcPipeName);
    cmdObj[QStringLiteral("slicer_pid")] = static_cast<double>(QCoreApplication::applicationPid());
    if (!marcSlicePath.isEmpty()) {
        cmdObj[QStringLiteral("marc_path")] = QDir::toNativeSeparators(marcSlicePath);
    }
    if (!configJsonPath.isEmpty()) {
        cmdObj[QStringLiteral("config_path")] = QDir::toNativeSeparators(configJsonPath);
    }

    const QByteArray payload = QJsonDocument(cmdObj).toJson(QJsonDocument::Compact);

    // 1. Single-instance fast path: if Machine Control is already running, focus & hand off slice (< 15 ms)
    if (sendCommandToRunningMachine(payload, 140)) {
        if (m_state == MachineRunState::Stopped) {
            setState(MachineRunState::Ready);
        }
        emit logMessage(marcSlicePath.isEmpty()
                            ? tr("-Switched focus to running Machine Control window (%1).")
                                  .arg(QString::fromStdString(profile.displayName))
                            : tr("-Sent slice '%1' to running Machine Control window.")
                                  .arg(QFileInfo(marcSlicePath).fileName()));
        return true;
    }

    // 2. Cold-launch path: spawn detached MarcSLM_Launcher.exe next to MarcSLM.exe
    const QString launcherExe = resolveLauncherExecutablePath();
    if (!QFileInfo::exists(launcherExe)) {
        const QString err = tr("Machine Control executable was not found at:\n%1\n\n"
                               "Ensure MARCSLM_BUILD_MACHINE=ON when building the MarcSLM Suite.")
                                .arg(QDir::toNativeSeparators(launcherExe));
        if (outError) {
            *outError = err;
        }
        emit logMessage(QStringLiteral("-") + err);
        return false;
    }

    QStringList args;
    args << QStringLiteral("--machine")    << QString::fromStdString(profile.id)
         << QStringLiteral("--slicer-ipc") << QString::fromLatin1(kSlicerIpcPipeName)
         << QStringLiteral("--slicer-pid") << QString::number(QCoreApplication::applicationPid());
    if (profile.defaultSimulationMode) {
        args << QStringLiteral("--sim-mode");
    }
    if (!marcSlicePath.isEmpty() && QFileInfo::exists(marcSlicePath)) {
        args << QStringLiteral("--slice-file") << QDir::toNativeSeparators(marcSlicePath);
    }
    if (!configJsonPath.isEmpty() && QFileInfo::exists(configJsonPath)) {
        args << QStringLiteral("--config-file") << QDir::toNativeSeparators(configJsonPath);
    }

#ifdef _WIN32
    AllowSetForegroundWindow(ASFW_ANY);
#endif

    qint64 pid = 0;
    const QString workingDir = QFileInfo(launcherExe).absolutePath();
    if (!QProcess::startDetached(launcherExe, args, workingDir, &pid)) {
        const QString err = tr("Failed to launch Machine Control process: %1")
                                .arg(QDir::toNativeSeparators(launcherExe));
        if (outError) {
            *outError = err;
        }
        emit logMessage(QStringLiteral("-") + err);
        return false;
    }

    m_remotePid = pid;
    m_launchGraceTicks = 5; // Allow up to ~10s for cold startup on slow disks
    setState(MachineRunState::Launching, QString::fromStdString(profile.printerConfigId));

    emit logMessage(marcSlicePath.isEmpty()
                        ? tr("-Launched Machine Control (%1, PID %2).")
                              .arg(QString::fromStdString(profile.displayName))
                              .arg(pid)
                        : tr("-Launched Machine Control (%1, PID %2) with slice '%3'.")
                              .arg(QString::fromStdString(profile.displayName))
                              .arg(pid)
                              .arg(QFileInfo(marcSlicePath).fileName()));
    return true;
}

} // namespace Infrastructure
} // namespace MarcSLM
