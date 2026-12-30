// ============================================================================
// MarcControl DLL Entry Point
// Single-instance guard + CLI slice handoff + QApplication lifecycle
// ============================================================================

#include "mainwindow.h"
#include "ProjectManager.h"

#include <QApplication>
#include <QDebug>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QString>
#include <QStringList>
#include <QSurfaceFormat>

#ifdef MARCCONTROL_EXPORTS
    #define MARCCONTROL_API __declspec(dllexport)
#else
    #define MARCCONTROL_API __declspec(dllimport)
#endif

static QApplication* g_app = nullptr;
static MainWindow* g_mainWindow = nullptr;

namespace {

constexpr const char* kMachineIpcPipe = "MarcSLM_MachineControl_IPC_v1";

struct StartupArguments {
    QString machineId;
    QString sliceFilePath;
    QString configFilePath;
    QString slicerIpcPipe = QStringLiteral("MarcSLM_Slicer_IPC_v1");
    qint64 slicerPid = 0;
    bool forceSimMode = false;
};

StartupArguments parseStartupArguments(const QStringList& args) {
    StartupArguments parsed;
    for (int i = 1; i < args.size(); ++i) {
        const QString& a = args[i];
        if (a == QStringLiteral("--machine") && i + 1 < args.size()) {
            parsed.machineId = args[++i];
        } else if (a == QStringLiteral("--slice-file") && i + 1 < args.size()) {
            parsed.sliceFilePath = args[++i];
        } else if (a == QStringLiteral("--config-file") && i + 1 < args.size()) {
            parsed.configFilePath = args[++i];
        } else if (a == QStringLiteral("--slicer-ipc") && i + 1 < args.size()) {
            parsed.slicerIpcPipe = args[++i];
        } else if (a == QStringLiteral("--slicer-pid") && i + 1 < args.size()) {
            parsed.slicerPid = args[++i].toLongLong();
        } else if (a == QStringLiteral("--sim-mode")) {
            parsed.forceSimMode = true;
        } else if (!a.startsWith(QLatin1Char('-')) && a.endsWith(QStringLiteral(".marc"), Qt::CaseInsensitive)) {
            parsed.sliceFilePath = a;
        }
    }
    return parsed;
}

bool forwardToExistingInstanceIfRunning(const StartupArguments& args) {
    QLocalSocket sock;
    sock.connectToServer(QString::fromLatin1(kMachineIpcPipe), QIODevice::WriteOnly);
    if (!sock.waitForConnected(110)) {
        return false;
    }

    QJsonObject obj;
    obj[QStringLiteral("cmd")] = args.sliceFilePath.isEmpty()
                                     ? QStringLiteral("raise")
                                     : QStringLiteral("load_slice");
    if (!args.machineId.isEmpty())      obj[QStringLiteral("machine_id")] = args.machineId;
    if (!args.sliceFilePath.isEmpty())  obj[QStringLiteral("marc_path")] = args.sliceFilePath;
    if (!args.configFilePath.isEmpty()) obj[QStringLiteral("config_path")] = args.configFilePath;
    if (!args.slicerIpcPipe.isEmpty())  obj[QStringLiteral("slicer_ipc")] = args.slicerIpcPipe;
    if (args.slicerPid > 0)             obj[QStringLiteral("slicer_pid")] = static_cast<double>(args.slicerPid);
    obj[QStringLiteral("sim_mode")] = args.forceSimMode;

    QByteArray line = QJsonDocument(obj).toJson(QJsonDocument::Compact);
    line.append('\n');
    sock.write(line);
    sock.flush();
    sock.waitForBytesWritten(150);
    sock.disconnectFromServer();
    return true;
}

} // namespace

extern "C" {

MARCCONTROL_API int runApplication(int argc, char* argv[]) {
    try {
        // Configure OpenGL 3.3 Core + 4x MSAA format for 3D simulation viewport
        QSurfaceFormat glFmt;
        glFmt.setRenderableType(QSurfaceFormat::OpenGL);
        glFmt.setVersion(3, 3);
        glFmt.setProfile(QSurfaceFormat::CoreProfile);
        glFmt.setDepthBufferSize(24);
        glFmt.setSamples(4);
        glFmt.setSwapBehavior(QSurfaceFormat::DoubleBuffer);
        QSurfaceFormat::setDefaultFormat(glFmt);

        g_app = new QApplication(argc, argv);
        g_app->setApplicationName("MarcSLM Control System");
        g_app->setOrganizationName("Shahid Mustafa");
        g_app->setApplicationVersion(QString("%1.%2.%3").arg(4).arg(1).arg(0));

        const StartupArguments startup = parseStartupArguments(g_app->arguments());

        // Single-instance hardware safety guard: never open two controllers fighting over RTC5/OPC!
        if (forwardToExistingInstanceIfRunning(startup)) {
            qDebug() << "MarcControl.dll: Forwarded focus/slice request to existing Machine Control instance.";
            delete g_app;
            g_app = nullptr;
            return 0;
        }

        g_mainWindow = new MainWindow();
        g_mainWindow->configureSuiteBridge(
            startup.machineId,
            startup.sliceFilePath,
            startup.configFilePath,
            startup.slicerIpcPipe,
            startup.slicerPid,
            startup.forceSimMode);
        g_mainWindow->show();

        const int result = g_app->exec();

        delete g_mainWindow;
        g_mainWindow = nullptr;

        delete g_app;
        g_app = nullptr;

        return result;

    } catch (const std::exception& e) {
        qCritical() << "MarcControl.dll: Exception in runApplication:" << e.what();
        return -1;
    } catch (...) {
        qCritical() << "MarcControl.dll: Unknown exception in runApplication";
        return -1;
    }
}

MARCCONTROL_API const char* getVersion() {
    static char version[32];
    snprintf(version, sizeof(version), "%d.%d.%d", 4, 1, 0);
    return version;
}

MARCCONTROL_API const char* getBuildDate() {
    static char buildDate[64];
    snprintf(buildDate, sizeof(buildDate), "%s %s", __DATE__, __TIME__);
    return buildDate;
}

MARCCONTROL_API const char* getProductName() {
    return "MarcSLM Control System";
}

MARCCONTROL_API const char* getCompanyName() {
    return "Shahid Mustafa";
}

MARCCONTROL_API int isCompatible(const char* /*launcherVersion*/) {
    return 1;
}

MARCCONTROL_API int initializeDLL() {
    return 1;
}

MARCCONTROL_API void shutdownDLL() {
}

} // extern "C"

#ifdef _WIN32
#include <windows.h>

BOOL WINAPI DllMain(HINSTANCE /*hinstDLL*/, DWORD fdwReason, LPVOID /*lpvReserved*/) {
    switch (fdwReason) {
        case DLL_PROCESS_ATTACH:
        case DLL_PROCESS_DETACH:
        case DLL_THREAD_ATTACH:
        case DLL_THREAD_DETACH:
            break;
    }
    return TRUE;
}
#endif // _WIN32
