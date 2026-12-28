#include "PreviewProxyCache.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>

namespace MarcSLM {
namespace Infrastructure {

bool PreviewProxyCache::ensureDirectoryUnlocked(QString& outError) {
    if (!m_tempDir) {
        m_tempDir = std::make_unique<QTemporaryDir>(
            QDir::tempPath() + QStringLiteral("/mslm-preview-XXXXXX"));
    }
    if (!m_tempDir->isValid()) {
        outError = QStringLiteral("Unable to create session temporary directory for 3D preview proxies.");
        m_tempDir.reset();
        return false;
    }
    return true;
}

QString PreviewProxyCache::allocateProxyStlPath(QString& outError) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!ensureDirectoryUnlocked(outError)) {
        return {};
    }
    const std::uint64_t seq = m_sequence.fetch_add(1);
    return QDir::toNativeSeparators(
        QDir(m_tempDir->path()).filePath(QString("proxy_%1.stl").arg(seq)));
}

void PreviewProxyCache::releaseProxyFile(const QString& proxyFilePath) {
    if (proxyFilePath.isEmpty()) {
        return;
    }
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_tempDir || !m_tempDir->isValid()) {
        return;
    }
    const QString cacheRoot = QDir::cleanPath(m_tempDir->path());
    const QString targetClean = QDir::cleanPath(QFileInfo(proxyFilePath).absoluteFilePath());
    if (targetClean.startsWith(cacheRoot + QLatin1Char('/'), Qt::CaseInsensitive)) {
        QFile::remove(targetClean);
    }
}

void PreviewProxyCache::clearAll() {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_tempDir.reset();
}

} // namespace Infrastructure
} // namespace MarcSLM
