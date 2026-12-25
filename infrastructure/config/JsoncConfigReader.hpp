#ifndef MARCSLM_INFRASTRUCTURE_CONFIG_JSONCCONFIGREADER_HPP
#define MARCSLM_INFRASTRUCTURE_CONFIG_JSONCCONFIGREADER_HPP

#include "../../core/config/BuildConfigSummary.hpp"

#include <QString>

namespace MarcSLM {
namespace Infrastructure {

/**
 * @brief Reads and validates marc_build_config.json (JSONC with // and block comments).
 */
class JsoncConfigReader {
public:
    /**
     * @brief Parses build configuration summary fields ("layer_thickness", "support_type", etc.)
     *        from a JSON or JSONC file on disk.
     */
    static bool readBuildConfig(const QString& filePath,
                                Config::BuildConfigSummary& outSummary,
                                QString& outError);

    /**
     * @brief Writes a comment-stripped JSON copy into `targetFilePath` ensuring 3D support
     *        mesh export flags (`support_material`, `support_3d_mesh_enabled`,
     *        `support_export_mesh`, `support_export_low_res`) are enabled for preview runs.
     */
    static bool writePreviewConfigOverride(const QString& sourceFilePath,
                                           const QString& targetFilePath,
                                           QString& outError);
};

} // namespace Infrastructure
} // namespace MarcSLM

#endif // MARCSLM_INFRASTRUCTURE_CONFIG_JSONCCONFIGREADER_HPP
