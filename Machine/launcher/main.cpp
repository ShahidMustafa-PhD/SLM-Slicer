// ============================================================================
// MarcSLM Launcher - Minimal Out-of-Process Host Executable
// Resolves MarcControl.dll strictly relative to its own executable directory
// (never relying on QDir::currentPath()), enabling Desktop shortcuts, Start
// Menu launches, and direct Slicer-to-Machine IPC launches from any CWD.
// ============================================================================

#include <QApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLibrary>
#include <QMessageBox>
#include <QString>

#ifdef _WIN32
#include <windows.h>
#endif

typedef int (*RunApplicationFunc)(int, char**);
typedef const char* (*GetVersionFunc)();
typedef const char* (*GetBuildDateFunc)();
typedef const char* (*GetProductNameFunc)();
typedef int (*InitializeDLLFunc)();
typedef void (*ShutdownDLLFunc)();

namespace {

QString resolveLauncherExecutableDir(int argc, char* argv[]) {
#ifdef _WIN32
    wchar_t modulePath[32768] = {0};
    const DWORD len = GetModuleFileNameW(nullptr, modulePath, 32767);
    if (len > 0 && len < 32767) {
        return QFileInfo(QString::fromWCharArray(modulePath, static_cast<int>(len))).absolutePath();
    }
#endif
    if (argc > 0 && argv && argv[0]) {
        return QFileInfo(QString::fromLocal8Bit(argv[0])).absolutePath();
    }
    return QDir::currentPath();
}

bool checkForUpdates(const QString& exeDir, const QString& dllPath, int argc, char* argv[]) {
    const QString updatePath = QDir(exeDir).filePath(QStringLiteral("updates/MarcControl.dll.new"));
    const QString oldPath = dllPath + QStringLiteral(".old");

    if (!QFileInfo::exists(updatePath)) {
        return false;
    }

    if (QFileInfo::exists(oldPath)) {
        QFile::remove(oldPath);
    }
    if (QFileInfo::exists(dllPath)) {
        if (!QFile::rename(dllPath, oldPath)) {
            qWarning() << "Failed to backup current MarcControl.dll";
            return false;
        }
    }
    if (!QFile::rename(updatePath, dllPath)) {
        qCritical() << "Failed to apply MarcControl.dll update - restoring backup";
        if (QFileInfo::exists(oldPath)) {
            QFile::rename(oldPath, dllPath);
        }
        return false;
    }

    {
        QApplication tempApp(argc, argv);
        QMessageBox::information(
            nullptr,
            QStringLiteral("Update Applied"),
            QStringLiteral("MarcControl.dll has been updated to a new version.\n\n"
                           "MarcSLM Machine Control will now start."),
            QMessageBox::Ok);
    }
    return true;
}

} // namespace

int main(int argc, char* argv[]) {
    const QString exeDir = resolveLauncherExecutableDir(argc, argv);

#ifdef _WIN32
    // Ensure sibling DLLs (RTC5DLLx64.dll, open62541.dll, Qt6*.dll) resolve from bin/ regardless of CWD
    const QString nativeExeDir = QDir::toNativeSeparators(exeDir);
    SetDllDirectoryW(reinterpret_cast<LPCWSTR>(nativeExeDir.utf16()));
#endif

    const QString dllPath = QDir(exeDir).filePath(QStringLiteral("MarcControl.dll"));
    checkForUpdates(exeDir, dllPath, argc, argv);

    if (!QFileInfo::exists(dllPath)) {
        const QString errorMsg = QStringLiteral(
            "MarcControl.dll not found!\n\n"
            "Expected location:\n%1\n\n"
            "Please verify the MarcSLM Suite installation.")
            .arg(QDir::toNativeSeparators(dllPath));
        qCritical().noquote() << errorMsg;
        QApplication tempApp(argc, argv);
        QMessageBox::critical(nullptr, QStringLiteral("MarcSLM Machine Control — Launch Error"), errorMsg);
        return 1;
    }

    QLibrary dll(dllPath);
    dll.setLoadHints(QLibrary::ResolveAllSymbolsHint);

    if (!dll.load()) {
        const QString errorMsg = QStringLiteral(
            "Failed to load MarcControl.dll\n\n"
            "Location: %1\n"
            "Error: %2\n\n"
            "Ensure all runtime DLLs (Qt6, RTC5DLLx64.dll, open62541.dll) reside next to MarcSLM_Launcher.exe.")
            .arg(QDir::toNativeSeparators(dllPath), dll.errorString());
        qCritical().noquote() << errorMsg;
        QApplication tempApp(argc, argv);
        QMessageBox::critical(nullptr, QStringLiteral("MarcSLM Machine Control — Load Error"), errorMsg);
        return 1;
    }

    auto runApp         = reinterpret_cast<RunApplicationFunc>(dll.resolve("runApplication"));
    auto getVersion     = reinterpret_cast<GetVersionFunc>(dll.resolve("getVersion"));
    auto getBuildDate   = reinterpret_cast<GetBuildDateFunc>(dll.resolve("getBuildDate"));
    auto getProductName = reinterpret_cast<GetProductNameFunc>(dll.resolve("getProductName"));
    auto initDLL        = reinterpret_cast<InitializeDLLFunc>(dll.resolve("initializeDLL"));
    auto shutdownDLL    = reinterpret_cast<ShutdownDLLFunc>(dll.resolve("shutdownDLL"));

    if (!runApp) {
        const QString errorMsg = QStringLiteral(
            "Invalid MarcControl.dll: required entry point 'runApplication' was not found.");
        qCritical().noquote() << errorMsg;
        QApplication tempApp(argc, argv);
        QMessageBox::critical(nullptr, QStringLiteral("MarcSLM Machine Control — Entry Error"), errorMsg);
        dll.unload();
        return 1;
    }

    if (getVersion && getBuildDate && getProductName) {
        qDebug() << "Product:" << QString::fromUtf8(getProductName())
                 << "Version:" << QString::fromUtf8(getVersion())
                 << "Built:"   << QString::fromUtf8(getBuildDate());
    }

    if (initDLL && !initDLL()) {
        QApplication tempApp(argc, argv);
        QMessageBox::critical(
            nullptr,
            QStringLiteral("MarcSLM Machine Control — Initialization Error"),
            QStringLiteral("Failed to initialize MarcControl.dll."));
        dll.unload();
        return 1;
    }

    const int result = runApp(argc, argv);

    if (shutdownDLL) {
        shutdownDLL();
    }

    dll.unload();
    return result;
}
