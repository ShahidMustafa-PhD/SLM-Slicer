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
using PfnGetLastErrorMessage      = const char* (*)(void);
using PfnCreateMarcApi            = MarcHandle (*)(float, float, float);
using PfnDestroyMarcApi           = void (*)(MarcHandle);
using PfnSetModels                = MarcErrorCode (*)(MarcHandle, GuiDataArray);
using PfnSetConfigJson            = MarcErrorCode (*)(MarcHandle, const char*);
using PfnUpdateModel              = MarcErrorCode (*)(MarcHandle);
using PfnExportSlmFile            = MarcErrorCode (*)(MarcHandle);
using PfnRegisterProgressCallback = void (*)(MarcHandle, MarcProgressCallback);
using PfnGetModels                = GuiDataArray (*)(MarcHandle);
using PfnFreeModelArray           = MarcErrorCode (*)(GuiDataArray);
using PfnSetUiAlertsEnabled       = void (*)(int);
using PfnRegisterAlertCallback    = void (*)(MarcAlertCallback);

// V2 optional exports
using PfnGetApiVersion            = std::uint32_t (*)(void);
using PfnSetPlacementMode         = MarcErrorCode (*)(MarcHandle, MarcPlacementMode);
using PfnSetModelsV2              = MarcErrorCode (*)(MarcHandle, MarcModelSpecArrayV2);
using PfnSetOutputDirectory       = MarcErrorCode (*)(MarcHandle, const char*);
using PfnGenerateSupportsPreview  = MarcErrorCode (*)(MarcHandle);
using PfnGenerateSupportsForModel = MarcErrorCode (*)(MarcHandle, std::int32_t);
using PfnGetSupportResults        = MarcSupportResultArray (*)(MarcHandle);
using PfnFreeSupportResults       = MarcErrorCode (*)(MarcSupportResultArray);
using PfnCancelCurrentOperation   = void (*)(MarcHandle);

struct DllSymbols {
    HMODULE module = nullptr;

    PfnGetLastErrorMessage      getLastErrorMessage = nullptr;
    PfnCreateMarcApi            createMarcApi = nullptr;
    PfnDestroyMarcApi           destroyMarcApi = nullptr;
    PfnSetModels                setModels = nullptr;
    PfnSetConfigJson            setConfigJson = nullptr;
    PfnUpdateModel              updateModel = nullptr;
    PfnExportSlmFile            exportSlmFile = nullptr;
    PfnRegisterProgressCallback registerProgressCallback = nullptr;
    PfnGetModels                getModels = nullptr;
    PfnFreeModelArray           freeModelArray = nullptr;
    PfnSetUiAlertsEnabled       setUiAlertsEnabled = nullptr;
    PfnRegisterAlertCallback    registerAlertCallback = nullptr;

    PfnGetApiVersion            getApiVersion = nullptr;
    PfnSetPlacementMode         setPlacementMode = nullptr;
    PfnSetModelsV2              setModelsV2 = nullptr;
    PfnSetOutputDirectory       setOutputDirectory = nullptr;
    PfnGenerateSupportsPreview  generateSupportsPreview = nullptr;
    PfnGenerateSupportsForModel generateSupportsForModel = nullptr;
    PfnGetSupportResults        getSupportResults = nullptr;
    PfnFreeSupportResults       freeSupportResults = nullptr;
    PfnCancelCurrentOperation   cancelCurrentOperation = nullptr;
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

struct ScopedTlsCallbacks {
    ScopedTlsCallbacks(MarcApiService::ProgressSink prog, MarcApiService::LogSink log) {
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
    ~ScopedTlsCallbacks() {
#ifdef _WIN32
        std::lock_guard<std::mutex> lock(g_callbackMutex);
        g_activeCallbacks.reset();
#endif
    }
};

} // namespace

MarcApiService::MarcApiService() = default;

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
        m_caps.loadError = QStringLiteral("Unable to load libmarcapi.dll. Ensure libmarcapi.dll and matching MinGW UCRT64 runtime DLLs reside next to MarcSLM.exe.");
        return m_caps;
    }

    auto resolve = [mod](const char* name) -> FARPROC {
        return GetProcAddress(mod, name);
    };

    g_symbols.module                   = mod;
    g_symbols.createMarcApi            = reinterpret_cast<PfnCreateMarcApi>(resolve("create_marc_api"));
    g_symbols.destroyMarcApi           = reinterpret_cast<PfnDestroyMarcApi>(resolve("destroy_marc_api"));
    g_symbols.setModels                = reinterpret_cast<PfnSetModels>(resolve("set_models"));
    g_symbols.setConfigJson            = reinterpret_cast<PfnSetConfigJson>(resolve("set_config_json"));
    g_symbols.updateModel              = reinterpret_cast<PfnUpdateModel>(resolve("update_model"));
    g_symbols.exportSlmFile            = reinterpret_cast<PfnExportSlmFile>(resolve("export_slm_file"));

    if (!g_symbols.createMarcApi || !g_symbols.destroyMarcApi || !g_symbols.setModels ||
        !g_symbols.setConfigJson || !g_symbols.updateModel || !g_symbols.exportSlmFile) {
        FreeLibrary(mod);
        g_symbols = DllSymbols{};
        m_caps = MarcApiCapabilities{};
        m_caps.loadError = QStringLiteral("libmarcapi.dll is missing required core V1 exports.");
        return m_caps;
    }

    g_symbols.getLastErrorMessage      = reinterpret_cast<PfnGetLastErrorMessage>(resolve("get_last_error_message"));
    g_symbols.registerProgressCallback = reinterpret_cast<PfnRegisterProgressCallback>(resolve("register_progress_callback"));
    g_symbols.getModels                = reinterpret_cast<PfnGetModels>(resolve("get_models"));
    g_symbols.freeModelArray           = reinterpret_cast<PfnFreeModelArray>(resolve("free_model_array"));
    g_symbols.setUiAlertsEnabled       = reinterpret_cast<PfnSetUiAlertsEnabled>(resolve("set_ui_alerts_enabled"));
    g_symbols.registerAlertCallback    = reinterpret_cast<PfnRegisterAlertCallback>(resolve("register_alert_callback"));

    // Probe V2 additive exports safely (returns nullptr on older DLL without error)
    g_symbols.getApiVersion            = reinterpret_cast<PfnGetApiVersion>(resolve("get_api_version"));
    g_symbols.setPlacementMode         = reinterpret_cast<PfnSetPlacementMode>(resolve("set_placement_mode"));
    g_symbols.setModelsV2              = reinterpret_cast<PfnSetModelsV2>(resolve("set_models_v2"));
    g_symbols.setOutputDirectory       = reinterpret_cast<PfnSetOutputDirectory>(resolve("set_output_directory"));
    g_symbols.generateSupportsPreview  = reinterpret_cast<PfnGenerateSupportsPreview>(resolve("generate_supports_preview"));
    g_symbols.generateSupportsForModel = reinterpret_cast<PfnGenerateSupportsForModel>(resolve("generate_supports_for_model"));
    g_symbols.getSupportResults        = reinterpret_cast<PfnGetSupportResults>(resolve("get_support_results"));
    g_symbols.freeSupportResults       = reinterpret_cast<PfnFreeSupportResults>(resolve("free_support_results"));
    g_symbols.cancelCurrentOperation   = reinterpret_cast<PfnCancelCurrentOperation>(resolve("cancel_current_operation"));

    // Suppress blocking native MessageBoxes inside background worker threads
    if (g_symbols.setUiAlertsEnabled) {
        g_symbols.setUiAlertsEnabled(0);
    }
    if (g_symbols.registerAlertCallback) {
        g_symbols.registerAlertCallback(&marcAlertTrampoline);
    }

    m_caps.dllLoaded             = true;
    m_caps.dllPath               = loadedFrom;
    m_caps.abiVersion            = g_symbols.getApiVersion ? g_symbols.getApiVersion() : 0x00010000u;
    m_caps.hasV2Models           = (g_symbols.setModelsV2 != nullptr);
    m_caps.hasExplicitPlacement  = (g_symbols.setPlacementMode != nullptr);
    m_caps.hasOutputDirectory    = (g_symbols.setOutputDirectory != nullptr);
    m_caps.hasSupportPreview     = (g_symbols.generateSupportsPreview != nullptr &&
                                    g_symbols.getSupportResults != nullptr &&
                                    g_symbols.freeSupportResults != nullptr);
    m_caps.hasSingleModelPreview = (m_caps.hasSupportPreview && g_symbols.generateSupportsForModel != nullptr);
    m_caps.hasCancellation       = (g_symbols.cancelCurrentOperation != nullptr);
    m_caps.hasProgressCallback   = (g_symbols.registerProgressCallback != nullptr);
    m_caps.hasLastErrorMessage   = (g_symbols.getLastErrorMessage != nullptr);
#else
    m_caps.loadError = QStringLiteral("Dynamic DLL loading is only implemented on Windows.");
#endif

    return m_caps;
}

MarcApiCapabilities MarcApiService::capabilities() const {
    std::lock_guard<std::mutex> lock(m_loadMutex);
    return m_caps;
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
        outError = QString("Support STL file not found or empty: %1").arg(stlPath);
        return false;
    }

    auto reader = vtkSmartPointer<vtkSTLReader>::New();
    reader->SetFileName(fi.absoluteFilePath().toUtf8().constData());
    reader->Update();

    vtkPolyData* raw = reader->GetOutput();
    if (!raw || raw->GetNumberOfPoints() == 0 || raw->GetNumberOfCells() == 0) {
        outError = QString("Support STL contains 0 triangles: %1").arg(fi.fileName());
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

QString MarcApiService::discoverExportedSupportStl(const MarcJobModelSpec& model,
                                                   const QString& supportType,
                                                   const QString& preferredOutputDir,
                                                   QString* outElevatedPartStl) {
    QStringList dirs;
    if (!preferredOutputDir.isEmpty()) {
        dirs << preferredOutputDir;
    }
    if (QCoreApplication::instance()) {
        const QString appDir = QCoreApplication::applicationDirPath();
        dirs << QDir(appDir).filePath("OutPut")
             << QDir(appDir).filePath("../OutPut");
    }
    dirs << QDir::current().filePath("OutPut")
         << QDir::current().filePath("MarcSLM/OutPut");

    const QFileInfo effInfo(model.effectiveStlPath);
    if (effInfo.exists()) {
        dirs << effInfo.dir().filePath("OutPut");
    }

    QStringList stems;
    if (! effInfo.completeBaseName().isEmpty()) {
        stems << effInfo.completeBaseName();
    }
    if (!model.originalStem.isEmpty() && !stems.contains(model.originalStem)) {
        stems << model.originalStem;
    }
    if (!model.partName.isEmpty() && !stems.contains(model.partName)) {
        stems << model.partName;
    }

    const QString cleanType = supportType.trimmed().isEmpty() ? QStringLiteral("tree") : supportType.trimmed();

    for (const QString& dirPath : dirs) {
        const QDir dir(dirPath);
        if (!dir.exists()) {
            continue;
        }
        for (const QString& stem : stems) {
            const QStringList fileCandidates = {
                dir.filePath(QString("%1_Supports_%2.stl").arg(stem, cleanType)),
                dir.filePath(QString("%1_Supports.stl").arg(stem)),
                dir.filePath(QString("%1_Supports_tree.stl").arg(stem)),
                dir.filePath(QString("%1_Supports_pillar.stl").arg(stem)),
                dir.filePath(QString("%1_Supports_block.stl").arg(stem)),
                dir.filePath(QString("%1_Supports_contour.stl").arg(stem)),
                dir.filePath(QString("%1_Supports_gusset.stl").arg(stem))
            };
            for (const QString& cand : fileCandidates) {
                if (QFileInfo::exists(cand)) {
                    if (outElevatedPartStl) {
                        const QString elev = dir.filePath(QString("%1_Part_Elevated.stl").arg(stem));
                        *outElevatedPartStl = QFileInfo::exists(elev) ? elev : QString();
                    }
                    return cand;
                }
            }
        }
    }
    return {};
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
        emitLog(QString("-DLL Load Failed: %1").arg(caps.loadError));
        return outcome;
    }

    if (request.models.empty()) {
        outcome.errorMessage = QStringLiteral("No visible models to slice.");
        emitLog(QStringLiteral("-No visible models to slice."));
        return outcome;
    }

#ifdef _WIN32
    ScopedTlsCallbacks scopedCallbacks(onProgress, emitLog);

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

    if (g_symbols.registerProgressCallback) {
        g_symbols.registerProgressCallback(handle, &marcProgressTrampoline);
    }

    if (!request.outputDirectory.isEmpty() && g_symbols.setOutputDirectory) {
        const QByteArray outDirUtf8 = QDir::toNativeSeparators(request.outputDirectory).toUtf8();
        g_symbols.setOutputDirectory(handle, outDirUtf8.constData());
    }

    if (g_symbols.setPlacementMode) {
        const MarcErrorCode pmErr = g_symbols.setPlacementMode(handle, request.placementMode);
        if (pmErr != MARC_S_OK) {
            emitLog(QString("-Warning: set_placement_mode returned 0x%1 (%2)")
                        .arg(static_cast<unsigned int>(pmErr), 8, 16, QChar('0'))
                        .arg(queryDllLastError()));
        } else {
            emitLog(request.placementMode == MARC_PLACEMENT_GUI_EXPLICIT_XYZ
                        ? QStringLiteral("-Placement mode: GUI Explicit XYZ (authoritative coordinates)")
                        : QStringLiteral("-Placement mode: DLL Auto-Arrange"));
        }
    } else {
        outcome.usedV1Fallback = true;
        emitLog(QStringLiteral("-Note: Loaded libmarcapi.dll is ABI v1 (set_placement_mode not exported yet; DLL will use v1 placement until rebuilt)."));
    }

    // Send models using V2 struct if supported, otherwise V1 GuiDataArray
    MarcErrorCode err = MARC_S_OK;
    if (g_symbols.setModelsV2) {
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
        }
        MarcModelSpecArrayV2 arr{specs.data(), specs.size()};
        err = g_symbols.setModelsV2(handle, arr);
    } else {
        outcome.usedV1Fallback = true;
        std::vector<GuiData> v1Models(request.models.size());
        for (std::size_t i = 0; i < request.models.size(); ++i) {
            const auto& m = request.models[i];
            GuiData& d = v1Models[i];
            std::memset(&d, 0, sizeof(GuiData));
            copyUtf8Truncated(d.path, sizeof(d.path), m.effectiveStlPath);
            copyUtf8Truncated(d.buildconfig, sizeof(d.buildconfig), m.buildConfigPath);
            copyUtf8Truncated(d.stylesconfig, sizeof(d.stylesconfig), m.stylesConfigPath);
            d.number = m.partId;
            // In V1, pass explicit world AABB center/minZ if explicit mode, or v1 origin params:
            // Note: V1 DLL currently only consumes roll/pitch/yaw until D:\Slicer-Library is rebuilt.
            d.xpos  = m.explicitPlacement.xpos;
            d.ypos  = m.explicitPlacement.ypos;
            d.zpos  = m.explicitPlacement.zpos;
            d.roll  = m.explicitPlacement.rollRad;
            d.pitch = m.explicitPlacement.pitchRad;
            d.yaw   = m.explicitPlacement.yawRad;
        }
        GuiDataArray arr{v1Models.data(), v1Models.size()};
        err = g_symbols.setModels(handle, arr);
    }

    if (err != MARC_S_OK) {
        outcome.errorMessage = QString("set_models failed: %1").arg(queryDllLastError());
        emitLog(QString("-Models loading failed: %1").arg(outcome.errorMessage));
        return outcome;
    }
    emitLog(QStringLiteral("-Models loading succeeded."));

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
        emitLog(QStringLiteral("-Slicing cancelled before model update."));
        return outcome;
    }

    err = g_symbols.updateModel(handle);
    if (err == MARC_E_CANCELLED || m_cancelRequested.load()) {
        outcome.cancelled = true;
        emitLog(QStringLiteral("-Slicing cancelled during model update."));
        return outcome;
    }
    if (err != MARC_S_OK) {
        outcome.errorMessage = QString("update_model failed: %1").arg(queryDllLastError());
        emitLog(QString("-Model updating failed: %1").arg(outcome.errorMessage));
        return outcome;
    }
    emitLog(QStringLiteral("-Model updating succeeded."));

    err = g_symbols.exportSlmFile(handle);
    if (err == MARC_E_CANCELLED || m_cancelRequested.load()) {
        outcome.cancelled = true;
        emitLog(QStringLiteral("-Slicing cancelled during export."));
        return outcome;
    }
    if (err != MARC_S_OK) {
        outcome.errorMessage = QString("export_slm_file failed: %1").arg(queryDllLastError());
        emitLog(QString("-Model slicing failed: %1").arg(outcome.errorMessage));
        return outcome;
    }

    emitLog(QStringLiteral("-Model sliced and exported successfully."));

    // Automatically harvest any 3D support meshes generated during the slice!
    if (request.configSummary.supportMaterialEnabled && request.configSummary.support3dMeshEnabled) {
        const QString supType = QString::fromStdString(request.configSummary.supportType);
        for (const auto& m : request.models) {
            QString elevStl;
            const QString supStl = discoverExportedSupportStl(m, supType, request.outputDirectory, &elevStl);
            if (!supStl.isEmpty()) {
                MarcSupportMeshOutput supOut;
                supOut.partId = m.partId;
                supOut.transformEpoch = m.transformEpoch;
                supOut.fromV1Fallback = outcome.usedV1Fallback;
                supOut.coordinateFrame = MARC_COORD_BUILD_PLATE_WORLD;
                supOut.supportStlPath = supStl;
                supOut.elevatedPartStlPath = elevStl;

                QString loadErr;
                if (loadSupportPolyDataFromStl(supStl, supOut.supportMesh, supOut.supportBounds, loadErr)) {
                    supOut.succeeded = true;
                    supOut.triangleCount = static_cast<std::uint64_t>(supOut.supportMesh->GetNumberOfPolys());
                    if (!elevStl.isEmpty()) {
                        vtkSmartPointer<vtkPolyData> elevMesh;
                        QString elevErr;
                        supOut.hasElevatedPartBounds = loadSupportPolyDataFromStl(
                            elevStl, elevMesh, supOut.elevatedPartBounds, elevErr);
                    }
                    outcome.supportOutputs.push_back(std::move(supOut));
                }
            }
        }
    }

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
        emitLog(QString("-DLL Load Failed: %1").arg(caps.loadError));
        return outcome;
    }

    if (request.models.empty()) {
        outcome.errorMessage = QStringLiteral("No visible models available for support preview.");
        return outcome;
    }

#ifdef _WIN32
    // =========================================================================
    // PATH A: Native V2 Support-Only Preview Entry Point
    // =========================================================================
    if (caps.hasSupportPreview) {
        ScopedTlsCallbacks scopedCallbacks(onProgress, emitLog);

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

        if (g_symbols.registerProgressCallback) {
            g_symbols.registerProgressCallback(handle, &marcProgressTrampoline);
        }
        if (!request.outputDirectory.isEmpty() && g_symbols.setOutputDirectory) {
            const QByteArray outUtf8 = QDir::toNativeSeparators(request.outputDirectory).toUtf8();
            g_symbols.setOutputDirectory(handle, outUtf8.constData());
        }
        if (g_symbols.setPlacementMode) {
            g_symbols.setPlacementMode(handle, request.placementMode);
        }

        MarcErrorCode err = MARC_S_OK;
        if (g_symbols.setModelsV2) {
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
                s.flags = MARC_MODEL_FLAG_EXPLICIT_XYZ |
                          MARC_MODEL_FLAG_OVERRIDE_ANCHORS |
                          MARC_MODEL_FLAG_GENERATE_SUPPORT;
            }
            MarcModelSpecArrayV2 arr{specs.data(), specs.size()};
            err = g_symbols.setModelsV2(handle, arr);
        } else {
            std::vector<GuiData> v1Models(request.models.size());
            for (std::size_t i = 0; i < request.models.size(); ++i) {
                const auto& m = request.models[i];
                GuiData& d = v1Models[i];
                std::memset(&d, 0, sizeof(GuiData));
                copyUtf8Truncated(d.path, sizeof(d.path), m.effectiveStlPath);
                copyUtf8Truncated(d.buildconfig, sizeof(d.buildconfig), m.buildConfigPath);
                copyUtf8Truncated(d.stylesconfig, sizeof(d.stylesconfig), m.stylesConfigPath);
                d.number = m.partId;
                d.xpos  = m.explicitPlacement.xpos;
                d.ypos  = m.explicitPlacement.ypos;
                d.zpos  = m.explicitPlacement.zpos;
                d.roll  = m.explicitPlacement.rollRad;
                d.pitch = m.explicitPlacement.pitchRad;
                d.yaw   = m.explicitPlacement.yawRad;
            }
            GuiDataArray arr{v1Models.data(), v1Models.size()};
            err = g_symbols.setModels(handle, arr);
        }

        if (err != MARC_S_OK) {
            outcome.errorMessage = QString("set_models failed: %1").arg(queryDllLastError());
            return outcome;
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
        if (err == MARC_E_CANCELLED || m_cancelRequested.load()) {
            outcome.cancelled = true;
            return outcome;
        }
        if (err != MARC_S_OK) {
            outcome.errorMessage = QString("update_model failed: %1").arg(queryDllLastError());
            return outcome;
        }

        if (request.targetPartId > 0 && caps.hasSingleModelPreview) {
            err = g_symbols.generateSupportsForModel(handle, request.targetPartId);
        } else {
            err = g_symbols.generateSupportsPreview(handle);
        }

        if (err == MARC_E_CANCELLED || m_cancelRequested.load()) {
            outcome.cancelled = true;
            return outcome;
        }
        if (err != MARC_S_OK) {
            outcome.errorMessage = QString("generate_supports_preview failed: %1").arg(queryDllLastError());
            return outcome;
        }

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

        if (resArray.results && resArray.count > 0) {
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
        }

        outcome.succeeded = true;
        return outcome;
    }

    // =========================================================================
    // PATH B: Compatibility Fallback for Older V1 DLL (pre-rebuild)
    // =========================================================================
    outcome.usedV1Fallback = true;
    const QString supType = QString::fromStdString(request.configSummary.supportType);

    auto harvestFromDisk = [&]() -> int {
        int loadedCount = 0;
        for (const auto& m : request.models) {
            if (request.targetPartId > 0 && m.partId != request.targetPartId) {
                continue;
            }
            QString elevStl;
            const QString supStl = discoverExportedSupportStl(m, supType, request.outputDirectory, &elevStl);
            if (supStl.isEmpty()) {
                continue;
            }

            MarcSupportMeshOutput out;
            out.partId = m.partId;
            out.transformEpoch = m.transformEpoch;
            out.fromV1Fallback = true;
            out.coordinateFrame = MARC_COORD_BUILD_PLATE_WORLD;
            out.supportStlPath = supStl;
            out.elevatedPartStlPath = elevStl;

            QString loadErr;
            if (loadSupportPolyDataFromStl(supStl, out.supportMesh, out.supportBounds, loadErr)) {
                out.succeeded = true;
                out.triangleCount = static_cast<std::uint64_t>(out.supportMesh->GetNumberOfPolys());
                if (!elevStl.isEmpty()) {
                    vtkSmartPointer<vtkPolyData> elevMesh;
                    QString elevErr;
                    out.hasElevatedPartBounds = loadSupportPolyDataFromStl(
                        elevStl, elevMesh, out.elevatedPartBounds, elevErr);
                }
                outcome.supportOutputs.push_back(std::move(out));
                ++loadedCount;
            }
        }
        return loadedCount;
    };

    // If explicit V1 full-export fallback was requested (user clicked "Generate Supports" on V1 DLL),
    // run the V1 export pipeline to refresh OutPut/<stem>_Supports_<type>.stl, otherwise inspect disk.
    if (request.allowV1FullSliceFallback) {
        emitLog(QStringLiteral("-V1 DLL compatibility mode: generate_supports_preview() not exported yet; running V1 mesh export to produce support STLs..."));
        ScopedTlsCallbacks scopedCallbacks(onProgress, emitLog);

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

        if (g_symbols.registerProgressCallback) {
            g_symbols.registerProgressCallback(handle, &marcProgressTrampoline);
        }

        std::vector<GuiData> v1Models(request.models.size());
        for (std::size_t i = 0; i < request.models.size(); ++i) {
            const auto& m = request.models[i];
            GuiData& d = v1Models[i];
            std::memset(&d, 0, sizeof(GuiData));
            copyUtf8Truncated(d.path, sizeof(d.path), m.effectiveStlPath);
            copyUtf8Truncated(d.buildconfig, sizeof(d.buildconfig), m.buildConfigPath);
            copyUtf8Truncated(d.stylesconfig, sizeof(d.stylesconfig), m.stylesConfigPath);
            d.number = m.partId;
            d.xpos  = m.explicitPlacement.xpos;
            d.ypos  = m.explicitPlacement.ypos;
            d.zpos  = m.explicitPlacement.zpos;
            d.roll  = m.explicitPlacement.rollRad;
            d.pitch = m.explicitPlacement.pitchRad;
            d.yaw   = m.explicitPlacement.yawRad;
        }
        GuiDataArray arr{v1Models.data(), v1Models.size()};
        MarcErrorCode err = g_symbols.setModels(handle, arr);
        if (err == MARC_S_OK) {
            const QString cfgPath = !request.configJsonPath.isEmpty() ? request.configJsonPath : request.stylesJsonPath;
            if (!cfgPath.isEmpty()) {
                const QByteArray cfgUtf8 = QDir::toNativeSeparators(cfgPath).toUtf8();
                err = g_symbols.setConfigJson(handle, cfgUtf8.constData());
            }
        }
        if (err == MARC_S_OK && !m_cancelRequested.load()) {
            err = g_symbols.updateModel(handle);
        }
        if (err == MARC_S_OK && !m_cancelRequested.load()) {
            err = g_symbols.exportSlmFile(handle);
        }
        if (m_cancelRequested.load()) {
            outcome.cancelled = true;
            return outcome;
        }
        if (err != MARC_S_OK) {
            outcome.errorMessage = QString("V1 support export failed: %1").arg(queryDllLastError());
            return outcome;
        }
    }

    const int found = harvestFromDisk();
    if (found > 0) {
        outcome.succeeded = true;
        emitLog(QString("-Loaded %1 exported support mesh(es) from OutPut/ (V1 DLL compatibility mode).").arg(found));
    } else {
        outcome.succeeded = false;
        outcome.errorMessage = QStringLiteral(
            "Current libmarcapi.dll is ABI v1 (generate_supports_preview not exported yet) and no matching "
            "OutPut/<model>_Supports_<type>.stl was found. Click 'Generate Supports' with a valid config JSON "
            "loaded, or use 'Load Support STL...' to preview an existing support mesh.");
    }
#endif
    return outcome;
}

} // namespace Infrastructure
} // namespace MarcSLM
