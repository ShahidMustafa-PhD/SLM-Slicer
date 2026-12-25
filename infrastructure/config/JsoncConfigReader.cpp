#include "JsoncConfigReader.hpp"
#include "../../core/config/JsoncStripper.hpp"

#include <QByteArray>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>

#include <algorithm>
#include <string>

namespace MarcSLM {
namespace Infrastructure {

namespace {

bool loadJsoncObject(const QString& filePath, QJsonObject& outObj, QString& outError) {
    QFile file(filePath);
    if (!file.exists()) {
        outError = QString("Configuration file does not exist: %1").arg(filePath);
        return false;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        outError = QString("Unable to open configuration file: %1").arg(filePath);
        return false;
    }

    const QByteArray rawBytes = file.readAll();
    file.close();

    const std::string stripped = Config::JsoncStripper::stripComments(
        std::string_view(rawBytes.constData(), static_cast<std::size_t>(rawBytes.size())));

    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(
        QByteArray::fromRawData(stripped.data(), static_cast<qsizetype>(stripped.size())),
        &parseError);

    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        outError = QString("Invalid JSON/JSONC in '%1' (offset %2): %3")
                       .arg(filePath)
                       .arg(parseError.offset)
                       .arg(parseError.errorString());
        return false;
    }

    outObj = doc.object();
    return true;
}

} // namespace

bool JsoncConfigReader::readBuildConfig(const QString& filePath,
                                        Config::BuildConfigSummary& outSummary,
                                        QString& outError) {
    QJsonObject obj;
    if (!loadJsoncObject(filePath, obj, outError)) {
        return false;
    }

    Config::BuildConfigSummary summary{};
    if (obj.contains("layer_thickness") && obj.value("layer_thickness").isDouble()) {
        const double lt = obj.value("layer_thickness").toDouble(0.05);
        if (lt > 1e-5) {
            summary.layerThicknessMm = lt;
        }
    }
    if (obj.contains("duplicate_distance") && obj.value("duplicate_distance").isDouble()) {
        summary.duplicateDistanceMm = std::max(0.0, obj.value("duplicate_distance").toDouble(6.0));
    }
    if (obj.contains("support_material") && obj.value("support_material").isBool()) {
        summary.supportMaterialEnabled = obj.value("support_material").toBool(true);
    }
    if (obj.contains("support_3d_mesh_enabled") && obj.value("support_3d_mesh_enabled").isBool()) {
        summary.support3dMeshEnabled = obj.value("support_3d_mesh_enabled").toBool(true);
    }
    if (obj.contains("support_type") && obj.value("support_type").isString()) {
        const QString st = obj.value("support_type").toString().trimmed();
        if (!st.isEmpty()) {
            summary.supportType = st.toStdString();
        }
    }
    if (obj.contains("support_export_mesh") && obj.value("support_export_mesh").isBool()) {
        summary.supportExportMesh = obj.value("support_export_mesh").toBool(true);
    }
    if (obj.contains("support_export_low_res") && obj.value("support_export_low_res").isBool()) {
        summary.supportExportLowRes = obj.value("support_export_low_res").toBool(true);
    }
    if (obj.contains("support_export_circle_facets") && obj.value("support_export_circle_facets").isDouble()) {
        summary.supportExportCircleFacets = std::clamp(obj.value("support_export_circle_facets").toInt(6), 4, 32);
    }
    if (obj.contains("support_export_part_mesh") && obj.value("support_export_part_mesh").isBool()) {
        summary.supportExportPartMesh = obj.value("support_export_part_mesh").toBool(false);
    }

    outSummary = std::move(summary);
    return true;
}

bool JsoncConfigReader::writePreviewConfigOverride(const QString& sourceFilePath,
                                                   const QString& targetFilePath,
                                                   QString& outError) {
    QJsonObject obj;
    if (!loadJsoncObject(sourceFilePath, obj, outError)) {
        return false;
    }

    obj.insert("support_material", true);
    obj.insert("support_3d_mesh_enabled", true);
    obj.insert("support_export_mesh", true);
    obj.insert("support_export_low_res", true);

    QFile outFile(targetFilePath);
    if (!outFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        outError = QString("Unable to write preview config override: %1").arg(targetFilePath);
        return false;
    }
    const QByteArray bytes = QJsonDocument(obj).toJson(QJsonDocument::Indented);
    if (outFile.write(bytes) != bytes.size()) {
        outError = QString("Short write while saving preview config override: %1").arg(targetFilePath);
        return false;
    }
    outFile.close();
    return true;
}

} // namespace Infrastructure
} // namespace MarcSLM
