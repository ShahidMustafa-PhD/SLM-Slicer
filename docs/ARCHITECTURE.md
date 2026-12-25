# Industrial 3D Pre-processor Architecture Document

## Executive Summary

This document describes the architectural redesign of the MarcSLM 3D pre-processor application. The application acts as a model preparation tool for a PBF-SLM (Powder Bed Fusion - Selective Laser Melting) 3D printing system. It loads, positions, and transforms STL models before handing them off to an external slicing DLL.

---

## 1. GUI REDESIGN (Conceptual - Industrial Standards)

### 1.1 Overall Layout Philosophy

The GUI follows the **industrial slicer paradigm** (Cura, PrusaSlicer, Magics):
- **Left Panel**: Model hierarchy, build plate management, and object list
- **Central Viewport**: 3D visualization with build plate, grid, and manipulators
- **Right Panel**: Properties inspector and transform controls
- **Top Ribbon**: Primary actions and workflow controls
- **Bottom Status Bar**: Progress, warnings, and system feedback

### 1.2 Detailed Panel Breakdown

#### **LEFT PANEL: Build Plate & Model Manager**
```
???????????????????????????????
? BUILD PLATE                 ?
? ? Models (3)               ?
?   ?? ?? femur.stl         ?
?   ?   Selected | Visible  ?
?   ?? ?? bracket.stl       ?
?   ?   Hidden              ?
?   ?? ?? support.stl       ?
?       Visible              ?
?                            ?
? [+ Add Model] [Remove]     ?
? [Clear All]                ?
?                            ?
? BUILD VOLUME               ?
? • Diameter: 200 mm         ?
? • Height: 200 mm           ?
? • Used: 35%               ?
???????????????????????????????
```

**Purpose:**
- **Model List**: Hierarchical tree showing all loaded models
- **Selection State**: Visual indication (highlight, checkbox)
- **Visibility Toggle**: Eye icon per model
- **Context Menu**: Right-click ? Duplicate, Remove, Focus Camera
- **Build Metrics**: Real-time volume utilization

**Why This Exists:**
- Users need immediate awareness of what's on the build plate
- Industrial users work with 10-100 models; need organized hierarchy
- Quick access to add/remove without navigating menus

---

#### **CENTER VIEWPORT: 3D Visualization**
```
????????????????????????????????????????????
?  [Top] [Front] [Right] [ISO] [Camera]    ? ? View controls
?                                          ?
?         ?????????????????????            ?
?         ?                   ?            ?
?         ?   ?? Build Plate  ?            ?
?         ?                   ?            ?
?         ?    ?? Selected    ?            ?
?         ?       Model       ?            ?
?         ?                   ?            ?
?         ?????????????????????            ?
?  ??????                                  ?
?  ? XYZ?  Orientation Widget              ?
?  ??????                                  ?
?  [Fit All] [Arrange] [Center]            ? ? Quick actions
????????????????????????????????????????????
```

**Features:**
- **Build Plate Visualization**: Circular or rectangular grid
- **Model Rendering**: Shaded with per-model colors
- **Selection Highlighting**: Bounding box, outline glow, or color change
- **Manipulators**: 3D gizmos for Move/Rotate (only when model selected)
- **Camera Controls**: Orbit (MMB), Pan (Shift+MMB), Zoom (Wheel)
- **Grid & Axes**: Always visible, toggleable
- **Drag-and-Drop**: STL files directly onto viewport

**Why This Exists:**
- Primary interaction surface for positioning and orienting models
- Visual feedback is critical for collision detection and placement
- Matches CAD/CAM workflows users are familiar with

---

#### **RIGHT PANEL: Properties & Transform Inspector**
```
???????????????????????????????
? TRANSFORM                   ?
? Position (mm)               ?
?  X: [  45.2  ] ??          ?
?  Y: [ -12.8  ] ??          ?
?  Z: [   0.0  ] ??          ?
?                             ?
? Rotation (degrees)          ?
?  Roll:  [  0.0  ]          ?
?  Pitch: [ 15.0  ]          ?
?  Yaw:   [  0.0  ]          ?
?                             ?
? [Auto-Orient] [Reset]       ?
?                             ?
? MODEL INFO                  ?
? • File: femur.stl           ?
? • Triangles: 14,352         ?
? • Volume: 245.6 cm³         ?
? • Bounds: 82×45×120 mm      ?
?                             ?
? CONFIGURATION               ?
? • Build Config: config.json ?
? • Styles: styles.json       ?
? [Edit Config]               ?
???????????????????????????????
```

**Purpose:**
- **Precise Transforms**: Numeric input for exact positioning
- **Auto-Orient Button**: Trigger optimization algorithm
- **Model Metadata**: Display mesh statistics
- **Config Assignment**: Link build/style configs to individual models

**Why This Exists:**
- Industrial users need precision (0.01mm tolerance)
- Auto-orientation is a key value-add feature
- Configuration per-model allows batch processing with different settings

---

#### **TOP RIBBON: Workflow Actions**
```
????????????????????????????????????????????????????????
? File    Edit    View    Arrange    Tools    Help     ?
????????????????????????????????????????????????????????
? [? Add]  [??? Remove]  [?? Config]  [?? Orient] ?
? [?? Arrange]  [?? Center]  [?? Slice]              ?
????????????????????????????????????????????????????????
```

**Actions:**
- **Add Models**: File picker for STL
- **Remove**: Delete selected model(s)
- **Config**: Load build/style JSON
- **Auto-Orient**: Run optimization on selected/all models
- **Arrange**: Auto-pack models on build plate
- **Center**: Move selected model to origin
- **Slice**: Hand off to DLL and export

**Why This Exists:**
- Primary workflow is linear: Load ? Position ? Orient ? Slice
- Common actions must be one-click accessible
- Matches Slic3r/Cura ribbon patterns

---

#### **BOTTOM STATUS BAR**
```
????????????????????????????????????????????????????????
? Ready | 3 models loaded | Build volume: 35% used     ?
? [Progress Bar: ?????????? 75%]                       ?
????????????????????????????????????????????????????????
```

**Purpose:**
- **Status Messages**: "Loading model..." "Orientation complete"
- **Progress Feedback**: For long operations (slicing, optimization)
- **Warnings**: "Model outside build volume" "Collision detected"

---

### 1.3 Interaction Workflows

#### **Workflow 1: Adding a Model**
1. User clicks **Add Model** (ribbon or left panel button)
2. File dialog opens ? user selects STL(s)
3. Models load asynchronously with progress bar
4. Models appear in left panel list + viewport
5. Auto-arrange triggered (optional setting)
6. Camera fits all models in view

#### **Workflow 2: Positioning a Model**
1. User selects model from left panel or clicks in viewport
2. Model highlights, right panel shows its properties
3. User either:
   - Drags model in viewport using move gizmo
   - Enters precise XYZ in right panel spinboxes
4. Real-time collision detection (optional: show red outline if overlapping)
5. Changes saved to model's internal transform

#### **Workflow 3: Auto-Orienting**
1. User selects one or more models
2. Clicks **Auto-Orient** button (right panel or ribbon)
3. Background thread runs optimization
4. Progress bar shows % complete
5. On completion:
   - Models rotate to optimal orientation
   - Right panel shows new roll/pitch/yaw
6. User can accept or manually tweak

#### **Workflow 4: Slicing**
1. User clicks **Slice** button
2. System validates:
   - At least one model loaded
   - Build/style configs selected
   - No models outside build volume
3. If valid:
   - Prepare DLL data structures
   - Call `set_models()`, `set_config_json()`, `update_model()`, `export_slm_file()`
   - Show progress in status bar
   - On success: "Slice complete. Output: output.slm"
4. If invalid:
   - Show error dialog with specific issue

---

## 2. CLEAN SOFTWARE ARCHITECTURE

### 2.1 High-Level Architecture Diagram (Textual)

```
???????????????????????????????????????????????????????????????
?                     PRESENTATION LAYER                      ?
?  (Qt Widgets: MainWindow, ModelListWidget, PropertiesPanel) ?
?                  ? Signals/Slots ?                          ?
?              ViewModels / Controllers                       ?
???????????????????????????????????????????????????????????????
                            ? (Commands / Queries)
???????????????????????????????????????????????????????????????
?                     APPLICATION LAYER                       ?
?   (Use Cases: AddModelUseCase, ArrangeModelsUseCase,       ?
?    AutoOrientUseCase, ExportToSlicerUseCase)               ?
???????????????????????????????????????????????????????????????
                            ? (Domain Entities)
???????????????????????????????????????????????????????????????
?                       DOMAIN LAYER                          ?
?   (Model, BuildPlate, Transform, OrientationOptimizer)     ?
?   ?? No Qt dependencies, No VTK dependencies              ?
???????????????????????????????????????????????????????????????
                            ? (Repositories)
???????????????????????????????????????????????????????????????
?                  INFRASTRUCTURE LAYER                       ?
?   (VtkModelRenderer, StlFileLoader, MarcDllAdapter,        ?
?    ConfigFileRepository)                                    ?
???????????????????????????????????????????????????????????????
```

### 2.2 Layer Responsibilities

#### **Domain Layer** (Business Logic Core)
**Files:**
- `Model.h/cpp`: Represents a 3D model (path, transform, bounds, metadata)
- `BuildPlate.h/cpp`: Manages collection of models, collision detection
- `Transform.h/cpp`: Position (x,y,z) + Orientation (roll, pitch, yaw)
- `OrientationOptimizer.h/cpp`: Algorithm for optimal orientation (EXISTING, needs extraction)
- `BoundingBox.h/cpp`: Axis-aligned bounding box math

**Key Principles:**
- ? Pure C++17 (no Qt, no VTK)
- ? Unit testable
- ? Owns business rules: "Is model inside build volume?" "Do models collide?"
- ? No file I/O, no rendering, no UI logic

**Example Domain Entity:**
```cpp
class Model {
public:
    Model(const std::string& filePath);
    
    // Core properties
    std::string filePath() const;
    Transform transform() const;
    BoundingBox bounds() const;
    
    // Business logic
    void setTransform(const Transform& t);
    bool isInsideBuildVolume(const BuildPlate& plate) const;
    bool collidesWith(const Model& other) const;
    
    // Metadata
    int triangleCount() const;
    double volume() const;
    
private:
    std::string m_filePath;
    Transform m_transform;
    BoundingBox m_bounds;
    int m_triangleCount = 0;
    double m_volume = 0.0;
};
```

---

#### **Application Layer** (Use Cases / Services)
**Files:**
- `AddModelUseCase.h/cpp`: Loads STL file, creates Model entity, adds to BuildPlate
- `ArrangeModelsUseCase.h/cpp`: Packs models on build plate
- `AutoOrientUseCase.h/cpp`: Runs optimization, updates Model transforms
- `ExportToSlicerUseCase.h/cpp`: Converts Models ? DLL format, calls MARC API

**Key Principles:**
- ? Orchestrates domain objects
- ? Calls infrastructure services (file loading, rendering)
- ? No UI code, but can emit progress notifications
- ? Doesn't know about Qt widgets

**Example Use Case:**
```cpp
class AddModelUseCase {
public:
    AddModelUseCase(
        IStlFileLoader* fileLoader,
        BuildPlate* buildPlate
    );
    
    Result execute(const std::string& filePath) {
        // 1. Load STL geometry
        auto meshData = fileLoader->load(filePath);
        if (!meshData) return Result::error("Failed to load STL");
        
        // 2. Create domain Model
        Model model(filePath);
        model.setBounds(meshData->computeBounds());
        model.setTriangleCount(meshData->triangleCount());
        
        // 3. Add to build plate
        buildPlate->addModel(std::move(model));
        
        return Result::success();
    }
    
private:
    IStlFileLoader* m_fileLoader;
    BuildPlate* m_buildPlate;
};
```

---

#### **Infrastructure Layer** (External Integrations)
**Files:**
- `VtkModelRenderer.h/cpp`: Renders Model using VTK (actor creation, scene management)
- `StlFileLoader.h/cpp`: Reads STL files, returns mesh data
- `MarcDllAdapter.h/cpp`: Converts Models ? `GuiDataArray`, calls MARC API
- `JsonConfigRepository.h/cpp`: Loads build/style JSON files

**Key Principles:**
- ? Implements interfaces defined by Application layer
- ? Contains VTK, Qt, file I/O code
- ? Can be swapped (e.g., replace VTK with QtQuick3D)
- ? Never calls domain directly; called by Application layer

**Example Infrastructure Service:**
```cpp
class IStlFileLoader {
public:
    virtual ~IStlFileLoader() = default;
    virtual std::unique_ptr<MeshData> load(const std::string& path) = 0;
};

class VtkStlFileLoader : public IStlFileLoader {
public:
    std::unique_ptr<MeshData> load(const std::string& path) override {
        vtkSmartPointer<vtkSTLReader> reader = vtkSTLReader::New();
        reader->SetFileName(path.c_str());
        reader->Update();
        
        auto mesh = std::make_unique<MeshData>();
        mesh->polyData = reader->GetOutput();
        mesh->computeBoundsFromPolyData();
        return mesh;
    }
};
```

---

#### **Presentation Layer** (UI / Qt Widgets)
**Files:**
- `MainWindow.h/cpp`: Top-level window, ribbon, layout
- `ModelListWidget.h/cpp`: Left panel (model hierarchy)
- `Viewport3DWidget.h/cpp`: Center panel (VTK rendering widget)
- `PropertiesPanel.h/cpp`: Right panel (transform inspector)
- `MainWindowViewModel.h/cpp`: Mediates between UI and Use Cases

**Key Principles:**
- ? Thin UI layer; only display and user input
- ? Communicates with Application layer via ViewModel
- ? Uses Qt signals/slots for reactivity
- ? No business logic (validation, collision detection, etc.)

**Example ViewModel:**
```cpp
class MainWindowViewModel : public QObject {
    Q_OBJECT
public:
    MainWindowViewModel(
        AddModelUseCase* addModelUseCase,
        ArrangeModelsUseCase* arrangeUseCase,
        BuildPlate* buildPlate
    );
    
    // Commands (UI ? Application)
    void addModel(const QString& filePath);
    void removeModel(int index);
    void arrangeModels();
    
    // Queries (Application ? UI)
    QStringList getModelNames() const;
    Transform getModelTransform(int index) const;
    
signals:
    void modelAdded(int index);
    void modelRemoved(int index);
    void transformChanged(int index);
    void errorOccurred(const QString& message);
    
private:
    AddModelUseCase* m_addModelUseCase;
    ArrangeModelsUseCase* m_arrangeUseCase;
    BuildPlate* m_buildPlate;
};
```

---

### 2.3 Dependency Flow

```
????????????????????
?  Presentation    ? ??depends on?? ViewModel ??depends on?? Use Cases
????????????????????                                              ?
                                                           Domain Entities
                                                                  ?
                                       Infrastructure ??implements??
                                       (VTK, File I/O)
```

**Dependency Inversion:**
- Application layer defines **interfaces** (e.g., `IStlFileLoader`)
- Infrastructure layer **implements** those interfaces
- Domain layer has **zero dependencies** on outer layers

---

## 3. DATA STRUCTURES & DATA FLOW

### 3.1 Core Data Structures

#### **Domain Model: `Model`**
```cpp
struct Transform {
    double x, y, z;              // Position (mm)
    double roll, pitch, yaw;     // Rotation (degrees)
};

struct BoundingBox {
    double minX, maxX;
    double minY, maxY;
    double minZ, maxZ;
    
    double width() const { return maxX - minX; }
    double height() const { return maxZ - minZ; }
    double depth() const { return maxY - minY; }
};

class Model {
private:
    std::string m_filePath;
    Transform m_transform;
    BoundingBox m_bounds;
    int m_triangleCount = 0;
    double m_volume = 0.0;
    int m_id;  // Unique ID
};
```

#### **Domain Model: `BuildPlate`**
```cpp
class BuildPlate {
public:
    void addModel(Model model);
    void removeModel(int id);
    Model* getModel(int id);
    std::vector<Model*> getAllModels();
    
    bool isInsideBuildVolume(const Model& model) const;
    std::vector<std::pair<int, int>> detectCollisions() const;
    
    // Build volume dimensions
    double radius() const { return m_radius; }
    double height() const { return m_height; }
    
private:
    std::vector<Model> m_models;
    double m_radius = 100.0;  // mm
    double m_height = 200.0;  // mm
};
```

#### **Infrastructure: `MeshData` (VTK Wrapper)**
```cpp
struct MeshData {
    vtkSmartPointer<vtkPolyData> polyData;
    
    BoundingBox computeBounds() const {
        double bounds[6];
        polyData->GetBounds(bounds);
        return BoundingBox{
            bounds[0], bounds[1],  // X
            bounds[2], bounds[3],  // Y
            bounds[4], bounds[5]   // Z
        };
    }
    
    int triangleCount() const {
        return polyData->GetNumberOfPolys();
    }
};
```

#### **DLL Interface: `GuiData` (External Format)**
```cpp
// EXISTING - defined in MarcAPIInterface.h
typedef struct {
    char path[100];
    char buildconfig[100];
    char stylesconfig[100];
    int number;
    double xpos, ypos, zpos;
    double roll, pitch, yaw;
} GuiData;

typedef struct {
    GuiData* models;
    size_t count;
} GuiDataArray;
```

---

### 3.2 End-to-End Data Flow

#### **Flow 1: STL Import**
```
User Action
    ?
MainWindow::onAddModelClicked()
    ?
ViewModel::addModel(filePath)
    ?
AddModelUseCase::execute(filePath)
    ?
    ??? VtkStlFileLoader::load(path) ? MeshData
    ??? Model constructor (create domain entity)
    ??? Model::setBounds(meshData.computeBounds())
    ??? BuildPlate::addModel(model)
    ?
ViewModel emits signal: modelAdded(id)
    ?
ModelListWidget::onModelAdded(id)  ? Update UI list
Viewport3DWidget::onModelAdded(id) ? VtkModelRenderer::renderModel(model)
```

**Data Ownership:**
- `BuildPlate` owns the collection of `Model` objects
- `VtkModelRenderer` creates VTK actors (visual representation)
- `Model` stores **only** business data (no vtkActor pointers)

---

#### **Flow 2: Model Placement on Build Plate**
```
User drags model in viewport
    ?
Viewport3DWidget::mouseMoveEvent()
    ?
CustomInteractorStyle::OnMouseMove()
    ?
    ??? Compute new position (viewport coords ? world coords)
    ??? ViewModel::updateModelTransform(id, newTransform)
    ?
Model::setTransform(newTransform)
    ?
BuildPlate::checkCollisions() ? returns list of colliding pairs
    ?
ViewModel emits: transformChanged(id), collisionDetected(id1, id2)
    ?
PropertiesPanel::updateTransformUI(newTransform)
Viewport3DWidget::highlightCollisions(pairs)
```

**Key Points:**
- Transform is stored in `Model` (domain layer)
- VTK actor's transform matrix is **synced** from `Model::transform()`
- UI never directly mutates VTK actors; always goes through ViewModel ? Model

---

#### **Flow 3: Transform Storage (Internal Representation)**
```
Domain Model (In-Memory)
    Model {
        filePath: "femur.stl"
        transform: { x: 45.2, y: -12.8, z: 0, roll: 0, pitch: 15, yaw: 0 }
        bounds: { ... }
    }
    ?
Infrastructure Layer (VTK Rendering)
    vtkActor {
        vtkTransform = vtkTransform::New()
        vtkTransform->Translate(45.2, -12.8, 0)
        vtkTransform->RotateX(15)  // pitch
    }
    ?
When user saves/exports
    ?
DLL Adapter Conversion
    GuiData {
        path: "femur.stl"
        xpos: 45.2
        ypos: -12.8
        zpos: 0
        roll: 0
        pitch: 15
        yaw: 0
    }
```

**Data Ownership Rules:**
1. `Model` owns the **canonical transform** (source of truth)
2. `VtkModelRenderer` syncs VTK actors from `Model` data
3. DLL adapter converts `Model` ? `GuiData` at export time
4. UI displays values **read from Model**, never from VTK actors

---

#### **Flow 4: Final Hand-off to Slicer DLL**
```
User clicks "Slice"
    ?
MainWindow::onSliceClicked()
    ?
ViewModel::sliceModels()
    ?
ExportToSlicerUseCase::execute()
    ?
    ??? Validate: buildPlate.hasModels(), configs are set
    ??? MarcDllAdapter::convertModels(buildPlate.getAllModels())
    ?       ?
    ?   For each Model:
    ?       GuiData data;
    ?       data.path = model.filePath();
    ?       data.xpos = model.transform().x;
    ?       data.roll = model.transform().roll;
    ?       ... (copy all fields)
    ?       ?
    ?   Return GuiDataArray { models: array, count: N }
    ?
    ??? create_marc_api(buildPlate.radius(), ...)
    ??? set_models(handle, guiDataArray)
    ??? set_config_json(handle, configPath)
    ??? update_model(handle)
    ??? export_slm_file(handle)
    ?
DLL writes output files
    ?
Use Case returns Result::success()
    ?
ViewModel emits: slicingComplete()
    ?
MainWindow shows: "Slicing complete. Output: output.slm"
```

**Critical Points:**
- `ExportToSlicerUseCase` is the **only** code that knows about the DLL
- Conversion logic (`Model` ? `GuiData`) is encapsulated in `MarcDllAdapter`
- If DLL interface changes, only `MarcDllAdapter` needs updates
- Domain layer remains unaware of DLL existence

---

### 3.3 What Data Should NOT Be Owned by UI

#### ? **Anti-patterns to Avoid:**
1. **Storing transforms in VTK actors**
   - VTK actors are rendering artifacts, not business entities
   - If you replace VTK with QtQuick3D, you'd lose all transform data
   
2. **Model list living in `ModelListWidget`**
   - Widget could be deleted/recreated
   - Business data must outlive UI components
   
3. **File paths hardcoded in UI slots**
   - Makes testing impossible
   - Violates separation of concerns
   
4. **Collision detection in `CustomInteractorStyle`**
   - Collision is a business rule, belongs in `BuildPlate`
   - UI should only visualize collisions, not compute them

#### ? **Correct Data Ownership:**
```
BuildPlate (Domain)
    ?? Models (vector<Model>)
    ?   ?? Transform (canonical source of truth)
    ?   ?? Bounds
    ?   ?? Metadata
    ?? Collision detection logic

VtkModelRenderer (Infrastructure)
    ?? map<ModelID, vtkActor> (rendering cache)
        ? Synced from Model::transform() on demand

ModelListWidget (UI)
    ?? QStandardItemModel (display list)
        ? Synced from BuildPlate::getAllModels() on modelAdded/Removed signals
```

---

## 4. REFACTORING STRATEGY

### 4.1 Step-by-Step Refactoring Plan

#### **Phase 1: Extract Domain Layer (Week 1)**
**Goal:** Create pure C++ business logic classes, no breaking changes to UI yet.

**Steps:**
1. Create `core/domain/` folder
2. Implement `Transform.h/cpp` (simple struct)
3. Implement `BoundingBox.h/cpp` (AABB math)
4. Implement `Model.h/cpp`:
   - Constructor takes file path
   - Getters for path, transform, bounds
   - Setters for transform (with validation)
5. Implement `BuildPlate.h/cpp`:
   - `addModel()`, `removeModel()`, `getModel(id)`
   - `isInsideBuildVolume(model)`
   - `detectCollisions()` (simple AABB overlap check)
6. Write unit tests for each class (no Qt, no VTK)

**Validation:**
- Domain layer compiles independently
- Unit tests pass (Google Test or Catch2)
- **No changes to existing UI code yet**

---

#### **Phase 2: Extract Slicer DLL Integration (Week 2)**
**Goal:** Isolate MARC API calls into dedicated adapter class.

**Steps:**
1. Create `infrastructure/MarcDllAdapter.h/cpp`
2. Move all DLL-related code from `MainWindow` into adapter:
   - `convertModels(vector<Model>) ? GuiDataArray`
   - `callSlicerDll(GuiDataArray, configPath) ? Result`
   - `freeGuiDataArray()`
3. Create `ExportToSlicerUseCase` in Application layer:
   - Takes `BuildPlate*`, `MarcDllAdapter*`, config paths
   - Calls adapter, handles errors, emits progress
4. Update `MainWindow::SliceModelviaDLL()` to call Use Case instead of inline code

**Validation:**
- Slicing still works end-to-end
- `MainWindow` no longer has `#include "MarcAPIInterface.h"`
- DLL code is testable (mock adapter in tests)

---

#### **Phase 3: Refactor StlViewer (Week 3)**
**Goal:** Separate VTK rendering from business logic.

**Current Issues:**
- `StlViewer` mixes rendering (`vtkActor`) with data (`ModelInfo`)
- Transforms stored in VTK actors, not domain models
- Hard to test, hard to swap VTK for QtQuick3D

**Steps:**
1. Create `infrastructure/VtkModelRenderer.h/cpp`:
   - Owns `vtkRenderer`, creates `vtkActor`s
   - Has `addModel(Model&) ? actorID`
   - Has `updateActorTransform(actorID, Transform)`
   - Has `removeModel(actorID)`
2. Update `StlViewer`:
   - Remove `QVector<ModelInfo> models;` (domain data)
   - Add `VtkModelRenderer* m_renderer;`
   - Add `BuildPlate* m_buildPlate;` (injected dependency)
   - In `addModel(filePath)`:
     - Load mesh ? create `Model`
     - Add to `m_buildPlate`
     - Call `m_renderer->addModel(model)`
3. Extract `StlFileLoader` interface:
   - `IStlFileLoader::load(path) ? MeshData`
   - `VtkStlFileLoader` implements it (uses `vtkSTLReader`)

**Validation:**
- `StlViewer` still renders models correctly
- Transform changes update VTK actors
- `BuildPlate` owns model data (can serialize/deserialize without VTK)

---

#### **Phase 4: Introduce ViewModel (Week 4)**
**Goal:** Decouple `MainWindow` from Use Cases using a ViewModel.

**Steps:**
1. Create `presentation/MainWindowViewModel.h/cpp`:
   - Constructor takes Use Cases, `BuildPlate*`
   - Methods: `addModel()`, `removeModel()`, `arrangeModels()`, `sliceModels()`
   - Signals: `modelAdded()`, `errorOccurred()`, `slicingComplete()`
2. Update `MainWindow`:
   - Replace direct Use Case calls with `viewModel->addModel()`
   - Connect ViewModel signals to UI updates
3. Update `PropertiesPanel` (new widget):
   - Display selected model's transform
   - Emit signals when user edits X/Y/Z spinboxes
   - Connect to `ViewModel::updateModelTransform()`

**Validation:**
- UI updates reactively via signals
- Business logic fully separated from Qt widgets
- Can create unit tests for ViewModel (mock Use Cases)

---

#### **Phase 5: Refactor UI Layout (Week 5)**
**Goal:** Implement industrial GUI design from Section 1.

**Steps:**
1. Create `ModelListWidget.h/cpp` (left panel):
   - `QListView` with custom model
   - Shows model names, visibility toggles
   - Context menu for remove/duplicate
2. Create `PropertiesPanel.h/cpp` (right panel):
   - Transform spinboxes
   - Model info labels
   - Auto-Orient button
3. Update `MainWindow` layout:
   - Replace existing ribbon with cleaner design
   - Add left/center/right panels
   - Add status bar with progress indicator
4. Implement drag-and-drop for STL files:
   - Override `MainWindow::dragEnterEvent()`
   - Call `ViewModel::addModel()` on drop

**Validation:**
- GUI matches industrial slicer paradigm
- All existing features work (add, remove, arrange, slice)
- UI is more intuitive and organized

---

#### **Phase 6: Add Orientation Optimizer (Week 6)**
**Goal:** Integrate existing `OrientationOptimizer` into clean architecture.

**Steps:**
1. Move `OrientationOptimizer.h/cpp` to `core/domain/`
2. Create `AutoOrientUseCase`:
   - Takes `BuildPlate*`, `OrientationOptimizer*`
   - Runs optimization in background thread
   - Updates `Model::setTransform()` with results
3. Update `PropertiesPanel`:
   - Add **Auto-Orient** button
   - Show progress bar during optimization
   - Display optimized angles after completion

**Validation:**
- Optimization runs without blocking UI
- Results correctly update model transforms
- VTK viewport updates to show new orientation

---

### 4.2 How to Avoid Breaking Slicer Integration

#### **Critical Constraint:**
- External DLL interface (`MarcAPIInterface.h`, `GuiData`, `GuiDataArray`) **must not change**

#### **Strategies:**
1. **Adapter Pattern:**
   - `MarcDllAdapter` owns conversion logic (`Model` ? `GuiData`)
   - If domain model changes, only adapter updates
   - DLL sees same interface as before

2. **Integration Tests:**
   - Create end-to-end test: Load model ? Arrange ? Export ? Call DLL
   - Run after each refactoring phase
   - Verify DLL receives correct data structure

3. **Gradual Replacement:**
   - Keep `MainWindow::SliceModelviaDLL()` working initially
   - Add new `ExportToSlicerUseCase` in parallel
   - Switch MainWindow to use new code once validated
   - Remove old code

4. **Version Control:**
   - Use Git branches for each phase
   - Tag working states before major changes
   - Easy rollback if DLL integration breaks

---

### 4.3 Gradual UI Improvement Plan

#### **Stage 1: Keep Existing UI, Add Backend**
- Weeks 1-3 (Domain, DLL Adapter, Renderer)
- UI unchanged, backend refactored
- Users see no difference, but code is cleaner

#### **Stage 2: Introduce ViewModel**
- Week 4
- UI connects to ViewModel instead of Use Cases directly
- Slight refactoring of button handlers, no visual change

#### **Stage 3: Incremental UI Improvements**
- Week 5: Add left panel (model list widget)
- Week 6: Add right panel (properties inspector)
- Week 7: Refine ribbon, add status bar
- Each week: Test existing workflows still work

#### **Stage 4: Polish & Optimization**
- Week 8: Drag-and-drop support
- Week 9: Improve 3D manipulators (move/rotate gizmos)
- Week 10: Add collision visualization (red outlines)

---

## 5. FUTURE MIGRATION: VTK ? QtQuick3D

### 5.1 Why Migration is Easy with Clean Architecture

**Current Tight Coupling (Before Refactoring):**
```cpp
// StlViewer owns both data and rendering
class StlViewer {
    QVector<ModelInfo> models;  // Data + vtkActor mixed
    vtkSmartPointer<vtkRenderer> renderer;
};
```
**Problem:** If you remove VTK, you lose model data!

---

**After Refactoring (Loose Coupling):**
```cpp
// Domain layer (VTK-agnostic)
class BuildPlate {
    std::vector<Model> m_models;  // Pure data
};

// Infrastructure layer (VTK-specific)
class VtkModelRenderer : public IModelRenderer {
    vtkSmartPointer<vtkRenderer> renderer;
    std::map<int, vtkActor*> actors;  // Rendering cache
};
```

---

### 5.2 Migration Steps (Future Work)

**Step 1:** Implement `Qt3DModelRenderer`:
```cpp
class Qt3DModelRenderer : public IModelRenderer {
public:
    void addModel(const Model& model) override {
        auto entity = new Qt3DCore::QEntity(m_rootEntity);
        auto mesh = new Qt3DRender::QMesh();
        mesh->setSource(QUrl::fromLocalFile(model.filePath()));
        // ... set transform from model.transform()
    }
private:
    Qt3DCore::QEntity* m_rootEntity;
};
```

**Step 2:** Update dependency injection:
```cpp
// In main.cpp
#ifdef USE_VTK
    auto renderer = new VtkModelRenderer();
#else
    auto renderer = new Qt3DModelRenderer();
#endif

auto viewport = new Viewport3DWidget(renderer);
```

**Step 3:** No changes needed to:
- `BuildPlate` (domain logic)
- `Model` (data structure)
- `ExportToSlicerUseCase` (DLL integration)
- `MainWindow` (UI layout)

**Result:** Swap rendering engines without rewriting business logic!

---

## 6. KEY ARCHITECTURAL DECISIONS

### 6.1 Why No Qt in Domain Layer?

**Rationale:**
- Domain logic should be unit testable without GUI framework
- Qt is an implementation detail, not business requirement
- Future flexibility (could build CLI version, web backend, etc.)

**Trade-off:**
- More boilerplate (e.g., `std::string` instead of `QString`)
- Conversion overhead at layer boundaries

**Verdict:** Worth it for testability and maintainability.

---

### 6.2 Why Dependency Injection?

**Current Code (Hard-coded Dependencies):**
```cpp
class StlViewer {
    void addModel(QString path) {
        vtkSTLReader* reader = vtkSTLReader::New();  // ? Tightly coupled
        reader->SetFileName(path.toStdString().c_str());
        // ...
    }
};
```

**Refactored (Injected Dependencies):**
```cpp
class StlViewer {
    StlViewer(IStlFileLoader* loader, IModelRenderer* renderer)
        : m_loader(loader), m_renderer(renderer) {}
    
    void addModel(QString path) {
        auto mesh = m_loader->load(path.toStdString());  // ? Testable
        // ...
    }
private:
    IStlFileLoader* m_loader;
    IModelRenderer* m_renderer;
};
```

**Benefits:**
- Can mock `IStlFileLoader` in unit tests (no real file I/O)
- Can swap implementations (VTK ? Qt3D)

---

### 6.3 Why Use Cases Instead of Services?

**Pattern:** Use Case = Single responsibility command.

**Example:**
- `AddModelUseCase`: Load model, validate, add to build plate
- `ArrangeModelsUseCase`: Pack models optimally
- `AutoOrientUseCase`: Run optimization algorithm

**Alternative:** One big `ModelService` with 20 methods.

**Verdict:** Use Cases are more testable, more focused, easier to understand.

---

## 7. TESTING STRATEGY

### 7.1 Unit Tests (Domain Layer)

**Framework:** Google Test or Catch2

**Example Test:**
```cpp
TEST(ModelTest, IsInsideBuildVolume) {
    BuildPlate plate(100.0, 200.0);  // radius=100, height=200
    Model model("test.stl");
    model.setBounds(BoundingBox{-10, 10, -10, 10, 0, 20});
    
    // Model at origin should be inside
    EXPECT_TRUE(plate.isInsideBuildVolume(model));
    
    // Move model outside radius
    model.setTransform(Transform{150, 0, 0, 0, 0, 0});
    EXPECT_FALSE(plate.isInsideBuildVolume(model));
}
```

---

### 7.2 Integration Tests (Use Cases)

**Example:**
```cpp
TEST(AddModelUseCaseTest, LoadsValidStl) {
    // Arrange
    MockStlFileLoader loader;
    BuildPlate buildPlate;
    AddModelUseCase useCase(&loader, &buildPlate);
    
    EXPECT_CALL(loader, load("test.stl"))
        .WillOnce(Return(std::make_unique<MeshData>()));
    
    // Act
    auto result = useCase.execute("test.stl");
    
    // Assert
    EXPECT_TRUE(result.isSuccess());
    EXPECT_EQ(buildPlate.getAllModels().size(), 1);
}
```

---

### 7.3 End-to-End Tests (DLL Integration)

**Approach:**
- Load real STL files
- Run through entire workflow
- Call real DLL (not mocked)
- Verify output files generated

**Example:**
```cpp
TEST(SlicingWorkflow, ProducesOutputFile) {
    // Load model
    MainWindowViewModel viewModel(...);
    viewModel.addModel("femur.stl");
    
    // Set config
    viewModel.setConfig("config.json");
    
    // Slice
    auto result = viewModel.sliceModels();
    
    // Verify
    EXPECT_TRUE(result.isSuccess());
    EXPECT_TRUE(std::filesystem::exists("output.slm"));
}
```

---

## 8. FILE STRUCTURE (After Refactoring)

```
MarcSLM/
??? core/
?   ??? domain/
?   ?   ??? Model.h/cpp
?   ?   ??? BuildPlate.h/cpp
?   ?   ??? Transform.h/cpp
?   ?   ??? BoundingBox.h/cpp
?   ?   ??? OrientationOptimizer.h/cpp
?   ??? application/
?       ??? usecases/
?       ?   ??? AddModelUseCase.h/cpp
?       ?   ??? ArrangeModelsUseCase.h/cpp
?       ?   ??? AutoOrientUseCase.h/cpp
?       ?   ??? ExportToSlicerUseCase.h/cpp
?       ??? interfaces/
?           ??? IStlFileLoader.h
?           ??? IModelRenderer.h
??? infrastructure/
?   ??? VtkModelRenderer.h/cpp
?   ??? VtkStlFileLoader.h/cpp
?   ??? MarcDllAdapter.h/cpp
?   ??? JsonConfigRepository.h/cpp
??? presentation/
?   ??? MainWindow.h/cpp
?   ??? MainWindowViewModel.h/cpp
?   ??? ModelListWidget.h/cpp
?   ??? PropertiesPanel.h/cpp
?   ??? Viewport3DWidget.h/cpp
??? tests/
?   ??? domain/
?   ??? usecases/
?   ??? integration/
??? main.cpp
```

---

## 9. SUMMARY

### 9.1 What Gets Fixed
? **Separation of Concerns:** UI, business logic, and infrastructure cleanly separated  
? **Testability:** Domain logic testable without Qt or VTK  
? **Maintainability:** Changes to UI don't affect DLL integration  
? **Flexibility:** Can swap VTK for QtQuick3D without rewriting core logic  
? **Industrial UI:** GUI matches Cura/Slic3r/Magics standards  

### 9.2 What Stays the Same
? **DLL Interface:** `MarcAPIInterface.h` unchanged  
? **Functionality:** All existing features preserved  
? **Build System:** CMake, vcpkg, same dependencies  

### 9.3 Long-Term Vision
- **Year 1:** Complete refactoring (6 weeks)
- **Year 2:** Add advanced features (collision detection, support generation)
- **Year 3:** Migrate to QtQuick3D, modernize UI
- **Year 4+:** Possibly open-source core library (sans DLL integration)

---

**This architecture positions MarcSLM as a professional-grade industrial tool, ready for long-term evolution while maintaining stability of the slicer integration.**
