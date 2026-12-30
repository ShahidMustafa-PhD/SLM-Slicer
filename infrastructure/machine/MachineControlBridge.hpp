#ifndef MARCSLM_INFRASTRUCTURE_MACHINE_MACHINECONTROLBRIDGE_HPP
#define MARCSLM_INFRASTRUCTURE_MACHINE_MACHINECONTROLBRIDGE_HPP

#include "../../core/machine/MachineProfile.hpp"

#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>

#include <cstdint>

class QLocalServer;

namespace MarcSLM {
namespace Infrastructure {

enum class MachineRunState {
    Stopped = 0,
    Launching,
    Ready,
    Simulating,
    BuildActive
};

/**
 * @brief Out-of-process Managed Host & Local IPC Bridge between MarcSLM Slicer
 *        (`MarcSLM.exe`) and Machine Control (`MarcSLM_Launcher.exe` + `MarcControl.dll`).
 *
 * Guarantees:
 * - Zero Qt event-loop or OpenGL context coupling between 3D VTK slicing and RTC5/OPC hardware.
 * - Single-instance window raise (< 15 ms via QLocalSocket) so duplicate hardware controllers never spawn.
 * - Automatic `.marc` slice file + unified JSONC config handoff both on cold start and while open.
 * - Detached OS process ownership: closing Machine Control reclaims 100% of its RAM immediately,
 *   and closing the Slicer NEVER terminates an active laser build.
 */
class MachineControlBridge : public QObject {
    Q_OBJECT

public:
    static constexpr const char* kSlicerIpcPipeName  = "MarcSLM_Slicer_IPC_v1";
    static constexpr const char* kMachineIpcPipeName = "MarcSLM_MachineControl_IPC_v1";

    explicit MachineControlBridge(QObject* parent = nullptr);
    ~MachineControlBridge() override;

    MachineControlBridge(const MachineControlBridge&) = delete;
    MachineControlBridge& operator=(const MachineControlBridge&) = delete;

    MachineRunState state() const noexcept { return m_state; }
    bool isRunning() const noexcept { return m_state != MachineRunState::Stopped; }
    QString statusText() const;
    QString resolveLauncherExecutablePath() const;
    bool isLauncherInstalled() const;

    /**
     * @brief Launches Machine Control if stopped, or switches to its existing window if running.
     *        When `marcSlicePath` is non-empty, hands off the slice file & config immediately.
     */
    bool launchOrFocusMachine(const Core::Machine::MachineProfile& profile,
                              const QString& marcSlicePath = QString(),
                              const QString& configJsonPath = QString(),
                              QString* outError = nullptr);

    /**
     * @brief Non-blocking probe checking whether Machine Control is currently reachable.
     */
    void refreshConnectionState();

signals:
    void stateChanged(MarcSLM::Infrastructure::MachineRunState newState, const QString& detail);
    void raiseSlicerWindowRequested();
    void logMessage(const QString& message);

private:
    void startSlicerIpcServer();
    void handleIncomingClientConnection();
    void processIncomingJsonLine(const QByteArray& line);
    bool sendCommandToRunningMachine(const QByteArray& jsonPayload, int timeoutMs = 150);
    void setState(MachineRunState next, const QString& detail = QString());

    QLocalServer* m_slicerServer = nullptr;
    QTimer m_healthTimer;
    MachineRunState m_state = MachineRunState::Stopped;
    QString m_lastDetail;
    qint64 m_remotePid = 0;
    int m_launchGraceTicks = 0;
};

} // namespace Infrastructure
} // namespace MarcSLM

#endif // MARCSLM_INFRASTRUCTURE_MACHINE_MACHINECONTROLBRIDGE_HPP
