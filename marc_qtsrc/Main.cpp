#include "mainwindow.h"
#include <QApplication>
#include "../presentation/theme/ThemeManager.hpp"
#include <QIcon>
#include <QDir>

#ifdef _WIN32
#include <windows.h>
#endif

// --------------------
// Windows DLL handling (for delay-loaded / dynamically loaded DLLs)
// Note: Implicitly linked DLLs (Qt6, libmarcapi.dll, MinGW runtimes) are
// resolved by the Windows PE loader BEFORE main() executes, so they must
// reside alongside MarcSLM.exe (or on PATH).
// --------------------
#ifdef _WIN32
static void setupWindowsDllSearchPath()
{
    wchar_t exePath[MAX_PATH] = {0};
    DWORD len = GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) {
        return;
    }

    std::wstring exeDir(exePath);
    size_t pos = exeDir.find_last_of(L"\\/");
    if (pos == std::wstring::npos) {
        return;
    }
    exeDir = exeDir.substr(0, pos);

    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    AddDllDirectory(exeDir.c_str());

    std::wstring binDir = exeDir + L"\\bin";
    DWORD attrs = GetFileAttributesW(binDir.c_str());
    if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY)) {
        AddDllDirectory(binDir.c_str());
    }
}
#endif

int main(int argc, char* argv[])
{
#ifdef _WIN32
    // Must execute before any runtime LoadLibrary / Qt initialization
    setupWindowsDllSearchPath();

    // Register Qt plugin root directories BEFORE QApplication constructs
    // so platforms/qwindows.dll is found regardless of working directory.
    wchar_t modulePath[MAX_PATH] = {0};
    if (GetModuleFileNameW(nullptr, modulePath, MAX_PATH) > 0) {
        QString exeDir = QDir::fromNativeSeparators(QString::fromWCharArray(modulePath));
        const qsizetype slashPos = exeDir.lastIndexOf('/');
        if (slashPos != -1) {
            exeDir = exeDir.left(slashPos);
            for (const QString& candidate : {exeDir, exeDir + "/plugins", exeDir + "/../plugins", exeDir + "/bin"}) {
                if (QDir(candidate).exists()) {
                    QCoreApplication::addLibraryPath(QDir(candidate).canonicalPath());
                }
            }
        }
    }
#endif

    QApplication app(argc, argv);
    auto &theme = MarcSLM::Presentation::ThemeManager::instance();
    theme.applySavedTheme();
    app.setStyleSheet(MarcSLM::Presentation::ThemeManager::buildStylesheet(theme.currentTheme()));

    // --------------------
    // Main window
    // --------------------
    MainWindow w;
    w.setWindowTitle("MarcSLM");
    w.setWindowIcon(QIcon(":/icons/icon3.png"));
    w.show();

    return app.exec();
}
