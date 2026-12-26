#include "JsoncConfigReader.hpp"
#include "../../core/config/JsoncStripper.hpp"

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QSaveFile>

#include <cmath>
#include <map>
#include <sstream>
#include <string>
#include <vector>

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

bool jsonValueToParamValue(const Config::ParameterSpec& spec,
                           const QJsonValue& jv,
                           Config::ParamValue& outVal) {
    switch (spec.type) {
    case Config::ParamValueType::Bool:
        if (jv.isBool()) {
            outVal = jv.toBool();
            return true;
        }
        if (jv.isDouble()) {
            outVal = (std::llround(jv.toDouble()) != 0);
            return true;
        }
        return false;
    case Config::ParamValueType::Int:
        if (jv.isDouble()) {
            outVal = static_cast<int>(std::llround(jv.toDouble()));
            return true;
        }
        return false;
    case Config::ParamValueType::Double:
        if (jv.isDouble()) {
            outVal = jv.toDouble();
            return true;
        }
        return false;
    case Config::ParamValueType::EnumString:
    case Config::ParamValueType::FreeString:
        if (jv.isString()) {
            outVal = jv.toString().trimmed().toStdString();
            return true;
        }
        return false;
    }
    return false;
}

int resolveStyleIdFromJsonObject(const QJsonObject& styleObj) {
    if (styleObj.contains(QStringLiteral("id")) && styleObj.value(QStringLiteral("id")).isDouble()) {
        const int id = static_cast<int>(std::llround(styleObj.value(QStringLiteral("id")).toDouble()));
        if (Config::BuildConfigSchema::findDefaultBuildStyle(id) != nullptr) {
            return id;
        }
    }
    if (styleObj.contains(QStringLiteral("name")) && styleObj.value(QStringLiteral("name")).isString()) {
        const std::string name = styleObj.value(QStringLiteral("name")).toString().trimmed().toStdString();
        if (const auto* def = Config::BuildConfigSchema::findDefaultBuildStyleByName(name)) {
            return def->id;
        }
    }
    return 0;
}

void parseBuildStylesArrayIntoConfig(const QJsonArray& arr, Config::BuildConfig& cfg) {
    for (const QJsonValue& entryVal : arr) {
        if (!entryVal.isObject()) continue;
        const QJsonObject stObj = entryVal.toObject();
        const int styleId = resolveStyleIdFromJsonObject(stObj);
        if (styleId <= 0) continue;

        const Config::LaserBuildStyle* currentPtr = cfg.findBuildStyle(styleId);
        if (!currentPtr) continue;
        Config::LaserBuildStyle updated = *currentPtr;

        if (stObj.contains(QStringLiteral("description")) && stObj.value(QStringLiteral("description")).isString()) {
            updated.description = stObj.value(QStringLiteral("description")).toString().trimmed().toStdString();
        }

        for (const std::string& field : Config::BuildConfigSchema::editableStyleFieldNames()) {
            const QString qField = QString::fromStdString(field);
            if (!stObj.contains(qField)) continue;
            const QJsonValue fv = stObj.value(qField);
            if (fv.isDouble()) {
                Config::BuildConfigSchema::writeStyleField(updated, field, fv.toDouble());
            }
        }
        cfg.setBuildStyle(updated);
    }
}

std::string serializeRawJsonValue(const QJsonValue& jv) {
    if (jv.isBool()) {
        return jv.toBool() ? "true" : "false";
    }
    if (jv.isDouble()) {
        return QString::number(jv.toDouble(), 'g', 12).toStdString();
    }
    if (jv.isString()) {
        QJsonArray arr;
        arr.append(jv);
        const QByteArray compact = QJsonDocument(arr).toJson(QJsonDocument::Compact);
        if (compact.size() >= 2) {
            return std::string(compact.constData() + 1, static_cast<std::size_t>(compact.size() - 2));
        }
    }
    if (jv.isObject()) {
        return QJsonDocument(jv.toObject()).toJson(QJsonDocument::Compact).toStdString();
    }
    if (jv.isArray()) {
        return QJsonDocument(jv.toArray()).toJson(QJsonDocument::Compact).toStdString();
    }
    return "null";
}

bool atomicWriteUtf8(const QString& filePath, const std::string& content, QString& outError) {
    const QFileInfo fi(filePath);
    QDir parentDir = fi.dir();
    if (!parentDir.exists() && !parentDir.mkpath(".")) {
        outError = QString("Unable to create directory for config file: %1").arg(parentDir.absolutePath());
        return false;
    }

    QSaveFile saveFile(filePath);
    if (!saveFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        outError = QString("Unable to open config file for writing: %1 (%2)")
                       .arg(filePath, saveFile.errorString());
        return false;
    }

    const qint64 written = saveFile.write(content.data(), static_cast<qint64>(content.size()));
    if (written != static_cast<qint64>(content.size())) {
        saveFile.cancelWriting();
        outError = QString("Short write while saving config file: %1").arg(filePath);
        return false;
    }
    if (!saveFile.commit()) {
        outError = QString("Failed to commit config file to disk: %1 (%2)")
                       .arg(filePath, saveFile.errorString());
        return false;
    }
    return true;
}

} // namespace

bool JsoncConfigReader::readFullBuildConfig(const QString& filePath,
                                            Config::BuildConfig& outConfig,
                                            QString& outError) {
    QJsonObject obj;
    if (!loadJsoncObject(filePath, obj, outError)) {
        return false;
    }

    Config::BuildConfig cfg;
    bool hasBuildStylesArray = false;
    double legacySupportPower = -1.0;
    double legacySupportSpeed = -1.0;

    for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
        const std::string key = it.key().toStdString();

        if (key == "machine_limits" && it.value().isObject()) {
            const QJsonObject limObj = it.value().toObject();
            for (auto limIt = limObj.constBegin(); limIt != limObj.constEnd(); ++limIt) {
                const std::string dottedKey = "machine_limits." + limIt.key().toStdString();
                if (const auto* spec = Config::BuildConfigSchema::findParameter(dottedKey)) {
                    Config::ParamValue pv;
                    if (jsonValueToParamValue(*spec, limIt.value(), pv)) {
                        cfg.setValue(dottedKey, pv);
                    }
                }
            }
            continue;
        }

        if (key == "buildStyles" && it.value().isArray()) {
            hasBuildStylesArray = true;
            continue; // Parsed after layer_thickness is loaded so style layerThickness syncs cleanly
        }

        if (key == "support_laser_power" && it.value().isDouble()) {
            legacySupportPower = it.value().toDouble();
        } else if (key == "support_laser_speed" && it.value().isDouble()) {
            legacySupportSpeed = it.value().toDouble();
        }

        if (Config::BuildConfigSchema::isDiscardedLegacyKey(key)) {
            continue;
        }

        const Config::ParameterSpec* spec = Config::BuildConfigSchema::findParameter(key);
        if (spec) {
            Config::ParamValue pv;
            if (jsonValueToParamValue(*spec, it.value(), pv)) {
                cfg.setValue(key, pv);
            }
        } else {
            cfg.setUnknownRawJsonLiteral(key, serializeRawJsonValue(it.value()));
        }
    }

    if (hasBuildStylesArray) {
        parseBuildStylesArrayIntoConfig(obj.value(QStringLiteral("buildStyles")).toArray(), cfg);
    } else {
        // Migrate pre-unified support_laser_power / support_laser_speed into Support styles #16 & #17
        if (legacySupportPower > 0.0) {
            cfg.setBuildStyleField(16, "laserPower", legacySupportPower);
            cfg.setBuildStyleField(17, "laserPower", legacySupportPower);
        }
        if (legacySupportSpeed > 0.0) {
            cfg.setBuildStyleField(16, "laserSpeed", legacySupportSpeed);
            cfg.setBuildStyleField(17, "laserSpeed", legacySupportSpeed);
        }
    }

    outConfig = std::move(cfg);
    return true;
}

bool JsoncConfigReader::readBuildConfig(const QString& filePath,
                                        Config::BuildConfigSummary& outSummary,
                                        QString& outError) {
    Config::BuildConfig cfg;
    if (!readFullBuildConfig(filePath, cfg, outError)) {
        return false;
    }
    outSummary = cfg.toSummary();
    return true;
}

bool JsoncConfigReader::writeBuildConfigJsonc(const QString& filePath,
                                              const Config::BuildConfig& config,
                                              const QString& headerComment,
                                              const Config::BuildConfigOverrides* partOverrides,
                                              QString& outError) {
    const std::string jsonc = config.toJsoncString(headerComment.toStdString(), partOverrides);
    return atomicWriteUtf8(filePath, jsonc, outError);
}

bool JsoncConfigReader::writePreviewConfigOverride(const QString& sourceFilePath,
                                                   const QString& targetFilePath,
                                                   QString& outError) {
    Config::BuildConfig cfg;
    if (!readFullBuildConfig(sourceFilePath, cfg, outError)) {
        return false;
    }

    cfg.setValue("support_material", true);
    cfg.setValue("support_3d_mesh_enabled", true);
    cfg.setValue("support_export_mesh", true);
    cfg.setValue("support_export_low_res", true);

    return writeBuildConfigJsonc(
        targetFilePath,
        cfg,
        QStringLiteral("MarcSLM Temporary 3D Support Preview Configuration"),
        nullptr,
        outError);
}

bool JsoncConfigReader::writeOverridesPresetJsonc(const QString& filePath,
                                                  const Config::BuildConfigOverrides& overrides,
                                                  QString& outError) {
    std::vector<std::pair<const Config::ParameterSpec*, Config::ParamValue>> scalarItems;
    std::map<int, std::vector<std::pair<std::string, Config::ParamValue>>> sparseStyles;

    for (const auto& kv : overrides) {
        int styleId = 0;
        std::string styleField;
        if (Config::BuildConfigSchema::parseStyleOverrideKey(kv.first, styleId, styleField)) {
            sparseStyles[styleId].emplace_back(styleField, kv.second);
            continue;
        }
        const Config::ParameterSpec* spec = Config::BuildConfigSchema::findParameter(kv.first);
        if (spec && spec->scope == Config::ParamScope::PerPartOverridable) {
            scalarItems.emplace_back(spec, kv.second);
        }
    }

    std::ostringstream oss;
    oss << "{\n"
        << "  // ===========================================================================\n"
        << "  // MarcSLM Per-Part Process & Laser Scan Style Override Preset (JSONC)\n"
        << "  // ===========================================================================\n";

    for (std::size_t i = 0; i < scalarItems.size(); ++i) {
        const auto* spec = scalarItems[i].first;
        const auto& val = scalarItems[i].second;
        std::string valStr;
        if (const auto* b = std::get_if<bool>(&val)) {
            valStr = *b ? "true" : "false";
        } else if (const auto* iv = std::get_if<int>(&val)) {
            valStr = std::to_string(*iv);
        } else if (const auto* dv = std::get_if<double>(&val)) {
            valStr = QString::number(*dv, 'f', spec->decimals).toStdString();
        } else if (const auto* sv = std::get_if<std::string>(&val)) {
            valStr = "\"" + *sv + "\"";
        }
        const bool more = (i + 1 < scalarItems.size()) || !sparseStyles.empty();
        oss << "  \"" << spec->key << "\": " << valStr << (more ? "," : "")
            << " // " << spec->comment << "\n";
    }

    if (!sparseStyles.empty()) {
        oss << "\n  // Sparse thermal-segment laser & galvo style overrides\n"
            << "  \"buildStyles\": [\n";
        std::size_t sIdx = 0;
        for (const auto& entry : sparseStyles) {
            ++sIdx;
            const int sid = entry.first;
            const auto* defStyle = Config::BuildConfigSchema::findDefaultBuildStyle(sid);
            oss << "    { \"id\": " << sid;
            if (defStyle) {
                oss << ", \"name\": \"" << defStyle->name << "\"";
            }
            for (const auto& fv : entry.second) {
                oss << ", \"" << fv.first << "\": ";
                if (const auto* iv = std::get_if<int>(&fv.second)) {
                    oss << *iv;
                } else if (const auto* dv = std::get_if<double>(&fv.second)) {
                    oss << QString::number(*dv, 'g', 8).toStdString();
                }
            }
            oss << " }" << (sIdx < sparseStyles.size() ? "," : "") << "\n";
        }
        oss << "  ]\n";
    }

    oss << "}\n";
    return atomicWriteUtf8(filePath, oss.str(), outError);
}

bool JsoncConfigReader::readOverridesPresetJsonc(const QString& filePath,
                                                 Config::BuildConfigOverrides& outOverrides,
                                                 QString& outError) {
    QJsonObject obj;
    if (!loadJsoncObject(filePath, obj, outError)) {
        return false;
    }

    Config::BuildConfigOverrides result;
    for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
        const std::string key = it.key().toStdString();

        if (key == "buildStyles" && it.value().isArray()) {
            const QJsonArray arr = it.value().toArray();
            for (const QJsonValue& entryVal : arr) {
                if (!entryVal.isObject()) continue;
                const QJsonObject stObj = entryVal.toObject();
                const int sid = resolveStyleIdFromJsonObject(stObj);
                if (sid <= 0) continue;

                for (const std::string& field : Config::BuildConfigSchema::editableStyleFieldNames()) {
                    const QString qField = QString::fromStdString(field);
                    if (!stObj.contains(qField)) continue;
                    const QJsonValue fv = stObj.value(qField);
                    if (fv.isDouble()) {
                        result[Config::BuildConfigSchema::makeStyleOverrideKey(sid, field)] = fv.toDouble();
                    }
                }
            }
            continue;
        }

        int parsedSid = 0;
        std::string parsedField;
        if (Config::BuildConfigSchema::parseStyleOverrideKey(key, parsedSid, parsedField) &&
            it.value().isDouble()) {
            result[key] = it.value().toDouble();
            continue;
        }

        const Config::ParameterSpec* spec = Config::BuildConfigSchema::findParameter(key);
        if (!spec || spec->scope != Config::ParamScope::PerPartOverridable) {
            continue;
        }
        Config::ParamValue pv;
        if (jsonValueToParamValue(*spec, it.value(), pv)) {
            result[key] = std::move(pv);
        }
    }

    Config::BuildConfig::sanitizeOverrides(result, nullptr);
    outOverrides = std::move(result);
    return true;
}

} // namespace Infrastructure
} // namespace MarcSLM
