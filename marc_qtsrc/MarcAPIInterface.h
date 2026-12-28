#ifndef MARC_API_INTERFACE_HPP
#define MARC_API_INTERFACE_HPP

#ifdef _WIN32
  #ifdef MARC_EXPORTS
    // If we're building the DLL, use dllexport
    #define MARC_API __declspec(dllexport)
  #else
    // If we're using the DLL, use dllimport
    #define MARC_API __declspec(dllimport)
  #endif
#else
  #define MARC_API
#endif

#include <stddef.h>   // for size_t
#include <stdint.h>   // for fixed-width integer types

#ifdef __cplusplus
extern "C" {
#endif

typedef int MarcErrorCode;

#define MARC_S_OK               0x00000000
#define MARC_E_FAIL             0x80004005
#define MARC_E_INVALID          0x80070057
#define MARC_E_NOTIMPL          0x80004001
#define MARC_E_CANCELLED        0x80004004
#define MARC_E_BUFFER_TOO_SMALL 0x8007007A
#define MARC_E_OUT_OF_BOUNDS    0x80070058

// ============================================================================
// ABI Versioning & Buffer Constants (V2.2 Additive Contract)
// ============================================================================
#define MARC_API_ABI_VERSION_MAJOR 2u
#define MARC_API_ABI_VERSION_MINOR 2u
#define MARC_API_ABI_VERSION       ((MARC_API_ABI_VERSION_MAJOR << 16) | MARC_API_ABI_VERSION_MINOR)

#define MARC_MAX_PATH_LEN          512u
#define MARC_MAX_ERROR_LEN         256u

MARC_API const char* get_last_error_message(void);

// Callback function signature
typedef void (*MarcProgressCallback)(const char* message, int percent);

// C-style struct to pass paths
struct MarcPathArray {
    const char** paths;
    size_t count;      // use plain size_t here
};

// Legacy V1 model transport struct (preserved unchanged for binary compatibility)
typedef struct {
    char path[100];           // STL model file path
    char buildconfig[100];    // Build configuration file path
    char stylesconfig[100];   // Build styles configuration file path
    int number;               // ID of model
    double xpos;              // Position on print bed (X axis, mm)
    double ypos;              // Position on print bed (Y axis, mm)
    double zpos;              // Position on print bed (Z axis, mm)
    double roll;              // Orientation about X axis (radians)
    double pitch;             // Orientation about Y axis (radians)
    double yaw;               // Orientation about Z axis (radians)
} GuiData;

typedef struct {
    GuiData* models;    // Pointer to an array of GuiData structs
    size_t count;
} GuiDataArray;

// Opaque pointer to the internal implementation
typedef void* MarcHandle;

// Factory functions
MARC_API MarcHandle create_marc_api(float bed_width, float bed_depth, float spacing);
MARC_API void destroy_marc_api(MarcHandle handle);

// Set input data (V1)
MARC_API MarcErrorCode set_models(MarcHandle handle, GuiDataArray models);

MARC_API MarcErrorCode set_configs(MarcHandle handle, struct MarcPathArray configs);
MARC_API MarcErrorCode set_actions(MarcHandle handle, const char** actions, size_t count);
MARC_API MarcErrorCode set_transforms(MarcHandle handle, const char** transforms, size_t count);

// Operations
MARC_API MarcErrorCode update_model(MarcHandle handle);
MARC_API MarcErrorCode duplicate(MarcHandle handle);
MARC_API MarcErrorCode duplicate_grid(MarcHandle handle);
MARC_API MarcErrorCode around_center(MarcHandle handle);
MARC_API MarcErrorCode align_xy(MarcHandle handle, float px, float py);
MARC_API MarcErrorCode rotate_x(MarcHandle handle, float angle);
MARC_API MarcErrorCode rotate_y(MarcHandle handle, float angle);
MARC_API MarcErrorCode rotate_z(MarcHandle handle, float angle);
MARC_API MarcErrorCode scale(MarcHandle handle, float s);
MARC_API MarcErrorCode scale_to_fit(MarcHandle handle);
MARC_API MarcErrorCode split(MarcHandle handle);
MARC_API MarcErrorCode repair(MarcHandle handle);
MARC_API MarcErrorCode info(MarcHandle handle);
MARC_API MarcErrorCode print(MarcHandle handle);
MARC_API MarcErrorCode set_config_json(MarcHandle handle, const char* filePath);

// Export
MARC_API MarcErrorCode export_slm_file(MarcHandle handle);

// Register callback
MARC_API void register_progress_callback(MarcHandle handle, MarcProgressCallback callback);

// The caller must call free_model_array() after use to avoid leaks.
MARC_API GuiDataArray get_models(MarcHandle handle);

// Frees memory allocated for a ModelArray returned by get_models()
MARC_API MarcErrorCode free_model_array(GuiDataArray array);

// Optional alert controls (additive; existing GUI code does not need to call these)
typedef void (*MarcAlertCallback)(int severity, const char* title, const char* message);
MARC_API void set_ui_alerts_enabled(int enabled);
MARC_API void register_alert_callback(MarcAlertCallback callback);

// ============================================================================
// V2 Additive C-ABI Extensions:
//   1. GUI-Controlled Explicit XYZ Build-Plate Placement
//   2. Real-Time / Interactive 3D Support Structure Preview & Retrieval
//   3. 512-byte Path Safety & Cooperative Cancellation
// ============================================================================

typedef enum MarcPlacementMode {
    MARC_PLACEMENT_AUTO_ARRANGE     = 0, // Legacy: DLL auto-arranges XY and applies JSON "anchors"
    MARC_PLACEMENT_GUI_EXPLICIT_XYZ = 1  // GUI owns exact (xpos, ypos, zpos) & (roll, pitch, yaw)
} MarcPlacementMode;

typedef enum MarcCoordinateFrame {
    MARC_COORD_BUILD_PLATE_WORLD = 0, // Vertices already in build-plate world space (GUI uses identity matrix)
    MARC_COORD_PART_LOCAL        = 1  // Vertices in raw part-local space (GUI applies part world matrix)
} MarcCoordinateFrame;

typedef enum MarcModelFlags {
    MARC_MODEL_FLAG_NONE                = 0u,
    MARC_MODEL_FLAG_EXPLICIT_XYZ        = (1u << 0), // Honor xpos/ypos/zpos for this model
    MARC_MODEL_FLAG_OVERRIDE_ANCHORS    = (1u << 1), // Ignore legacy JSON "anchors"; zpos is exact world minZ
    MARC_MODEL_FLAG_GENERATE_SUPPORT    = (1u << 2), // Generate 3D support structure for this model
    MARC_MODEL_FLAG_HAS_PER_PART_CONFIG = (1u << 3)  // Apply MarcModelSpecV2::buildconfig JSONC overrides to this model
} MarcModelFlags;

/**
 * @brief V2 model descriptor with 512-byte UTF-8 paths and pivot-invariant world placement.
 *
 * Coordinate contract under MARC_PLACEMENT_GUI_EXPLICIT_XYZ:
 * - Build plate XY origin (0, 0) is the center of the build plate; Z = 0 is the plate top surface.
 * - Rotation R = Rz(yaw) * Ry(pitch) * Rx(roll) in Extrinsic XYZ radians, applied after uniform `scale`.
 * - (xpos, ypos) = desired build-plate world XY center of the rotated, scaled mesh AABB (mm).
 * - zpos = desired build-plate world minimum Z of the rotated, scaled mesh AABB (mm, zpos >= 0).
 *   When MARC_PLACEMENT_GUI_EXPLICIT_XYZ or MARC_MODEL_FLAG_OVERRIDE_ANCHORS is active, `zpos` is the
 *   single source of truth for elevation and JSON `"anchors"` MUST NOT be added on top of `zpos`.
 */
typedef struct MarcModelSpecV2 {
    uint32_t struct_size;                     // Must be initialized to sizeof(MarcModelSpecV2)
    int32_t  model_id;                        // Stable GUI part identifier (echoed in MarcSupportResult)
    char     path[MARC_MAX_PATH_LEN];         // UTF-8 path to STL mesh file
    char     buildconfig[MARC_MAX_PATH_LEN];  // UTF-8 path to marc_build_config.json
    char     stylesconfig[MARC_MAX_PATH_LEN]; // Optional UTF-8 path to build styles JSON
    double   xpos;                            // Rotated world AABB center X (mm), plate center = 0
    double   ypos;                            // Rotated world AABB center Y (mm), plate center = 0
    double   zpos;                            // Rotated world AABB min Z (mm), >= 0
    double   roll;                            // Extrinsic X rotation (radians)
    double   pitch;                           // Extrinsic Y rotation (radians)
    double   yaw;                             // Extrinsic Z rotation (radians)
    double   scale;                           // Uniform scale factor (1.0 = unscaled)
    uint32_t flags;                           // Bitmask of MarcModelFlags
    uint32_t reserved[4];                     // Zero-initialized for future expansion
} MarcModelSpecV2;

typedef struct MarcModelSpecArrayV2 {
    const MarcModelSpecV2* models;
    size_t                 count;
} MarcModelSpecArrayV2;

/**
 * @brief Per-model support structure generation result allocated by the DLL.
 *
 * Cross-CRT rule: Any memory referenced by `MarcSupportResultArray` (including optional
 * `vertices` and `indices` buffers) is owned by the DLL heap and MUST be released strictly
 * by calling `free_support_results()`.
 */
typedef struct MarcSupportResult {
    uint32_t            struct_size;                              // sizeof(MarcSupportResult)
    int32_t             model_id;                                 // Matches MarcModelSpecV2::model_id
    MarcErrorCode       status;                                   // MARC_S_OK or error code
    MarcCoordinateFrame coordinate_frame;                         // Expected: MARC_COORD_BUILD_PLATE_WORLD
    char                support_stl_path[MARC_MAX_PATH_LEN];      // Exported support STL path (Phase A)
    char                elevated_part_stl_path[MARC_MAX_PATH_LEN];// Optional elevated part STL path

    // Optional zero-disk-I/O in-memory mesh buffer (NULL / 0 when STL file transport is used)
    const float*        vertices;           // 3 * vertex_count packed [x, y, z] floats in mm
    uint32_t            vertex_count;
    const uint32_t*     indices;            // 3 * triangle_count uint32 triangle indices
    uint32_t            triangle_count;

    // Diagnostic metrics
    double              overhang_area_mm2;
    double              support_volume_mm3;
    double              bounds_min_z_mm;
    double              bounds_max_z_mm;
    char                error_message[MARC_MAX_ERROR_LEN];
} MarcSupportResult;

typedef struct MarcSupportResultArray {
    MarcSupportResult* results;
    size_t             count;
} MarcSupportResultArray;

// Returns MARC_API_ABI_VERSION ((major << 16) | minor)
MARC_API uint32_t get_api_version(void);

// Selects legacy auto-arrangement vs GUI-controlled explicit XYZ placement
MARC_API MarcErrorCode set_placement_mode(MarcHandle handle, MarcPlacementMode mode);

// Sets models using 512-byte safe paths and explicit placement fields
MARC_API MarcErrorCode set_models_v2(MarcHandle handle, MarcModelSpecArrayV2 models);

// Configures output / preview staging directory for generated support STLs and slice artifacts
MARC_API MarcErrorCode set_output_directory(MarcHandle handle, const char* dir_path);

// Generates 3D support structures WITHOUT running full layer slicing / hatching
MARC_API MarcErrorCode generate_supports_preview(MarcHandle handle);
MARC_API MarcErrorCode generate_supports_for_model(MarcHandle handle, int32_t model_id);

// Retrieves and frees DLL-allocated support generation results
MARC_API MarcSupportResultArray get_support_results(MarcHandle handle);
MARC_API MarcErrorCode free_support_results(MarcSupportResultArray array);

// Thread-safe cooperative cancellation of an in-flight support preview, conversion, or slice operation
MARC_API void cancel_current_operation(MarcHandle handle);

// ============================================================================
// V2.2 Additive C-ABI Extensions:
//   1. Multi-Format 3D Mesh Ingestion & Slicing (STL, OBJ, AMF, 3MF, POV)
//   2. Full 5x5 Interconversion Engine & GUI Save-Dialog Atomic Export
//   3. Structured Progress / Diagnostic Callbacks with user_data Context
// ============================================================================

typedef enum MarcMeshFormat {
    MARC_MESH_FORMAT_AUTO = 0, // Auto-detect from magic bytes + file extension
    MARC_MESH_FORMAT_STL  = 1, // Binary or ASCII Stereolithography (.stl)
    MARC_MESH_FORMAT_OBJ  = 2, // Wavefront OBJ (.obj)
    MARC_MESH_FORMAT_AMF  = 3, // ISO/ASTM 52915 AMF XML or ZIP-compressed (.amf)
    MARC_MESH_FORMAT_3MF  = 4, // 3MF Core OPC Package (.3mf)
    MARC_MESH_FORMAT_POV  = 5  // POV-Ray explicit mesh / mesh2 (.pov, .inc)
} MarcMeshFormat;

typedef enum MarcMeshFormatCaps {
    MARC_FMT_CAP_IMPORT        = (1u << 0),
    MARC_FMT_CAP_EXPORT        = (1u << 1),
    MARC_FMT_CAP_ASCII_AND_BIN = (1u << 2),
    MARC_FMT_CAP_MULTI_OBJECT  = (1u << 3),
    MARC_FMT_CAP_UNITS         = (1u << 4),
    MARC_FMT_CAP_COMPRESSED    = (1u << 5)
} MarcMeshFormatCaps;

typedef enum MarcPovAxisMode {
    MARC_POV_AXIS_PRESERVE_XYZ     = 0, // Default: preserve (X, Y, Z) coordinates verbatim
    MARC_POV_AXIS_LH_YUP_TO_RH_ZUP = 1  // Swap Y <-> Z and flip triangle winding (POV LH Y-up <-> AM RH Z-up)
} MarcPovAxisMode;

typedef enum MarcConvertFlags {
    MARC_CONV_FLAG_NONE               = 0u,
    MARC_CONV_FLAG_STL_ASCII          = (1u << 0), // Default (unset) = Binary STL
    MARC_CONV_FLAG_AMF_COMPRESSED     = (1u << 1), // Default (unset) = Plain XML AMF
    MARC_CONV_FLAG_POV_LEGACY_MESH    = (1u << 2), // Default (unset) = Indexed POV-Ray mesh2
    MARC_CONV_FLAG_REPAIR_MESH        = (1u << 3), // Run manifold/normal topology repair before export
    MARC_CONV_FLAG_CENTER_XY          = (1u << 4), // Center output mesh XY bounding box around (0, 0)
    MARC_CONV_FLAG_DROP_TO_Z0         = (1u << 5), // Shift output mesh minimum Z to 0.0 mm
    MARC_CONV_FLAG_OVERWRITE_EXISTING = (1u << 6), // Allow atomic overwrite if output path already exists
    MARC_CONV_FLAG_CREATE_PARENT_DIRS = (1u << 7), // Create missing parent directories for output path
    MARC_CONV_FLAG_APPLY_WORLD_TRAFO  = (1u << 8)  // For export_loaded_model: bake build-plate (XYZ, RPY, scale)
} MarcConvertFlags;

typedef enum MarcIOStage {
    MARC_IO_STAGE_SNIFFING     = 0,
    MARC_IO_STAGE_PARSING      = 1,
    MARC_IO_STAGE_TRANSFORMING = 2,
    MARC_IO_STAGE_VALIDATING   = 3,
    MARC_IO_STAGE_SERIALIZING  = 4,
    MARC_IO_STAGE_FINALIZING   = 5
} MarcIOStage;

typedef enum MarcIODiagnosticCode {
    MARC_DIAG_NONE                      = 0,
    MARC_DIAG_LOSSY_METADATA_DROPPED    = 1001,
    MARC_DIAG_UNIT_ASSUMED_MM           = 1002,
    MARC_DIAG_DEGENERATE_TRIANGLES      = 1003,
    MARC_DIAG_MESH_REPAIRED             = 1004,
    MARC_DIAG_POV_UNSUPPORTED_CONSTRUCT = 2001,
    MARC_DIAG_ZIP_LIMIT_EXCEEDED        = 2002,
    MARC_DIAG_PERMISSION_DENIED         = 2003,
    MARC_DIAG_FORMAT_MISMATCH           = 2004,
    MARC_DIAG_CORRUPT_OR_EMPTY_GEOMETRY = 2005
} MarcIODiagnosticCode;

// Structured DLL -> GUI callbacks carrying opaque `void* user_data` for thread-safe GUI marshaling
typedef void (*MarcIOProgressCallback)(
    MarcIOStage stage,
    int32_t     percent,
    uint64_t    items_processed,
    uint64_t    items_total,
    const char* message,
    void*       user_data);

typedef void (*MarcIODiagnosticCallback)(
    int32_t              severity,   // 0 = Info, 1 = Warning, 2 = Error
    MarcIODiagnosticCode code,
    MarcMeshFormat       src_format,
    MarcMeshFormat       dst_format,
    const char*          message,
    void*                user_data);

// Format capability descriptor returned by get_supported_mesh_formats()
typedef struct MarcMeshFormatInfo {
    uint32_t       struct_size;       // sizeof(MarcMeshFormatInfo)
    MarcMeshFormat format;            // MARC_MESH_FORMAT_STL .. MARC_MESH_FORMAT_POV
    uint32_t       capabilities;      // Bitmask of MarcMeshFormatCaps
    const char*    name;              // Short label, e.g. "3MF" (DLL-allocated UTF-8)
    const char*    primary_extension; // Canonical suffix, e.g. ".3mf" (DLL-allocated UTF-8)
    const char*    extensions_csv;    // Semicolon-separated extensions, e.g. "amf;amf.xml"
    const char*    dialog_filter;     // Ready-to-use Qt/Win32 file filter, e.g. "Wavefront OBJ (*.obj)"
} MarcMeshFormatInfo;

typedef struct MarcMeshFormatInfoArray {
    MarcMeshFormatInfo* formats;
    size_t              count;
    const char*         combined_open_filter; // Combined Qt open dialog filter across all 5 formats
} MarcMeshFormatInfoArray;

// Options for convert_mesh_file() and export_loaded_model()
typedef struct MarcConvertOptions {
    uint32_t                 struct_size;         // Must be sizeof(MarcConvertOptions)
    MarcMeshFormat           src_format;          // MARC_MESH_FORMAT_AUTO (0) or explicit override
    MarcMeshFormat           dst_format;          // MARC_MESH_FORMAT_AUTO (0 = infer from output path) or explicit
    uint32_t                 flags;               // Bitmask of MarcConvertFlags
    MarcPovAxisMode          pov_axis_mode;       // Handedness/axis convention when reading or writing POV
    double                   unit_scale_override; // <= 0.0 = honor file unit (or mm); > 0.0 = multiply coords by factor
    MarcIOProgressCallback   progress_cb;         // Optional per-call override (NULL = use handle callback)
    MarcIODiagnosticCallback diagnostic_cb;       // Optional per-call override (NULL = use handle callback)
    void*                    user_data;           // Passed to per-call progress_cb / diagnostic_cb
} MarcConvertOptions;

// Conversion summary populated by convert_mesh_file() / export_loaded_model().
// Cross-CRT rule: Always release DLL-allocated string fields via free_convert_result().
typedef struct MarcConvertResult {
    uint32_t       struct_size;          // Initialized to sizeof(MarcConvertResult)
    MarcErrorCode  status;               // MARC_S_OK, MARC_E_CANCELLED, or failure code
    MarcMeshFormat resolved_src_format;
    MarcMeshFormat resolved_dst_format;
    double         elapsed_ms;
    uint32_t       vertex_count;
    uint32_t       triangle_count;
    uint32_t       object_count;
    uint64_t       output_bytes;
    uint32_t       warning_count;
    double         bbox_min[3];          // Output mesh bounding box min [x, y, z] in mm
    double         bbox_max[3];          // Output mesh bounding box max [x, y, z] in mm
    char           input_unit[32];       // e.g. "millimeter", "inch"
    char           output_unit[32];      // Always "millimeter"
    const char*    resolved_output_path; // DLL-allocated UTF-8 final saved path (freed by free_convert_result)
    const char*    summary_message;      // DLL-allocated UTF-8 summary or error diagnostic
} MarcConvertResult;

// Unbounded UTF-8 path V3 model descriptor for direct multi-format slicing with format/axis options
typedef struct MarcModelSpecV3 {
    uint32_t        struct_size;         // Must be sizeof(MarcModelSpecV3)
    int32_t         model_id;            // Stable GUI part identifier
    const char*     path_utf8;           // Variable-length UTF-8 path to STL/OBJ/AMF/3MF/POV file
    const char*     buildconfig_utf8;    // Optional variable-length UTF-8 path to per-part JSONC config
    double          xpos;
    double          ypos;
    double          zpos;
    double          roll;
    double          pitch;
    double          yaw;
    double          scale;
    uint32_t        flags;               // Bitmask of MarcModelFlags
    MarcMeshFormat  input_format;        // MARC_MESH_FORMAT_AUTO (0) or explicit override
    MarcPovAxisMode pov_axis_mode;       // POV axis mapping when input is POV
    double          unit_scale_override; // <= 0.0 = auto unit; > 0.0 = custom unit-to-mm factor
} MarcModelSpecV3;

typedef struct MarcModelSpecArrayV3 {
    const MarcModelSpecV3* models;
    size_t                 count;
} MarcModelSpecArrayV3;

// Enumerates all 5 supported 3D mesh formats, capabilities, and GUI file-dialog filter strings.
MARC_API MarcErrorCode get_supported_mesh_formats(MarcMeshFormatInfoArray* out_formats);
MARC_API MarcErrorCode free_mesh_format_info_array(MarcMeshFormatInfoArray array);

// Sniffs a file's actual 3D mesh format (STL, OBJ, AMF, 3MF, POV) using magic bytes + extension.
MARC_API MarcErrorCode detect_mesh_format(const char* file_path_utf8, MarcMeshFormat* out_format);

// Registers handle-scoped structured progress and diagnostic callbacks for mesh I/O & conversion.
MARC_API MarcErrorCode register_io_progress_callback(MarcHandle handle, MarcIOProgressCallback callback, void* user_data);
MARC_API MarcErrorCode register_io_diagnostic_callback(MarcHandle handle, MarcIODiagnosticCallback callback, void* user_data);

// Converts any supported 3D format (STL, OBJ, AMF, 3MF, POV) to any supported output format atomically.
MARC_API MarcErrorCode convert_mesh_file(
    MarcHandle                handle,
    const char*               input_path_utf8,
    const char*               output_path_utf8,
    const MarcConvertOptions* options,
    MarcConvertResult*        out_result);

// Exports an already-loaded build-plate model (by model_id) to any of the 5 formats at output_path_utf8.
MARC_API MarcErrorCode export_loaded_model(
    MarcHandle                handle,
    int32_t                   model_id,
    const char*               output_path_utf8,
    const MarcConvertOptions* options,
    MarcConvertResult*        out_result);

// Releases DLL-owned string buffers inside MarcConvertResult.
MARC_API MarcErrorCode free_convert_result(MarcConvertResult* result);

// Registers models for slicing/preview with unbounded UTF-8 paths and per-model format/axis/unit options.
MARC_API MarcErrorCode set_models_v3(MarcHandle handle, MarcModelSpecArrayV3 models);

#ifdef __cplusplus
} // extern "C"
#endif

#endif // MARC_API_INTERFACE_HPP
