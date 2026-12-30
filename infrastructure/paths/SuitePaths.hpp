#ifndef MARCSLM_INFRASTRUCTURE_PATHS_SUITEPATHS_HPP
#define MARCSLM_INFRASTRUCTURE_PATHS_SUITEPATHS_HPP

#include <QDateTime>
#include <QString>
#include <QStringList>

namespace MarcSLM {
namespace Infrastructure {

/**
 * @brief Working-directory-independent path resolver separating read-only install
 *        binaries (e.g. C:\Program Files\MarcSLM\bin or MarcSLM_Install\bin) from
 *        writable operator workspaces (%USERPROFILE%\Documents\MarcSLM).
 */
class SuitePaths {
public:
    static QString executableDir();
    static QString userWorkspaceRoot();
    static QString defaultSliceOutputDir();
    static QString defaultConfigsDir();

    /**
     * @brief Tests whether `dirPath` allows creating and deleting a small probe file.
     */
    static bool isDirectoryWritable(const QString& dirPath);

    /**
     * @brief Ensures the process current working directory is writable (switching to
     *        `userWorkspaceRoot()` when launched from Program Files or system shortcuts).
     */
    static void ensureWritableWorkingDirectory();

    /**
     * @brief Finds the most recently modified `.marc` slice file across candidate output
     *        directories (optionally filtering out files older than `notOlderThan`).
     */
    static QString findNewestMarcSliceFile(const QStringList& candidateDirs,
                                           const QDateTime& notOlderThan = QDateTime());
};

} // namespace Infrastructure
} // namespace MarcSLM

#endif // MARCSLM_INFRASTRUCTURE_PATHS_SUITEPATHS_HPP
