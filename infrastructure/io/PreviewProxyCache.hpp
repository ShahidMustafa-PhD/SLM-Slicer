#ifndef MARCSLM_INFRASTRUCTURE_IO_PREVIEWPROXYCACHE_HPP
#define MARCSLM_INFRASTRUCTURE_IO_PREVIEWPROXYCACHE_HPP

#include <QString>
#include <QTemporaryDir>

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>

namespace MarcSLM {
namespace Infrastructure {

/**
 * @brief Session-scoped RAII manager for collision-free binary STL preview proxy files
 *        generated when importing OBJ, AMF, 3MF, POV, or custom-scaled STL models.
 *
 * Thread-safe: `allocateProxyStlPath()` and `releaseProxyFile()` may be called from
 * either the GUI thread or background import worker threads. The underlying temporary
 * directory (`mslm-preview-XXXXXX`) is automatically deleted when `PreviewProxyCache`
 * is destroyed on application exit.
 */
class PreviewProxyCache {
public:
    PreviewProxyCache() = default;
    ~PreviewProxyCache() = default;

    PreviewProxyCache(const PreviewProxyCache&) = delete;
    PreviewProxyCache& operator=(const PreviewProxyCache&) = delete;

    /**
     * @brief Allocates a unique, collision-free `.stl` path inside the managed temp directory.
     */
    QString allocateProxyStlPath(QString& outError);

    /**
     * @brief Deletes a previously allocated proxy STL file if it resides inside this cache's directory.
     */
    void releaseProxyFile(const QString& proxyFilePath);

    /**
     * @brief Removes all currently cached proxy files and resets the temporary directory.
     */
    void clearAll();

private:
    bool ensureDirectoryUnlocked(QString& outError);

    std::mutex m_mutex;
    std::unique_ptr<QTemporaryDir> m_tempDir;
    std::atomic<std::uint64_t> m_sequence{1};
};

} // namespace Infrastructure
} // namespace MarcSLM

#endif // MARCSLM_INFRASTRUCTURE_IO_PREVIEWPROXYCACHE_HPP
