#include "MarcApiService.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>

#include <vtkCellArray.h>
#include <vtkFloatArray.h>
#include <vtkPoints.h>
#include <vtkSTLReader.h>
#include <vtkTriangleFilter.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace MarcSLM {
namespace Infrastructure {

namespace {

#ifdef _WIN32
using PfnGetLastErrorMessage          = const char* (*)(void);
using PfnCreateMarcApi                = MarcHandle (*)(float, float, float);
using PfnDestroyMarcApi               = void (*)(MarcHandle);
using PfnSetConfigJson                = MarcErrorCode (*)(MarcHandle, const char*);
using PfnUpdateModel                  = MarcErrorCode (*)(MarcHandle);
using PfnExportSlmFile                = MarcErrorCode (*)(MarcHandle);
using PfnRegisterProgressCallback     = void (*)(MarcHandle, MarcProgressCallback);
using PfnSetUiAlertsEnabled           = void (*)(int);
using PfnRegisterAlertCallback        = void (*)(MarcAlertCallback);

// V2.0 required & optional exports
using PfnGetApiVersion                = std::uint32_t (*)(void);
using PfnSetPlacementMode             = MarcErrorCode (*)(MarcHandle, MarcPlacementMode);
using PfnSetModelsV2                  = MarcErrorCode (*)(MarcHandle, MarcModelSpecArrayV2);
using PfnSetOutputDirectory           = MarcErrorCode (*)(MarcHandle, const char*);
using PfnGenerateSupportsPreview      = MarcErrorCode (*)(MarcHandle);
using PfnGenerateSupportsForModel     = MarcErrorCode (*)(MarcHandle, std::int32_t);
using PfnGetSupportResults            = MarcSupportResultArray (*)(MarcHandle);
using PfnFreeSupportResults           = MarcErrorCode (*)(MarcSupportResultArray);
using PfnCancelCurrentOperation       = void (*)(MarcHandle);

// V2.2 additive exports
using PfnGetSupportedMeshFormats      = MarcErrorCode (*)(MarcMeshFormatInfoArray*);
using PfnFreeMeshFormatInfoArray      = MarcErrorCode (*)(MarcMeshFormatInfoArray);
using PfnDetectMeshFormat             = MarcErrorCode (*)(const char*, MarcMeshFormat*);
using PfnRegisterIoProgressCallback   = MarcErrorCode (*)(MarcHandle, MarcIOProgressCallback, void*);
using PfnRegisterIoDiagnosticCallback = MarcErrorCode (*)(MarcHandle, MarcIODiagnosticCallback, void*);
using PfnConvertMeshFile              = MarcErrorCode (*)(MarcHandle, const char*, const char*, const MarcConvertOptions*, MarcConvertResult*);
using PfnExportLoadedModel            = MarcErrorCode (*)(MarcHandle, std::int32_t, const char*, const MarcConvertOptions*, MarcConvertResult*);
using PfnFreeConvertResult            = MarcErrorCode (*)(MarcConvertResult*);
using PfnSetModelsV3                  = MarcErrorCode (*)(MarcHandle, MarcModelSpecArrayV3);

struct DllSymbols {
    HMODULE module = nullptr;

    PfnGetLastErrorMessage          getLastErrorMessage = nullptr;
    PfnCreateMarcApi                createMarcApi = nullptr;
    PfnDestroyMarcApi               destroyMarcApi = nullptr;
    PfnSetConfigJson                setConfigJson = nullptr;
    PfnUpdateModel                  updateModel = nullptr;
    PfnExportSlmFile                exportSlmFile = nullptr;
    PfnRegisterProgressCallback     registerProgressCallback = nullptr;
    PfnSetUiAlertsEnabled           setUiAlertsEnabled = nullptr;
    PfnRegisterAlertCallback        registerAlertCallback = nullptr;

    PfnGetApiVersion                getApiVersion = nullptr;
    PfnSetPlacementMode             setPlacementMode = nullptr;
    PfnSetModelsV2                  setModelsV2 = nullptr;
    PfnSetOutputDirectory           setOutputDirectory = nullptr;
    PfnGenerateSupportsPreview      generateSupportsPreview = nullptr;
    PfnGenerateSupportsForModel     generateSupportsForModel = nullptr;
    PfnGetSupportResults            getSupportResults = nullptr;
    PfnFreeSupportResults           freeSupportResults = nullptr;
    PfnCancelCurrentOperation       cancelCurrentOperation = nullptr;

    // V2.2 exports
    PfnGetSupportedMeshFormats      getSupportedMeshFormats = nullptr;
    PfnFreeMeshFormatInfoArray      freeMeshFormatInfoArray = nullptr;
    PfnDetectMeshFormat             detectMeshFormat = nullptr;
    PfnRegisterIoProgressCallback   registerIoProgressCallback = nullptr;
    PfnRegisterIoDiagnosticCallback registerIoDiagnosticCallback = nullptr;
    PfnConvertMeshFile              convertMeshFile = nullptr;
    PfnExportLoadedModel            exportLoadedModel = nullptr;
    PfnFreeConvertResult            freeConvertResult = nullptr;
    PfnSetModelsV3                  setModelsV3 = nullptr;
};

DllSymbols g_symbols;

struct ActiveCallbackContext {
    MarcApiService::ProgressSink progress;
    MarcApiService::LogSink log;
};

std::mutex g_callbackMutex;
std::shared_ptr<ActiveCallbackContext> g_activeCallbacks;

extern "C" void marcProgressTrampoline(const char* message, int percent) {
    std::shared_ptr<ActiveCallbackContext> ctx;
    {
        std::lock_guard<std::mutex> lock(g_callbackMutex);
        ctx = g_activeCallbacks;
    }
    if (ctx && ctx->progress) {
        ctx->progress(message ? QString::fromUtf8(message) : QString(), percent);
    }
}

extern "C" void marcAlertTrampoline(int severity, const char* title, const char* message) {
    std::shared_ptr<ActiveCallbackContext> ctx;
    {
        std::lock_guard<std::mutex> lock(g_callbackMutex);
        ctx = g_activeCallbacks;
    }
    if (ctx && ctx->log) {
        const QString prefix = (severity >= 2) ? QStringLiteral("[DLL Error] ")
                             : (severity == 1) ? QStringLiteral("[DLL Warning] ")
                                               : QStringLiteral("[DLL Info] ");
        const QString t = title ? QString::fromUtf8(title) : QString();
        const QString m = message ? QString::fromUtf8(message) : QString();
        ctx->log(t.isEmpty() ? (prefix + m) : (prefix + t + QStringLiteral(": ") + m));
    }
}

struct IoCallbackBridge {
    MarcApiService::IoProgressSink onProgress;
    MarcApiService::IoDiagnosticSink onDiagnostic;
    MarcApiService::LogSink onLog;
    std::vector<IoDiagnosticEntry>* collectedDiagnostics = nullptr;
};

extern "C" void marcIoProgressTrampoline(MarcIOStage stage,
                                         std::int32_t percent,
                                         std::uint64_t itemsProcessed,
                                         std::uint64_t itemsTotal,
                                         const char* message,
                                         void* userData) {
    auto* bridge = static_cast<IoCallbackBridge*>(userData);
    if (!bridge || !bridge->onProgress) {
        return;
    }
    IoProgressUpdate upd;
    upd.stage = stage;
    upd.stageLabel = QString::fromUtf8(Core::Io::ioStageLabel(stage));
    upd.percent = static_cast<int>(percent);
    upd.itemsProcessed = itemsProcessed;
    upd.itemsTotal = itemsTotal;
    upd.message = message ? QString::fromUtf8(message) : QString();
    bridge->onProgress(upd);
}

extern "C" void marcIoDiagnosticTrampoline(std::int32_t severity,
                                           MarcIODiagnosticCode code,
                                           MarcMeshFormat srcFormat,
                                           MarcMeshFormat dstFormat,
                                           const char* message,
                                           void* userData) {
    auto* bridge = static_cast<IoCallbackBridge*>(userData);
    if (!bridge) {
        return;
    }
    IoDiagnosticEntry entry;
    entry.severity = static_cast<int>(severity);
    entry.code = code;
    entry.srcFormat = srcFormat;
    entry.dstFormat = dstFormat;
    entry.codeName = QString::fromUtf8(Core::Io::diagnosticCodeName(code));
    entry.message = QString::fromStdString(Core::Io::describeDiagnostic(code, message));

    if (bridge->collectedDiagnostics) {
        bridge->collectedDiagnostics->push_back(entry);
    }
    if (bridge->onDiagnostic) {
        bridge->onDiagnostic(entry);
    }
    if (bridge->onLog) {
        const QString tag = (severity >= 2) ? QStringLiteral("[I/O Error]")
                          : (severity == 1) ? QStringLiteral("[I/O Warning]")
                                            : QStringLiteral("[I/O Info]");
        bridge->onLog(QString("-%1 (%2): %3").arg(tag, entry.codeName, entry.message));
    }
}
#endif

QString safeFromFixedUtf8(const char* buf, std::size_t maxLen) {
    if (!buf || maxLen == 0) {
        return {};
    }
    const std::size_t len = ::strnlen(buf, maxLen);
    return QString::fromUtf8(buf, static_cast<qsizetype>(len));
}

void copyUtf8Truncated(char* dest, std::size_t destCap, const QString& src) {
    if (!dest || destCap == 0) {
        return;
    }
    const QByteArray utf8 = src.toUtf8();
    const std::size_t n = std::min<std::size_t>(static_cast<std::size_t>(utf8.size()), destCap - 1);
    std::memcpy(dest, utf8.constData(), n);
    dest[n] = '\0';
}

struct ScopedCallbacks {
    ScopedCallbacks(MarcApiService::ProgressSink prog, MarcApiService::LogSink log) {
#ifdef _WIN32
        auto ctx = std::make_shared<ActiveCallbackContext>();
        ctx->progress = std::move(prog);
        ctx->log = std::move(log);
        std::lock_guard<std::mutex> lock(g_callbackMutex);
        g_activeCallbacks = std::move(ctx);
#else
        (void)prog;
        (void)log;
#endif
    }
    ~ScopedCallbacks() {
#ifdef _WIN32
        std::lock_guard<std::mutex> lock(g_callbackMutex);
        g_activeCallbacks.reset();
#endif
    }
};

std::vector<MarcModelSpecV2> buildV2ModelSpecs(const MarcJobRequest& request) {
    std::vector<MarcModelSpecV2> specs(request.models.size());
    for (std::size_t i = 0; i < request.models.size(); ++i) {
        const auto& m = request.models[i];
        MarcModelSpecV2& s = specs[i];
        std::memset(&s, 0, sizeof(MarcModelSpecV2));
        s.struct_size = static_cast<std::uint32_t>(sizeof(MarcModelSpecV2));
        s.model_id    = m.partId;
        copyUtf8Truncated(s.path, sizeof(s.path), m.effectiveStlPath);
        copyUtf8Truncated(s.buildconfig, sizeof(s.buildconfig), m.buildConfigPath);
        copyUtf8Truncated(s.stylesconfig, sizeof(s.stylesconfig), m.stylesConfigPath);
        s.xpos  = m.explicitPlacement.xpos;
        s.ypos  = m.explicitPlacement.ypos;
        s.zpos  = m.explicitPlacement.zpos;
        s.roll  = m.explicitPlacement.rollRad;
        s.pitch = m.explicitPlacement.pitchRad;
        s.yaw   = m.explicitPlacement.yawRad;
        s.scale = m.explicitPlacement.scale;
        s.flags = (request.placementMode == MARC_PLACEMENT_GUI_EXPLICIT_XYZ)
                      ? (MARC_MODEL_FLAG_EXPLICIT_XYZ | MARC_MODEL_FLAG_OVERRIDE_ANCHORS)
                      : MARC_MODEL_FLAG_NONE;
        if (m.generateSupports) {
            s.flags |= MARC_MODEL_FLAG_GENERATE_SUPPORT;
        }
        if (m.hasPerPartConfig) {
            s.flags |= MARC_MODEL_FLAG_HAS_PER_PART_CONFIG;
        }
    }
    return specs;
}

std::vector<Core::Io::ModelSpecV3Input> toV3Inputs(const std::vector<MarcJobModelSpec>& models) {
    std::vector<Core::Io::ModelSpecV3Input> inputs;
    inputs.reserve(models.size());
    for (const auto& m : models) {
        Core::Io::ModelSpecV3Input in;
        in.modelId           = m.partId;
        in.pathUtf8          = QDir::toNativeSeparators(m.effectiveStlPath).toUtf8().toStdString();
        in.buildConfigUtf8   = m.buildConfigPath.isEmpty()
                                   ? std::string()
                                   : QDir::toNativeSeparators(m.buildConfigPath).toUtf8().toStdString();
        in.xpos              = m.explicitPlacement.xpos;
        in.ypos              = m.explicitPlacement.ypos;
        in.zpos              = m.explicitPlacement.zpos;
        in.rollRad           = m.explicitPlacement.rollRad;
        in.pitchRad          = m.explicitPlacement.pitchRad;
        in.yawRad            = m.explicitPlacement.yawRad;
        in.scale             = m.explicitPlacement.scale;
        in.generateSupports  = m.generateSupports;
        in.hasPerPartConfig  = m.hasPerPartConfig;
        in.inputFormat       = m.inputFormat;
        in.povAxisMode       = m.povAxisMode;
        in.unitScaleOverride = m.unitScaleOverride;
        inputs.push_back(std::move(in));
    }
    return inputs;
}

#ifdef _WIN32
void populateConvertOutcome(const MarcConvertResult& raw,
                            MarcErrorCode callErr,
                            bool cancelFlag,
                            const QString& dllLastErr,
                            MeshConvertOutcome& out) {
    const MarcErrorCode effectiveStatus = (callErr != MARC_S_OK) ? callErr : raw.status;
    out.status            = effectiveStatus;
    out.resolvedSrcFormat = raw.resolved_src_format;
    out.resolvedDstFormat = raw.resolved_dst_format;
    out.elapsedMs         = raw.elapsed_ms;
    out.vertexCount       = raw.vertex_count;
    out.triangleCount     = raw.triangle_count;
    out.objectCount       = raw.object_count;
    out.outputBytes       = raw.output_bytes;
    out.warningCount      = raw.warning_count;
    for (int k = 0; k < 3; ++k) {
        out.bboxMin[k] = raw.bbox_min[k];
        out.bboxMax[k] = raw.bbox_max[k];
    }
    out.inputUnit         = safeFromFixedUtf8(raw.input_unit, sizeof(raw.input_unit));
    out.outputUnit        = safeFromFixedUtf8(raw.output_unit, sizeof(raw.output_unit));
    out.resolvedOutputPath = raw.resolved_output_path ? QString::fromUtf8(raw.resolved_output_path) : QString();
    out.summaryMessage     = raw.summary_message ? QString::fromUtf8(raw.summary_message) : QString();

    if (effectiveStatus == static_cast<MarcErrorCode>(MARC_E_CANCELLED) || cancelFlag) {
        out.cancelled = true;
        out.succeeded = false;
        out.errorMessage = QStringLiteral("Operation cancelled by user.");
        return;
    }

    if (effectiveStatus == MARC_S_OK) {
        out.succeeded = true;
        out.cancelled = false;
        if (out.summaryMessage.isEmpty()) {
            out.summaryMessage = QString("Converted %1 -> %2 (%3 triangles).")
                                     .arg(QString::fromUtf8(Core::Io::formatShortName(out.resolvedSrcFormat)))
                                     .arg(QString::fromUtf8(Core::Io::formatShortName(out.resolvedDstFormat)))
                                     .arg(out.triangleCount);
        }
    } else {
        out.succeeded = false;
        const QByteArray detailUtf8 = (!out.summaryMessage.isEmpty() ? out.summaryMessage : dllLastErr).toUtf8();
        out.errorMessage = QString::fromStdString(
            Core::Io::describeErrorCode(effectiveStatus, detailUtf8.constData()));
    }
}
#endif

} // namespace

// ============================================================================
// MeshFormatCatalog helpers
// ============================================================================

QString MeshFormatCatalog::openDialogFilter(bool v22MultiFormatEnabled) const {
    if (!v22MultiFormatEnabled) {
        return QString::fromStdString(Core::Io::stlOnlyOpenFilter());
    }
    if (!combinedOpenFilter.isEmpty()) {
        if (combinedOpenFilter.contains(QStringLiteral("All Files"), Qt::CaseInsensitive)) {
            return combinedOpenFilter;
        }
        return combinedOpenFilter + QStringLiteral(";;All Files (*)");
    }
    return QString::fromStdString(Core::Io::defaultCombinedOpenFilter());
}

QStringList MeshFormatCatalog::acceptedExtensions(bool v22MultiFormatEnabled) const {
    if (!v22MultiFormatEnabled) {
        return {QStringLiteral("stl")};
    }
    QStringList exts;
    for (const auto& f : formats) {
        if ((f.capabilities & MARC_FMT_CAP_IMPORT) != 0u) {
            for (const QString& e : f.extensions) {
                const QString clean = e.trimmed().toLower();
                if (!clean.isEmpty() && !exts.contains(clean)) {
                    exts.push_back(clean);
                }
            }
        }
    }
    if (exts.isEmpty()) {
        exts = {QStringLiteral("stl"), QStringLiteral("obj"), QStringLiteral("amf"),
                QStringLiteral("amf.xml"), QStringLiteral("3mf"), QStringLiteral("pov"),
                QStringLiteral("inc")};
    }
    return exts;
}

const MeshFormatInfoDto* MeshFormatCatalog::findFormat(MarcMeshFormat fmt) const {
    for (const auto& f : formats) {
        if (f.format == fmt) {
            return &f;
        }
    }
    return nullptr;
}

bool MeshFormatCatalog::hasCapability(MarcMeshFormat fmt, MarcMeshFormatCaps cap) const {
    const MeshFormatInfoDto* info = findFormat(fmt);
    return info && ((info->capabilities & static_cast<std::uint32_t>(cap)) != 0u);
}

// ============================================================================
// MarcApiService implementation
// ============================================================================

MarcApiService::MarcApiService()
    : m_formatCatalog(buildStaticFallbackCatalog())
{
}

MeshFormatCatalog MarcApiService::buildStaticFallbackCatalog() {
    MeshFormatCatalog cat;
    cat.fromDll = false;
    cat.combinedOpenFilter = QString::fromStdString(Core::Io::defaultCombinedOpenFilter());
    const auto defaults = Core::Io::defaultMeshFormatDescriptors();
    cat.formats.reserve(defaults.size());
    for (const auto& d : defaults) {
        MeshFormatInfoDto dto;
        dto.format = d.format;
        dto.capabilities = d.capabilities;
        dto.name = QString::fromStdString(d.name);
        dto.primaryExtension = QString::fromStdString(d.primaryExtension);
        for (const auto& ext : d.extensions) {
            dto.extensions.push_back(QString::fromStdString(ext));
        }
        dto.dialogFilter = QString::fromStdString(d.dialogFilter);
        cat.formats.push_back(std::move(dto));
    }
    return cat;
}

MarcApiCapabilities MarcApiService::ensureLoaded() {
    std::lock_guard<std::mutex> lock(m_loadMutex);
    if (m_caps.dllLoaded) {
        return m_caps;
    }

#ifdef _WIN32
    QStringList candidates;
    if (QCoreApplication::instance()) {
        const QString appDir = QCoreApplication::applicationDirPath();
        candidates << QDir(appDir).filePath("libmarcapi.dll")
                   << QDir(appDir).filePath("bin/libmarcapi.dll")
                   << QDir(appDir).filePath("../libmarcapi.dll");
    }
    candidates << QDir::current().filePath("libmarcapi.dll")
               << QStringLiteral("libmarcapi.dll")
               << QStringLiteral("marcapi.dll");

    HMODULE mod = nullptr;
    QString loadedFrom;
    for (const QString& candidate : candidates) {
        const QString native = QDir::toNativeSeparators(candidate);
        mod = LoadLibraryW(reinterpret_cast<LPCWSTR>(native.utf16()));
        if (mod) {
            wchar_t resolvedPath[MAX_PATH] = {0};
            if (GetModuleFileNameW(mod, resolvedPath, MAX_PATH) > 0) {
                loadedFrom = QString::fromWCharArray(resolvedPath);
            } else {
                loadedFrom = native;
            }
            break;
        }
    }

    if (!mod) {
        m_caps = MarcApiCapabilities{};
        m_caps.loadError = QStringLiteral(
            "Unable to load libmarcapi.dll (ABI v2.0+ required). Ensure libmarcapi.dll "
            "and matching MinGW UCRT64 runtime DLLs reside next to MarcSLM.exe.");
        return m_caps;
    }

    auto resolve = [mod](const char* name) -> FARPROC {
        return GetProcAddress(mod, name);
    };

    DllSymbols syms{};
    syms.module                   = mod;
    syms.createMarcApi            = reinterpret_cast<PfnCreateMarcApi>(resolve("create_marc_api"));
    syms.destroyMarcApi           = reinterpret_cast<PfnDestroyMarcApi>(resolve("destroy_marc_api"));
    syms.setConfigJson            = reinterpret_cast<PfnSetConfigJson>(resolve("set_config_json"));
    syms.updateModel              = reinterpret_cast<PfnUpdateModel>(resolve("update_model"));
    syms.exportSlmFile            = reinterpret_cast<PfnExportSlmFile>(resolve("export_slm_file"));

    syms.getApiVersion            = reinterpret_cast<PfnGetApiVersion>(resolve("get_api_version"));
    syms.setPlacementMode         = reinterpret_cast<PfnSetPlacementMode>(resolve("set_placement_mode"));
    syms.setModelsV2              = reinterpret_cast<PfnSetModelsV2>(resolve("set_models_v2"));
    syms.generateSupportsPreview  = reinterpret_cast<PfnGenerateSupportsPreview>(resolve("generate_supports_preview"));
    syms.getSupportResults        = reinterpret_cast<PfnGetSupportResults>(resolve("get_support_results"));
    syms.freeSupportResults       = reinterpret_cast<PfnFreeSupportResults>(resolve("free_support_results"));

    // Strictly enforce ABI v2.0 minimum — never fall back to V1
    QStringList missing;
    if (!syms.createMarcApi)           missing << QStringLiteral("create_marc_api");
    if (!syms.destroyMarcApi)          missing << QStringLiteral("destroy_marc_api");
    if (!syms.setConfigJson)           missing << QStringLiteral("set_config_json");
    if (!syms.updateModel)             missing << QStringLiteral("update_model");
    if (!syms.exportSlmFile)           missing << QStringLiteral("export_slm_file");
    if (!syms.getApiVersion)           missing << QStringLiteral("get_api_version");
    if (!syms.setPlacementMode)        missing << QStringLiteral("set_placement_mode");
    if (!syms.setModelsV2)             missing << QStringLiteral("set_models_v2");
    if (!syms.generateSupportsPreview) missing << QStringLiteral("generate_supports_preview");
    if (!syms.getSupportResults)       missing << QStringLiteral("get_support_results");
    if (!syms.freeSupportResults)      missing << QStringLiteral("free_support_results");

    if (!missing.isEmpty()) {
        FreeLibrary(mod);
        g_symbols = DllSymbols{};
        m_caps = MarcApiCapabilities{};
        m_caps.dllPath = loadedFrom;
        m_caps.loadError = QString(
            "Loaded DLL '%1' is NOT ABI v2.0+ (missing required V2 exports: %2). "
            "Copy the rebuilt libmarcapi.dll from D:\\Slicer-Library to D:\\SLM-Slicer\\libmarcapi.dll "
            "and D:\\SLM-Slicer\\MarcSLM\\libmarcapi.dll.")
            .arg(loadedFrom, missing.join(", "));
        return m_caps;
    }

    const std::uint32_t ver = syms.getApiVersion();
    if (!Core::Io::isAbiAtLeast(ver, 2u, 0u)) {
        const std::uint32_t major = (ver >> 16) & 0xFFFFu;
        FreeLibrary(mod);
        g_symbols = DllSymbols{};
        m_caps = MarcApiCapabilities{};
        m_caps.dllPath = loadedFrom;
        m_caps.abiVersion = ver;
        m_caps.loadError = QString("Loaded DLL '%1' reports ABI v%2.%3, but v2.0+ is required.")
                               .arg(loadedFrom)
                               .arg(major)
                               .arg(ver & 0xFFFFu);
        return m_caps;
    }

    // Optional V2.0 / diagnostic exports
    syms.getLastErrorMessage      = reinterpret_cast<PfnGetLastErrorMessage>(resolve("get_last_error_message"));
    syms.registerProgressCallback = reinterpret_cast<PfnRegisterProgressCallback>(resolve("register_progress_callback"));
    syms.setUiAlertsEnabled       = reinterpret_cast<PfnSetUiAlertsEnabled>(resolve("set_ui_alerts_enabled"));
    syms.registerAlertCallback    = reinterpret_cast<PfnRegisterAlertCallback>(resolve("register_alert_callback"));
    syms.setOutputDirectory       = reinterpret_cast<PfnSetOutputDirectory>(resolve("set_output_directory"));
    syms.generateSupportsForModel = reinterpret_cast<PfnGenerateSupportsForModel>(resolve("generate_supports_for_model"));
    syms.cancelCurrentOperation   = reinterpret_cast<PfnCancelCurrentOperation>(resolve("cancel_current_operation"));

    // Optional V2.2 additive exports (strictly version-gated on >= 2.2)
    if (Core::Io::isAbiAtLeast(ver, 2u, 2u)) {
        syms.getSupportedMeshFormats      = reinterpret_cast<PfnGetSupportedMeshFormats>(resolve("get_supported_mesh_formats"));
        syms.freeMeshFormatInfoArray      = reinterpret_cast<PfnFreeMeshFormatInfoArray>(resolve("free_mesh_format_info_array"));
        syms.detectMeshFormat             = reinterpret_cast<PfnDetectMeshFormat>(resolve("detect_mesh_format"));
        syms.registerIoProgressCallback   = reinterpret_cast<PfnRegisterIoProgressCallback>(resolve("register_io_progress_callback"));
        syms.registerIoDiagnosticCallback = reinterpret_cast<PfnRegisterIoDiagnosticCallback>(resolve("register_io_diagnostic_callback"));
        syms.convertMeshFile              = reinterpret_cast<PfnConvertMeshFile>(resolve("convert_mesh_file"));
        syms.exportLoadedModel            = reinterpret_cast<PfnExportLoadedModel>(resolve("export_loaded_model"));
        syms.freeConvertResult            = reinterpret_cast<PfnFreeConvertResult>(resolve("free_convert_result"));
        syms.setModelsV3                  = reinterpret_cast<PfnSetModelsV3>(resolve("set_models_v3"));
    }

    g_symbols = syms;

    if (g_symbols.setUiAlertsEnabled) {
        g_symbols.setUiAlertsEnabled(0);
    }
    if (g_symbols.registerAlertCallback) {
        g_symbols.registerAlertCallback(&marcAlertTrampoline);
    }

    m_caps.dllLoaded                = true;
    m_caps.dllPath                  = loadedFrom;
    m_caps.abiVersion               = ver;
    m_caps.hasOutputDirectory       = (g_symbols.setOutputDirectory != nullptr);
    m_caps.hasSingleModelPreview    = (g_symbols.generateSupportsForModel != nullptr);
    m_caps.hasCancellation          = (g_symbols.cancelCurrentOperation != nullptr);
    m_caps.hasProgressCallback      = (g_symbols.registerProgressCallback != nullptr);
    m_caps.hasLastErrorMessage      = (g_symbols.getLastErrorMessage != nullptr);

    m_caps.hasSetModelsV3           = (g_symbols.setModelsV3 != nullptr);
    m_caps.hasFormatCatalog         = (g_symbols.getSupportedMeshFormats != nullptr &&
                                       g_symbols.freeMeshFormatInfoArray != nullptr);
    m_caps.hasDetectMeshFormat      = (g_symbols.detectMeshFormat != nullptr);
    m_caps.hasConvertMeshFile       = (g_symbols.convertMeshFile != nullptr &&
                                       g_symbols.freeConvertResult != nullptr);
    m_caps.hasExportLoadedModel     = (g_symbols.exportLoadedModel != nullptr &&
                                       g_symbols.freeConvertResult != nullptr &&
                                       g_symbols.setModelsV3 != nullptr);
    m_caps.hasStructuredIoCallbacks = (g_symbols.registerIoProgressCallback != nullptr &&
                                       g_symbols.registerIoDiagnosticCallback != nullptr);
    m_caps.hasV2_2Api               = (m_caps.hasSetModelsV3 &&
                                       m_caps.hasFormatCatalog &&
                                       m_caps.hasDetectMeshFormat &&
                                       m_caps.hasConvertMeshFile &&
                                       m_caps.hasExportLoadedModel);

    // Query and cache supported mesh formats once (releasing DLL memory immediately via free_mesh_format_info_array)
    m_formatCatalog = buildStaticFallbackCatalog();
    if (m_caps.hasFormatCatalog) {
        MarcMeshFormatInfoArray rawArr{};
        const MarcErrorCode fmtErr = g_symbols.getSupportedMeshFormats(&rawArr);
        struct FormatArrayGuard {
            MarcMeshFormatInfoArray& arr;
            ~FormatArrayGuard() {
                if (arr.formats || arr.combined_open_filter) {
                    g_symbols.freeMeshFormatInfoArray(arr);
                    arr.formats = nullptr;
                    arr.count = 0;
                    arr.combined_open_filter = nullptr;
                }
            }
        } guard{rawArr};

        if (fmtErr == MARC_S_OK && rawArr.formats && rawArr.count > 0) {
            MeshFormatCatalog dllCat;
            dllCat.fromDll = true;
            dllCat.combinedOpenFilter = rawArr.combined_open_filter
                                            ? QString::fromUtf8(rawArr.combined_open_filter)
                                            : QString::fromStdString(Core::Io::defaultCombinedOpenFilter());
            dllCat.formats.reserve(rawArr.count);
            for (std::size_t i = 0; i < rawArr.count; ++i) {
                const MarcMeshFormatInfo& fi = rawArr.formats[i];
                MeshFormatInfoDto dto;
                dto.format = fi.format;
                dto.capabilities = fi.capabilities;
                dto.name = fi.name ? QString::fromUtf8(fi.name)
                                   : QString::fromUtf8(Core::Io::formatShortName(fi.format));
                dto.primaryExtension = fi.primary_extension
                                           ? QString::fromUtf8(fi.primary_extension)
                                           : QString::fromUtf8(Core::Io::formatPrimaryExtension(fi.format));
                for (const std::string& ext : Core::Io::parseExtensionsCsv(fi.extensions_csv)) {
                    dto.extensions.push_back(QString::fromStdString(ext));
                }
                if (dto.extensions.isEmpty() && !dto.primaryExtension.isEmpty()) {
                    QString e = dto.primaryExtension.toLower();
                    if (e.startsWith(QLatin1Char('.'))) e.remove(0, 1);
                    if (!e.isEmpty()) dto.extensions.push_back(e);
                }
                dto.dialogFilter = fi.dialog_filter ? QString::fromUtf8(fi.dialog_filter) : QString();
                dllCat.formats.push_back(std::move(dto));
            }
            m_formatCatalog = std::move(dllCat);
        }
    }
    m_catalogInitialized = true;
#else
    m_caps.loadError = QStringLiteral("Dynamic DLL loading is only implemented on Windows.");
#endif

    return m_caps;
}

MarcApiCapabilities MarcApiService::capabilities() const {
    std::lock_guard<std::mutex> lock(m_loadMutex);
    return m_caps;
}

MeshFormatCatalog MarcApiService::meshFormatCatalog() {
    ensureLoaded();
    std::lock_guard<std::mutex> lock(m_loadMutex);
    return m_formatCatalog;
}

bool MarcApiService::detectMeshFormat(const QString& filePath,
                                      MarcMeshFormat& outFormat,
                                      QString& outError) {
    outFormat = MARC_MESH_FORMAT_AUTO;
    outError.clear();

    const QFileInfo fi(filePath);
    if (!fi.exists() || !fi.isFile()) {
        outError = QString("File does not exist: %1").arg(filePath);
        return false;
    }

    const MarcApiCapabilities caps = ensureLoaded();
#ifdef _WIN32
    if (caps.dllLoaded && caps.hasDetectMeshFormat) {
        std::lock_guard<std::mutex> execLock(m_execMutex);
        const QByteArray utf8 = QDir::toNativeSeparators(fi.absoluteFilePath()).toUtf8();
        MarcMeshFormat detected = MARC_MESH_FORMAT_AUTO;
        const MarcErrorCode err = g_symbols.detectMeshFormat(utf8.constData(), &detected);
        if (err == MARC_S_OK && detected != MARC_MESH_FORMAT_AUTO) {
            outFormat = detected;
            return true;
        }
        const QByteArray lastErr = queryDllLastError().toUtf8();
        outError = QString::fromStdString(Core::Io::describeErrorCode(err, lastErr.constData()));
        return false;
    }
#endif

    outFormat = Core::Io::inferFormatFromPath(fi.absoluteFilePath().toUtf8().toStdString());
    if (outFormat == MARC_MESH_FORMAT_AUTO) {
        outError = QString("Unrecognized 3D mesh extension: '%1'").arg(fi.fileName());
        return false;
    }
    return true;
}

QString MarcApiService::queryDllLastError() const {
#ifdef _WIN32
    if (g_symbols.getLastErrorMessage) {
        const char* msg = g_symbols.getLastErrorMessage();
        if (msg && msg[0] != '\0') {
            return QString::fromUtf8(msg);
        }
    }
#endif
    return {};
}

void MarcApiService::cancelActiveOperation() {
    m_cancelRequested.store(true);
#ifdef _WIN32
    std::lock_guard<std::mutex> hLock(m_handleMutex);
    if (m_activeHandle && g_symbols.cancelCurrentOperation) {
        g_symbols.cancelCurrentOperation(m_activeHandle);
    }
#endif
}

bool MarcApiService::loadSupportPolyDataFromStl(const QString& stlPath,
                                                vtkSmartPointer<vtkPolyData>& outMesh,
                                                Scene::Aabb3& outBounds,
                                                QString& outError) {
    const QFileInfo fi(stlPath);
    if (!fi.exists() || !fi.isFile() || fi.size() == 0) {
        outError = QString("Mesh STL file not found or empty: %1").arg(stlPath);
        return false;
    }

    auto reader = vtkSmartPointer<vtkSTLReader>::New();
    reader->SetFileName(fi.absoluteFilePath().toUtf8().constData());
    reader->Update();

    vtkPolyData* raw = reader->GetOutput();
    if (!raw || raw->GetNumberOfPoints() == 0 || raw->GetNumberOfCells() == 0) {
        outError = QString("STL file contains 0 triangles: %1").arg(fi.fileName());
        return false;
    }

    auto triFilter = vtkSmartPointer<vtkTriangleFilter>::New();
    triFilter->SetInputData(raw);
    triFilter->Update();

    auto copy = vtkSmartPointer<vtkPolyData>::New();
    copy->DeepCopy(triFilter->GetOutput());

    double b[6] = {0, 0, 0, 0, 0, 0};
    copy->GetBounds(b);
    outBounds = Scene::Aabb3{b[0], b[1], b[2], b[3], b[4], b[5]};
    outMesh = copy;
    return true;
}

vtkSmartPointer<vtkPolyData> MarcApiService::buildPolyDataFromBuffers(const float* vertices,
                                                                      std::uint32_t vertexCount,
                                                                      const std::uint32_t* indices,
                                                                      std::uint32_t triangleCount,
                                                                      Scene::Aabb3& outBounds) {
    if (!vertices || vertexCount == 0 || !indices || triangleCount == 0) {
        return nullptr;
    }

    auto floatCoords = vtkSmartPointer<vtkFloatArray>::New();
    floatCoords->SetNumberOfComponents(3);
    floatCoords->SetNumberOfTuples(static_cast<vtkIdType>(vertexCount));
    std::memcpy(floatCoords->GetVoidPointer(0),
                vertices,
                static_cast<std::size_t>(vertexCount) * 3u * sizeof(float));

    auto points = vtkSmartPointer<vtkPoints>::New();
    points->SetDataTypeToFloat();
    points->SetData(floatCoords);

    auto polys = vtkSmartPointer<vtkCellArray>::New();
    polys->AllocateEstimate(static_cast<vtkIdType>(triangleCount), 3);
    for (std::uint32_t t = 0; t < triangleCount; ++t) {
        const std::uint32_t i0 = indices[t * 3u + 0u];
        const std::uint32_t i1 = indices[t * 3u + 1u];
        const std::uint32_t i2 = indices[t * 3u + 2u];
        if (i0 < vertexCount && i1 < vertexCount && i2 < vertexCount) {
            vtkIdType cell[3] = {
                static_cast<vtkIdType>(i0),
                static_cast<vtkIdType>(i1),
                static_cast<vtkIdType>(i2)
            };
            polys->InsertNextCell(3, cell);
        }
    }

    auto poly = vtkSmartPointer<vtkPolyData>::New();
    poly->SetPoints(points);
    poly->SetPolys(polys);

    double b[6] = {0, 0, 0, 0, 0, 0};
    poly->GetBounds(b);
    outBounds = Scene::Aabb3{b[0], b[1], b[2], b[3], b[4], b[5]};
    return poly;
}

void MarcApiService::collectSupportResults(MarcHandle handle,
                                           const MarcJobRequest& request,
                                           MarcJobOutcome& outcome) {
#ifdef _WIN32
    MarcSupportResultArray resArray = g_symbols.getSupportResults(handle);
    struct ResultGuard {
        MarcSupportResultArray& a;
        ~ResultGuard() {
            if (a.results) {
                g_symbols.freeSupportResults(a);
                a.results = nullptr;
                a.count = 0;
            }
        }
    } resGuard{resArray};

    if (!resArray.results || resArray.count == 0) {
        return;
    }

    for (std::size_t i = 0; i < resArray.count; ++i) {
        const MarcSupportResult& r = resArray.results[i];
        MarcSupportMeshOutput out;
        out.partId = r.model_id;
        out.coordinateFrame = r.coordinate_frame;
        out.overhangAreaMm2 = r.overhang_area_mm2;
        out.supportVolumeMm3 = r.support_volume_mm3;
        out.supportStlPath = safeFromFixedUtf8(r.support_stl_path, sizeof(r.support_stl_path));
        out.elevatedPartStlPath = safeFromFixedUtf8(r.elevated_part_stl_path, sizeof(r.elevated_part_stl_path));

        for (const auto& m : request.models) {
            if (m.partId == r.model_id) {
                out.transformEpoch = m.transformEpoch;
                break;
            }
        }

        if (r.status != MARC_S_OK) {
            out.succeeded = false;
            const QString dllMsg = safeFromFixedUtf8(r.error_message, sizeof(r.error_message));
            out.errorMessage = !dllMsg.isEmpty()
                                   ? dllMsg
                                   : QString("DLL status 0x%1").arg(static_cast<unsigned int>(r.status), 8, 16, QChar('0'));
            outcome.supportOutputs.push_back(std::move(out));
            continue;
        }

        // Phase B zero-disk-I/O buffer takes precedence over Phase A STL path
        if (r.vertices && r.vertex_count > 0 && r.indices && r.triangle_count > 0) {
            out.supportMesh = buildPolyDataFromBuffers(
                r.vertices, r.vertex_count, r.indices, r.triangle_count, out.supportBounds);
        } else if (!out.supportStlPath.isEmpty()) {
            QString stlErr;
            loadSupportPolyDataFromStl(out.supportStlPath, out.supportMesh, out.supportBounds, stlErr);
            if (!out.supportMesh) {
                out.errorMessage = stlErr;
            }
        }

        if (out.supportMesh && out.supportMesh->GetNumberOfPolys() > 0) {
            out.succeeded = true;
            out.triangleCount = static_cast<std::uint64_t>(out.supportMesh->GetNumberOfPolys());
            if (!out.elevatedPartStlPath.isEmpty() && QFileInfo::exists(out.elevatedPartStlPath)) {
                vtkSmartPointer<vtkPolyData> elevMesh;
                QString elevErr;
                out.hasElevatedPartBounds = loadSupportPolyDataFromStl(
                    out.elevatedPartStlPath, elevMesh, out.elevatedPartBounds, elevErr);
            }
        } else {
            out.succeeded = false;
            if (out.errorMessage.isEmpty()) {
                out.errorMessage = QStringLiteral("No support geometry required or generated.");
            }
        }
        outcome.supportOutputs.push_back(std::move(out));
    }
#else
    (void)handle;
    (void)request;
    (void)outcome;
#endif
}

MarcJobOutcome MarcApiService::runSliceJob(const MarcJobRequest& request,
                                           const ProgressSink& onProgress,
                                           const LogSink& onLog) {
    std::lock_guard<std::mutex> execLock(m_execMutex);
    m_cancelRequested.store(false);

    MarcJobOutcome outcome;
    auto emitLog = [&](const QString& line) {
        outcome.logs.push_back(line);
        if (onLog) {
            onLog(line);
        }
    };

    const MarcApiCapabilities caps = ensureLoaded();
    if (!caps.dllLoaded) {
        outcome.errorMessage = caps.loadError;
        emitLog(QString("-DLL Requirement Error: %1").arg(caps.loadError));
        return outcome;
    }

    if (request.models.empty()) {
        outcome.errorMessage = QStringLiteral("No visible models to slice.");
        emitLog(QStringLiteral("-No visible models to slice."));
        return outcome;
    }

#ifdef _WIN32
    ScopedCallbacks scopedCallbacks(onProgress, emitLog);

    MarcHandle handle = g_symbols.createMarcApi(request.bedWidthMm, request.bedDepthMm, request.spacingMm);
    if (!handle) {
        outcome.errorMessage = QStringLiteral("create_marc_api returned NULL handle.");
        emitLog(QStringLiteral("-Failed to create MARC API handle."));
        return outcome;
    }

    struct HandleGuard {
        MarcApiService* self;
        MarcHandle h;
        ~HandleGuard() {
            {
                std::lock_guard<std::mutex> lk(self->m_handleMutex);
                if (self->m_activeHandle == h) {
                    self->m_activeHandle = nullptr;
                }
            }
            g_symbols.destroyMarcApi(h);
        }
    };

    {
        std::lock_guard<std::mutex> lk(m_handleMutex);
        m_activeHandle = handle;
    }
    HandleGuard guard{this, handle};

    IoCallbackBridge ioBridge{};
    ioBridge.onLog = emitLog;
    if (caps.hasStructuredIoCallbacks) {
        g_symbols.registerIoDiagnosticCallback(handle, &marcIoDiagnosticTrampoline, &ioBridge);
    }

    if (g_symbols.registerProgressCallback) {
        g_symbols.registerProgressCallback(handle, &marcProgressTrampoline);
    }
    if (!request.outputDirectory.isEmpty() && g_symbols.setOutputDirectory) {
        const QByteArray outDirUtf8 = QDir::toNativeSeparators(request.outputDirectory).toUtf8();
        g_symbols.setOutputDirectory(handle, outDirUtf8.constData());
    }

    MarcErrorCode err = g_symbols.setPlacementMode(handle, request.placementMode);
    if (err != MARC_S_OK) {
        outcome.errorMessage = QString("set_placement_mode failed: %1").arg(queryDllLastError());
        emitLog(QString("-%1").arg(outcome.errorMessage));
        return outcome;
    }

    if (caps.hasSetModelsV3) {
        Core::Io::ModelSpecV3Batch v3Batch;
        v3Batch.populate(toV3Inputs(request.models), request.placementMode);
        err = g_symbols.setModelsV3(handle, v3Batch.asArray());
        if (err != MARC_S_OK) {
            const QByteArray lastErr = queryDllLastError().toUtf8();
            outcome.errorMessage = QString("set_models_v3 failed: %1")
                                       .arg(QString::fromStdString(Core::Io::describeErrorCode(err, lastErr.constData())));
            emitLog(QString("-Models loading failed: %1").arg(outcome.errorMessage));
            return outcome;
        }
        emitLog(QStringLiteral("-Models loading succeeded (ABI v2.2 set_models_v3)."));
    } else {
        for (const auto& m : request.models) {
            if (m.inputFormat != MARC_MESH_FORMAT_AUTO && m.inputFormat != MARC_MESH_FORMAT_STL) {
                outcome.errorMessage = QString("Model '%1' (%2) requires libmarcapi.dll ABI v2.2+.")
                                           .arg(m.partName,
                                                QString::fromUtf8(Core::Io::formatShortName(m.inputFormat)));
                emitLog(QString("-%1").arg(outcome.errorMessage));
                return outcome;
            }
        }
        const std::vector<MarcModelSpecV2> specs = buildV2ModelSpecs(request);
        MarcModelSpecArrayV2 arr{specs.data(), specs.size()};
        err = g_symbols.setModelsV2(handle, arr);
        if (err != MARC_S_OK) {
            outcome.errorMessage = QString("set_models_v2 failed: %1").arg(queryDllLastError());
            emitLog(QString("-Models loading failed: %1").arg(outcome.errorMessage));
            return outcome;
        }
        emitLog(QStringLiteral("-Models loading succeeded (ABI v2.0 fallback)."));
    }

    const QString cfgPath = !request.configJsonPath.isEmpty() ? request.configJsonPath : request.stylesJsonPath;
    if (!cfgPath.isEmpty()) {
        const QByteArray cfgUtf8 = QDir::toNativeSeparators(cfgPath).toUtf8();
        err = g_symbols.setConfigJson(handle, cfgUtf8.constData());
        if (err != MARC_S_OK) {
            outcome.errorMessage = QString("set_config_json failed: %1").arg(queryDllLastError());
            emitLog(QString("-Config JSON loading failed: %1").arg(outcome.errorMessage));
            return outcome;
        }
        emitLog(QStringLiteral("-Config JSON loading succeeded."));
    }

    if (m_cancelRequested.load()) {
        outcome.cancelled = true;
        return outcome;
    }

    err = g_symbols.updateModel(handle);
    if (err == static_cast<MarcErrorCode>(MARC_E_CANCELLED) || m_cancelRequested.load()) {
        outcome.cancelled = true;
        return outcome;
    }
    if (err != MARC_S_OK) {
        const QByteArray lastErr = queryDllLastError().toUtf8();
        outcome.errorMessage = QString("update_model failed: %1")
                                   .arg(QString::fromStdString(Core::Io::describeErrorCode(err, lastErr.constData())));
        emitLog(QString("-Model updating failed: %1").arg(outcome.errorMessage));
        return outcome;
    }
    emitLog(QStringLiteral("-Model updating succeeded."));

    err = g_symbols.exportSlmFile(handle);
    if (err == static_cast<MarcErrorCode>(MARC_E_CANCELLED) || m_cancelRequested.load()) {
        outcome.cancelled = true;
        return outcome;
    }
    if (err != MARC_S_OK) {
        const QByteArray lastErr = queryDllLastError().toUtf8();
        outcome.errorMessage = QString("export_slm_file failed: %1")
                                   .arg(QString::fromStdString(Core::Io::describeErrorCode(err, lastErr.constData())));
        emitLog(QString("-Model slicing failed: %1").arg(outcome.errorMessage));
        return outcome;
    }

    emitLog(caps.hasSetModelsV3
                ? QStringLiteral("-Model sliced and exported successfully (ABI v2.2).")
                : QStringLiteral("-Model sliced and exported successfully (ABI v2.0)."));
    collectSupportResults(handle, request, outcome);
    outcome.succeeded = true;
#endif
    return outcome;
}

MarcJobOutcome MarcApiService::runSupportPreviewJob(const MarcJobRequest& request,
                                                    const ProgressSink& onProgress,
                                                    const LogSink& onLog) {
    std::lock_guard<std::mutex> execLock(m_execMutex);
    m_cancelRequested.store(false);

    MarcJobOutcome outcome;
    auto emitLog = [&](const QString& line) {
        outcome.logs.push_back(line);
        if (onLog) {
            onLog(line);
        }
    };

    const MarcApiCapabilities caps = ensureLoaded();
    if (!caps.dllLoaded) {
        outcome.errorMessage = caps.loadError;
        emitLog(QString("-DLL Requirement Error: %1").arg(caps.loadError));
        return outcome;
    }

    if (request.models.empty()) {
        outcome.errorMessage = QStringLiteral("No visible models available for support preview.");
        return outcome;
    }

#ifdef _WIN32
    ScopedCallbacks scopedCallbacks(onProgress, emitLog);

    MarcHandle handle = g_symbols.createMarcApi(request.bedWidthMm, request.bedDepthMm, request.spacingMm);
    if (!handle) {
        outcome.errorMessage = QStringLiteral("create_marc_api returned NULL handle.");
        return outcome;
    }

    struct HandleGuard {
        MarcApiService* self;
        MarcHandle h;
        ~HandleGuard() {
            {
                std::lock_guard<std::mutex> lk(self->m_handleMutex);
                if (self->m_activeHandle == h) {
                    self->m_activeHandle = nullptr;
                }
            }
            g_symbols.destroyMarcApi(h);
        }
    };

    {
        std::lock_guard<std::mutex> lk(m_handleMutex);
        m_activeHandle = handle;
    }
    HandleGuard guard{this, handle};

    IoCallbackBridge ioBridge{};
    ioBridge.onLog = emitLog;
    if (caps.hasStructuredIoCallbacks) {
        g_symbols.registerIoDiagnosticCallback(handle, &marcIoDiagnosticTrampoline, &ioBridge);
    }

    if (g_symbols.registerProgressCallback) {
        g_symbols.registerProgressCallback(handle, &marcProgressTrampoline);
    }
    if (!request.outputDirectory.isEmpty() && g_symbols.setOutputDirectory) {
        const QByteArray outUtf8 = QDir::toNativeSeparators(request.outputDirectory).toUtf8();
        g_symbols.setOutputDirectory(handle, outUtf8.constData());
    }

    MarcErrorCode err = g_symbols.setPlacementMode(handle, request.placementMode);
    if (err != MARC_S_OK) {
        outcome.errorMessage = QString("set_placement_mode failed: %1").arg(queryDllLastError());
        return outcome;
    }

    if (caps.hasSetModelsV3) {
        Core::Io::ModelSpecV3Batch v3Batch;
        v3Batch.populate(toV3Inputs(request.models), request.placementMode);
        err = g_symbols.setModelsV3(handle, v3Batch.asArray());
        if (err != MARC_S_OK) {
            const QByteArray lastErr = queryDllLastError().toUtf8();
            outcome.errorMessage = QString("set_models_v3 failed: %1")
                                       .arg(QString::fromStdString(Core::Io::describeErrorCode(err, lastErr.constData())));
            return outcome;
        }
    } else {
        const std::vector<MarcModelSpecV2> specs = buildV2ModelSpecs(request);
        MarcModelSpecArrayV2 arr{specs.data(), specs.size()};
        err = g_symbols.setModelsV2(handle, arr);
        if (err != MARC_S_OK) {
            outcome.errorMessage = QString("set_models_v2 failed: %1").arg(queryDllLastError());
            return outcome;
        }
    }

    const QString cfgPath = !request.configJsonPath.isEmpty() ? request.configJsonPath : request.stylesJsonPath;
    if (!cfgPath.isEmpty()) {
        const QByteArray cfgUtf8 = QDir::toNativeSeparators(cfgPath).toUtf8();
        err = g_symbols.setConfigJson(handle, cfgUtf8.constData());
        if (err != MARC_S_OK) {
            outcome.errorMessage = QString("set_config_json failed: %1").arg(queryDllLastError());
            return outcome;
        }
    }

    err = g_symbols.updateModel(handle);
    if (err == static_cast<MarcErrorCode>(MARC_E_CANCELLED) || m_cancelRequested.load()) {
        outcome.cancelled = true;
        return outcome;
    }
    if (err != MARC_S_OK) {
        const QByteArray lastErr = queryDllLastError().toUtf8();
        outcome.errorMessage = QString("update_model failed: %1")
                                   .arg(QString::fromStdString(Core::Io::describeErrorCode(err, lastErr.constData())));
        return outcome;
    }

    if (request.targetPartId > 0 && caps.hasSingleModelPreview) {
        err = g_symbols.generateSupportsForModel(handle, request.targetPartId);
    } else {
        err = g_symbols.generateSupportsPreview(handle);
    }

    if (err == static_cast<MarcErrorCode>(MARC_E_CANCELLED) || m_cancelRequested.load()) {
        outcome.cancelled = true;
        return outcome;
    }
    if (err != MARC_S_OK) {
        const QByteArray lastErr = queryDllLastError().toUtf8();
        outcome.errorMessage = QString("generate_supports_preview failed: %1")
                                   .arg(QString::fromStdString(Core::Io::describeErrorCode(err, lastErr.constData())));
        return outcome;
    }

    collectSupportResults(handle, request, outcome);
    outcome.succeeded = !outcome.supportOutputs.empty();
    if (!outcome.succeeded && outcome.errorMessage.isEmpty()) {
        outcome.errorMessage = QStringLiteral("DLL returned 0 support results.");
    }
#endif
    return outcome;
}

MeshConvertOutcome MarcApiService::runConvertFileJob(const MeshConvertRequest& request,
                                                     const IoProgressSink& onProgress,
                                                     const IoDiagnosticSink& onDiagnostic) {
    std::lock_guard<std::mutex> execLock(m_execMutex);
    m_cancelRequested.store(false);

    MeshConvertOutcome outcome;
    const MarcApiCapabilities caps = ensureLoaded();
    if (!caps.dllLoaded) {
        outcome.errorMessage = caps.loadError;
        return outcome;
    }
    if (!caps.hasConvertMeshFile) {
        outcome.status = static_cast<MarcErrorCode>(MARC_E_NOTIMPL);
        outcome.errorMessage = QStringLiteral(
            "Mesh conversion requires libmarcapi.dll ABI v2.2+ (convert_mesh_file is not exported by the loaded DLL).");
        return outcome;
    }
    if (request.inputPath.trimmed().isEmpty() || request.outputPath.trimmed().isEmpty()) {
        outcome.status = static_cast<MarcErrorCode>(MARC_E_INVALID);
        outcome.errorMessage = QStringLiteral("Both source and destination file paths are required.");
        return outcome;
    }

#ifdef _WIN32
    MarcHandle handle = g_symbols.createMarcApi(200.0f, 200.0f, 5.0f);
    if (!handle) {
        outcome.errorMessage = QStringLiteral("create_marc_api returned NULL handle.");
        return outcome;
    }

    struct HandleGuard {
        MarcApiService* self;
        MarcHandle h;
        ~HandleGuard() {
            {
                std::lock_guard<std::mutex> lk(self->m_handleMutex);
                if (self->m_activeHandle == h) {
                    self->m_activeHandle = nullptr;
                }
            }
            g_symbols.destroyMarcApi(h);
        }
    };

    {
        std::lock_guard<std::mutex> lk(m_handleMutex);
        m_activeHandle = handle;
    }
    HandleGuard guard{this, handle};

    IoCallbackBridge bridge{};
    bridge.onProgress = onProgress;
    bridge.onDiagnostic = onDiagnostic;
    bridge.collectedDiagnostics = &outcome.diagnostics;

    MarcConvertOptions opts{};
    opts.struct_size         = static_cast<std::uint32_t>(sizeof(MarcConvertOptions));
    opts.src_format          = request.srcFormat;
    opts.dst_format          = request.dstFormat;
    opts.flags               = request.flags;
    opts.pov_axis_mode       = request.povAxisMode;
    opts.unit_scale_override = request.unitScaleOverride;
    opts.progress_cb         = &marcIoProgressTrampoline;
    opts.diagnostic_cb       = &marcIoDiagnosticTrampoline;
    opts.user_data           = &bridge;

    MarcConvertResult rawRes{};
    rawRes.struct_size = static_cast<std::uint32_t>(sizeof(MarcConvertResult));
    struct ConvertResultGuard {
        MarcConvertResult& r;
        ~ConvertResultGuard() {
            g_symbols.freeConvertResult(&r);
        }
    } resGuard{rawRes};

    const QByteArray inUtf8  = QDir::toNativeSeparators(request.inputPath).toUtf8();
    const QByteArray outUtf8 = QDir::toNativeSeparators(request.outputPath).toUtf8();

    const MarcErrorCode err = g_symbols.convertMeshFile(
        handle,
        inUtf8.constData(),
        outUtf8.constData(),
        &opts,
        &rawRes);

    populateConvertOutcome(rawRes, err, m_cancelRequested.load(), queryDllLastError(), outcome);
#endif
    return outcome;
}

MeshConvertOutcome MarcApiService::runExportLoadedModelJob(const LoadedModelExportRequest& request,
                                                           const IoProgressSink& onProgress,
                                                           const IoDiagnosticSink& onDiagnostic) {
    std::lock_guard<std::mutex> execLock(m_execMutex);
    m_cancelRequested.store(false);

    MeshConvertOutcome outcome;
    const MarcApiCapabilities caps = ensureLoaded();
    if (!caps.dllLoaded) {
        outcome.errorMessage = caps.loadError;
        return outcome;
    }
    if (!caps.hasExportLoadedModel) {
        outcome.status = static_cast<MarcErrorCode>(MARC_E_NOTIMPL);
        outcome.errorMessage = QStringLiteral(
            "Loaded-model export requires libmarcapi.dll ABI v2.2+ (export_loaded_model is not exported by the loaded DLL).");
        return outcome;
    }
    if (request.outputPath.trimmed().isEmpty()) {
        outcome.status = static_cast<MarcErrorCode>(MARC_E_INVALID);
        outcome.errorMessage = QStringLiteral("Destination export path is required.");
        return outcome;
    }

#ifdef _WIN32
    MarcHandle handle = g_symbols.createMarcApi(request.bedWidthMm, request.bedDepthMm, request.spacingMm);
    if (!handle) {
        outcome.errorMessage = QStringLiteral("create_marc_api returned NULL handle.");
        return outcome;
    }

    struct HandleGuard {
        MarcApiService* self;
        MarcHandle h;
        ~HandleGuard() {
            {
                std::lock_guard<std::mutex> lk(self->m_handleMutex);
                if (self->m_activeHandle == h) {
                    self->m_activeHandle = nullptr;
                }
            }
            g_symbols.destroyMarcApi(h);
        }
    };

    {
        std::lock_guard<std::mutex> lk(m_handleMutex);
        m_activeHandle = handle;
    }
    HandleGuard guard{this, handle};

    IoCallbackBridge bridge{};
    bridge.onProgress = onProgress;
    bridge.onDiagnostic = onDiagnostic;
    bridge.collectedDiagnostics = &outcome.diagnostics;
    if (caps.hasStructuredIoCallbacks) {
        g_symbols.registerIoProgressCallback(handle, &marcIoProgressTrampoline, &bridge);
        g_symbols.registerIoDiagnosticCallback(handle, &marcIoDiagnosticTrampoline, &bridge);
    }

    MarcErrorCode err = g_symbols.setPlacementMode(handle, request.placementMode);
    if (err != MARC_S_OK) {
        outcome.status = err;
        const QByteArray lastErr = queryDllLastError().toUtf8();
        outcome.errorMessage = QString("set_placement_mode failed: %1")
                                   .arg(QString::fromStdString(Core::Io::describeErrorCode(err, lastErr.constData())));
        return outcome;
    }

    Core::Io::ModelSpecV3Batch v3Batch;
    v3Batch.populate(toV3Inputs({request.model}), request.placementMode);
    err = g_symbols.setModelsV3(handle, v3Batch.asArray());
    if (err != MARC_S_OK) {
        outcome.status = err;
        const QByteArray lastErr = queryDllLastError().toUtf8();
        outcome.errorMessage = QString("set_models_v3 failed: %1")
                                   .arg(QString::fromStdString(Core::Io::describeErrorCode(err, lastErr.constData())));
        return outcome;
    }

    const QString cfgPath = !request.globalConfigJsonPath.isEmpty()
                                ? request.globalConfigJsonPath
                                : request.model.buildConfigPath;
    if (!cfgPath.isEmpty()) {
        const QByteArray cfgUtf8 = QDir::toNativeSeparators(cfgPath).toUtf8();
        g_symbols.setConfigJson(handle, cfgUtf8.constData());
    }

    err = g_symbols.updateModel(handle);
    if (err == static_cast<MarcErrorCode>(MARC_E_CANCELLED) || m_cancelRequested.load()) {
        outcome.cancelled = true;
        outcome.status = static_cast<MarcErrorCode>(MARC_E_CANCELLED);
        outcome.errorMessage = QStringLiteral("Operation cancelled by user.");
        return outcome;
    }
    if (err != MARC_S_OK) {
        outcome.status = err;
        const QByteArray lastErr = queryDllLastError().toUtf8();
        outcome.errorMessage = QString("update_model failed: %1")
                                   .arg(QString::fromStdString(Core::Io::describeErrorCode(err, lastErr.constData())));
        return outcome;
    }

    MarcConvertOptions opts{};
    opts.struct_size         = static_cast<std::uint32_t>(sizeof(MarcConvertOptions));
    opts.src_format          = request.model.inputFormat;
    opts.dst_format          = request.dstFormat;
    opts.flags               = request.flags;
    opts.pov_axis_mode       = request.povAxisMode;
    opts.unit_scale_override = request.unitScaleOverride;
    opts.progress_cb         = &marcIoProgressTrampoline;
    opts.diagnostic_cb       = &marcIoDiagnosticTrampoline;
    opts.user_data           = &bridge;

    MarcConvertResult rawRes{};
    rawRes.struct_size = static_cast<std::uint32_t>(sizeof(MarcConvertResult));
    struct ConvertResultGuard {
        MarcConvertResult& r;
        ~ConvertResultGuard() {
            g_symbols.freeConvertResult(&r);
        }
    } resGuard{rawRes};

    const QByteArray outUtf8 = QDir::toNativeSeparators(request.outputPath).toUtf8();
    err = g_symbols.exportLoadedModel(
        handle,
        request.model.partId,
        outUtf8.constData(),
        &opts,
        &rawRes);

    populateConvertOutcome(rawRes, err, m_cancelRequested.load(), queryDllLastError(), outcome);
#endif
    return outcome;
}

} // namespace Infrastructure
} // namespace MarcSLM
