#ifndef MARCSLM_INFRASTRUCTURE_CONFIG_JSONCCONFIGREADER_HPP
#define MARCSLM_INFRASTRUCTURE_CONFIG_JSONCCONFIGREADER_HPP

#include "../../core/config/BuildConfig.hpp"
#include "../../core/config/BuildConfigSummary.hpp"

#include <QString>

namespace MarcSLM {
namespace Infrastructure {

/**
 * @brief Reads and writes commented JSONC build configurations, per-part configs,
 *        and reusable parameter presets using atomic file saves (QSaveFile).
 */
class JsoncConfigReader {
public:
    static bool readFullBuildConfig(const QString& filePath,
                                    Config::BuildConfig& outConfig,
                                    QString& outError);

    static bool readBuildConfig(const QString& filePath,
                                Config::BuildConfigSummary& outSummary,
                                QString& outError);

    static bool writeBuildConfigJsonc(const QString& filePath,
                                      const Config::BuildConfig& config,
                                      const QString& headerComment,
                                      const Config::BuildConfigOverrides* partOverrides,
                                      QString& outError);

    static bool writePreviewConfigOverride(const QString& sourceFilePath,
                                           const QString& targetFilePath,
                                           QString& outError);

    static bool writeOverridesPresetJsonc(const QString& filePath,
                                          const Config::BuildConfigOverrides& overrides,
                                          QString& outError);

    static bool readOverridesPresetJsonc(const QString& filePath,
                                         Config::BuildConfigOverrides& outOverrides,
                                         QString& outError);
};

} // namespace Infrastructure
} // namespace MarcSLM

#endif // MARCSLM_INFRASTRUCTURE_CONFIG_JSONCCONFIGREADER_HPP
