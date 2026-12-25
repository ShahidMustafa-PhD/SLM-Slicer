# MarcSLM Developer Quick Reference

## ?? Quick Commands

### Build & Run
```bash
cd C:\Projects\DMLSV_Qt_V2.2_vtk\build
cmake ..
ninja
.\MarcSLM\MarcSLM.exe
```

### Clean Build
```bash
ninja clean
cmake ..
ninja
```

### Run Tests (Future)
```bash
ctest --output-on-failure
```

---

## ?? Project Structure

```
C:\Projects\DMLSV_Qt_V2.2_vtk\
?? core/                        # Domain + Application layers
?   ?? domain/                  # Pure business logic (no Qt/VTK)
?   ?   ?? Model.h/cpp          # 3D model entity
?   ?   ?? BuildPlate.h/cpp     # Model collection
?   ?   ?? Transform.h          # Position + orientation
?   ?   ?? BoundingBox.h        # AABB calculations
?   ?? application/
?   ?   ?? interfaces/          # Abstractions (DIP)
?   ?   ?   ?? IStlFileLoader.h
?   ?   ?   ?? IModelRenderer.h
?   ?   ?? usecases/            # Business workflows
?   ?   ?   ?? AddModelUseCase.h/cpp
?   ?   ?? Result.h             # Success/error type
?   ?? CMakeLists.txt
?
?? infrastructure/              # External library adapters
?   ?? VtkStlFileLoader.h/cpp   # VTK STL loading
?   ?? VtkModelRenderer.h/cpp   # VTK rendering
?   ?? MarcDllAdapter.h/cpp     # DLL integration
?   ?? CMakeLists.txt
?
?? presentation/                # Qt UI layer
?   ?? MainWindowViewModel.h/cpp  # Business logic coordinator
?   ?? ModelListWidget.h/cpp      # Left panel (models)
?   ?? PropertiesPanel.h/cpp      # Right panel (properties)
?   ?? CMakeLists.txt
?
?? marc_qtsrc/                  # Main application
?   ?? mainwindow_refactored.cpp  # Integrated MainWindow
?   ?? mainwindow.h
?   ?? StlViewer.h/cpp           # Legacy VTK viewer
?   ?? ...
?
?? tests/                       # Unit tests
?   ?? domain/
?   ?   ?? TransformTests.cpp
?   ?   ?? BoundingBoxTests.cpp
?   ?   ?? ModelTests.cpp
?   ?   ?? BuildPlateTests.cpp
?   ?? CMakeLists.txt
?
?? docs/                        # Documentation
    ?? ARCHITECTURE.md
    ?? ROADMAP.md
    ?? PHASE5_6_COMPLETE.md
    ?? QUICK_REFERENCE.md (this file)
```

---

## ??? Architecture Layers

### **1. Domain Layer** (Pure C++)
- **Zero dependencies** on Qt, VTK, or external libraries
- **Business entities**: Model, BuildPlate, Transform, BoundingBox
- **Business rules**: Collision detection, build volume validation

### **2. Application Layer** (Interfaces + Use Cases)
- **Interfaces**: Define contracts for infrastructure services
- **Use Cases**: Orchestrate business workflows (AddModel, ExportToSlicer)
- **Result**: Type-safe success/error handling

### **3. Infrastructure Layer** (Adapters)
- **VTK Adapters**: STL loading, 3D rendering
- **DLL Adapter**: Isolate external slicer DLL
- **Implements**: Application layer interfaces

### **4. Presentation Layer** (Qt UI)
- **ViewModel**: Mediates between UI and business logic
- **Widgets**: ModelListWidget, PropertiesPanel
- **Signals/Slots**: Reactive UI updates

---

## ?? Key Classes

### **Domain**

#### `Model`
```cpp
Model model("path/to/file.stl", id);
model.setTransform(Transform(x, y, z, roll, pitch, yaw));
model.setBounds(BoundingBox(...));
model.setTriangleCount(1000);
model.setVolume(500.0);

BoundingBox world = model.worldBounds();
bool collides = model.collidesWith(otherModel);
```

#### `BuildPlate`
```cpp
BuildPlate plate(radius, height);
plate.addModel(model);
plate.removeModel(modelId);
plate.clear();

bool inside = plate.isInsideBuildVolume(model);
bool hasCollisions = plate.hasCollisions();
auto collisions = plate.detectCollisions();
```

### **Application**

#### `AddModelUseCase`
```cpp
AddModelUseCase useCase(stlLoader, buildPlate, renderer);
useCase.setProgressCallback([](const std::string& msg) {
    qDebug() << QString::fromStdString(msg);
});

Result result = useCase.execute("model.stl");
if (result.isError()) {
    qWarning() << result.errorMessage();
}
```

### **Infrastructure**

#### `VtkStlFileLoader`
```cpp
VtkStlFileLoader loader;
std::unique_ptr<MeshData> data = loader.load("model.stl");

// data->bounds, data->triangleCount, data->volume
// data->nativeData = vtkPolyData*
```

#### `MarcDllAdapter`
```cpp
MarcDllAdapter adapter;
adapter.initialize(radius, height, spacing);
adapter.setModels(models);
adapter.setConfig(configPath);
adapter.updateModel();
adapter.exportSlmFile();
adapter.cleanup();
```

### **Presentation**

#### `MainWindowViewModel`
```cpp
MainWindowViewModel viewModel(buildPlate, stlLoader, renderer, dllAdapter);

connect(&viewModel, &MainWindowViewModel::modelAdded,
        this, &MainWindow::onModelAdded);

viewModel.addModel("model.stl");
viewModel.removeModel(modelId);
viewModel.sliceModels();
```

---

## ?? UI Styling (Nord Theme)

### **Colors**
```cpp
// Dark theme
QString background = "#2E3440";  // Main background
QString panel = "#3B4252";       // Panels
QString border = "#4C566A";      // Borders
QString accent = "#5E81AC";      // Accent (blue)
QString hover = "#81A1C1";       // Hover state
QString text = "#ECEFF4";        // Text

// Apply to widget
widget->setStyleSheet(QString(
    "QWidget { background-color: %1; color: %2; }"
).arg(background, text));
```

### **Fonts**
```cpp
QFont headerFont;
headerFont.setPointSize(12);
headerFont.setBold(true);

QFont bodyFont;
bodyFont.setPointSize(10);
```

---

## ?? Common Issues & Solutions

### **Issue 1: Application crashes on launch**

**Cause**: ViewModel created after widgets that depend on it.

**Solution**: Ensure initialization order:
```cpp
// 1. Create domain
m_buildPlate = new BuildPlate(...);

// 2. Create infrastructure
m_stlLoader = new VtkStlFileLoader();
m_modelRenderer = new VtkModelRenderer(renderer);
m_dllAdapter = new MarcDllAdapter();

// 3. Create ViewModel BEFORE widgets
m_viewModel = new MainWindowViewModel(...);

// 4. NOW create widgets
m_modelListWidget = new ModelListWidget(m_viewModel);
m_propertiesPanel = new PropertiesPanel(m_viewModel);
```

### **Issue 2: Signal connection fails (overloaded signals)**

**Cause**: Multiple overloads of same signal name.

**Solution**: Use `static_cast`:
```cpp
connect(widget, 
        static_cast<void (WidgetClass::*)()>(&WidgetClass::signal),
        receiver, &ReceiverClass::slot);
```

### **Issue 3: Models don't render**

**Cause**: VtkModelRenderer not connected to actual viewport renderer.

**Solution**: Extract renderer from StlViewer:
```cpp
// Add to StlViewer.h:
vtkRenderer* getRenderer() const { return m_renderer; }

// In MainWindow:
vtkRenderer* renderer = m_stlViewer->getRenderer();
m_modelRenderer = new VtkModelRenderer(renderer);
```

---

## ?? Signal/Slot Patterns

### **ViewModel ? UI**
```cpp
// In MainWindow:
connect(m_viewModel, &MainWindowViewModel::modelAdded,
        this, [this](int id, const QString& name) {
            appendLog(QString("Model added: %1").arg(name));
        });

connect(m_viewModel, &MainWindowViewModel::errorOccurred,
        this, [this](const QString& error) {
            QMessageBox::critical(this, "Error", error);
        });
```

### **UI ? ViewModel**
```cpp
// In MainWindow:
connect(m_addButton, &QPushButton::clicked, [this]() {
    QString file = QFileDialog::getOpenFileName(...);
    m_viewModel->addModel(file);
});
```

### **Widget ? Widget**
```cpp
// In MainWindow:
connect(m_modelListWidget, &ModelListWidget::modelSelected,
        m_propertiesPanel, &PropertiesPanel::onModelSelected);
```

---

## ?? Testing Patterns

### **Domain Tests** (No Dependencies)
```cpp
TEST(ModelTest, AddTransform) {
    Model model("test.stl");
    Transform t(10, 20, 30, 0, 0, 0);
    
    model.setTransform(t);
    
    EXPECT_EQ(model.transform(), t);
}
```

### **Use Case Tests** (Mock Infrastructure)
```cpp
class MockStlLoader : public IStlFileLoader {
    std::unique_ptr<MeshData> load(const std::string& path) override {
        auto data = std::make_unique<MeshData>();
        data->triangleCount = 100;
        return data;
    }
};

TEST(AddModelUseCaseTest, LoadsModel) {
    MockStlLoader loader;
    BuildPlate plate(100, 200);
    MockRenderer renderer;
    
    AddModelUseCase useCase(&loader, &plate, &renderer);
    auto result = useCase.execute("test.stl");
    
    EXPECT_TRUE(result.isSuccess());
    EXPECT_EQ(plate.modelCount(), 1);
}
```

---

## ?? Dependencies

### **Required Libraries**
- Qt6 (Core, Widgets, Concurrent, Svg, SvgWidgets, Xml)
- VTK 9.x (CommonCore, IOGeometry, FiltersSources, RenderingCore, RenderingOpenGL2, InteractionStyle, GUISupportQt, RenderingAnnotation)
- GoogleTest (for unit tests - optional)

### **Build Tools**
- CMake 3.16+
- Ninja
- MSVC 2019+ (or compatible C++17 compiler)

---

## ?? Common Workflows

### **Add a New Use Case**

1. **Create interface** (if needed) in `core/application/interfaces/`
2. **Implement use case** in `core/application/usecases/`
3. **Add to ViewModel** in `presentation/MainWindowViewModel.cpp`
4. **Connect to UI** in `marc_qtsrc/mainwindow_refactored.cpp`
5. **Write tests** in `tests/application/`

### **Add a New Widget**

1. **Create widget** in `presentation/` (`.h` and `.cpp`)
2. **Update CMakeLists.txt** to include new files
3. **Add to MainWindow** in `setupUI()`
4. **Connect signals** in `connectNewArchitectureSignals()`
5. **Apply styling** in `applyIndustrialStyle()`

### **Add a New Domain Entity**

1. **Create header** in `core/domain/` (pure C++, no Qt)
2. **Implement** in corresponding `.cpp` file
3. **Write unit tests** in `tests/domain/`
4. **Update use cases** that interact with entity
5. **Update ViewModel** if UI needs to access it

---

## ?? Coding Standards

### **Naming Conventions**
- Classes: `PascalCase` (e.g., `BuildPlate`)
- Methods: `camelCase` (e.g., `addModel()`)
- Member variables: `m_camelCase` (e.g., `m_buildPlate`)
- Constants: `UPPER_SNAKE_CASE` (e.g., `MAX_MODELS`)

### **File Organization**
- One class per file
- Header guards or `#pragma once`
- Forward declarations where possible
- Include what you use

### **Comments**
- Doxygen-style for public APIs
- Explain "why", not "what"
- Update comments when code changes

---

## ?? Performance Tips

1. **Use `const` references** for parameters
2. **Prefer `std::unique_ptr`** over raw pointers
3. **Avoid unnecessary copies** (use move semantics)
4. **Cache expensive calculations** (e.g., world bounds)
5. **Use signals sparingly** (they have overhead)

---

## ?? Further Reading

- `docs/ARCHITECTURE.md` - Detailed architectural design
- `docs/INTEGRATION_GUIDE.md` - Migration guide
- `docs/PHASE5_6_COMPLETE.md` - Implementation details
- Qt6 Documentation: https://doc.qt.io/qt-6/
- VTK Documentation: https://vtk.org/documentation/

---

**Happy Coding! ??**
