#include "SuitePaths.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QUuid>

namespace MarcSLM {
namespace Infrastructure {

QString SuitePaths::executableDir() {
    if (QCoreApplication::instance()) {
        return QDir::cleanPath(QCoreApplication::applicationDirPath());
    }
    return QDir::cleanPath(QDir::currentPath());
}

QString SuitePaths::userWorkspaceRoot() {
    QString base = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (base.isEmpty()) {
        base = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    }
    if (base.isEmpty()) {
        base = QDir::tempPath();
    }
    const QString root = QDir(base).filePath(QStringLiteral("MarcSLM"));
    QDir().mkpath(root);
    return QDir::cleanPath(root);
}

QString SuitePaths::defaultSliceOutputDir() {
    const QString outDir = QDir(userWorkspaceRoot()).filePath(QStringLiteral("OutPut"));
    QDir().mkpath(outDir);
    return QDir::cleanPath(outDir);
}

QString SuitePaths::defaultConfigsDir() {
    const QString cfgDir = QDir(userWorkspaceRoot()).filePath(QStringLiteral("Configs"));
    QDir().mkpath(cfgDir);
    return QDir::cleanPath(cfgDir);
}

bool SuitePaths::isDirectoryWritable(const QString& dirPath) {
    if (dirPath.isEmpty()) {
        return false;
    }
    QDir dir(dirPath);
    if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
        return false;
    }
    const QString probeFile = dir.filePath(
        QStringLiteral(".mslm_write_probe_") + QUuid::createUuid().toString(QUuid::Id128));
    QFile f(probeFile);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    f.close();
    QFile::remove(probeFile);
    return true;
}

void SuitePaths::ensureWritableWorkingDirectory() {
    const QString cwd = QDir::cleanPath(QDir::currentPath());
    const QString lower = cwd.toLower();
    const bool inProtectedSystemTree =
        lower.contains(QStringLiteral("program files")) ||
        lower.contains(QStringLiteral("/windows")) ||
        lower.contains(QStringLiteral("\\windows"));

    if (inProtectedSystemTree || !isDirectoryWritable(cwd)) {
        QDir::setCurrent(userWorkspaceRoot());
    }
}

QString SuitePaths::findNewestMarcSliceFile(const QStringList& candidateDirs,
                                            const QDateTime& notOlderThan) {
    QString bestPath;
    QDateTime bestTime;

    for (const QString& dirPath : candidateDirs) {
        if (dirPath.isEmpty()) {
            continue;
        }
        QDir dir(dirPath);
        if (!dir.exists()) {
            continue;
        }
        const QFileInfoList files = dir.entryInfoList(
            {QStringLiteral("*.marc")},
            QDir::Files | QDir::Readable,
            QDir::Time);
        for (const QFileInfo& fi : files) {
            if (fi.size() <= 0) {
                continue;
            }
            const QDateTime mod = fi.lastModified();
            if (notOlderThan.isValid() && mod.addSecs(2) < notOlderThan) {
                continue;
            }
            if (bestPath.isEmpty() || mod > bestTime) {
                bestPath = fi.absoluteFilePath();
                bestTime = mod;
            }
        }
    }
    return bestPath;
}

} // namespace Infrastructure
} // namespace MarcSLM
