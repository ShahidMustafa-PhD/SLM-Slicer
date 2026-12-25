# Quick Start Guide - New Architecture

## ?? Launch the Application

### Build & Run
```bash
cd C:\Projects\DMLSV_Qt_V2.2_vtk\build
cmake ..
ninja
.\MarcSLM\MarcSLM.exe
```

---

## ?? Basic Workflow

### 1. Add Models

**UI Path**: Left Panel ? Click **[? Add]** button

**What Happens**:
- File dialog opens
- Select one or more STL files
- Models appear in list
- Log shows "Loading model..." messages

**Architecture Flow**:
```
User Click
  ? ModelListWidget::addModelRequested signal
  ? MainWindow::onAddModelRequested()
  ? MainWindowViewModel::addModel(filePath)
  ? AddModelUseCase::execute()
  ? VtkStlFileLoader::load()
  ? BuildPlate::addModel()
  ? ModelListWidget updated
```

---

### 2. Select Model

**UI Path**: Left Panel ? Click on model name

**What Happens**:
- Model highlights in list
- Properties Panel (right) shows model info
- Transform controls become enabled

**Architecture Flow**:
```
User Click
  ? ModelListWidget::modelSelected signal
  ? PropertiesPanel::onModelSelected(modelId)
  ? PropertiesPanel queries ViewModel for transform
  ? PropertiesPanel updates spinboxes
```

---

### 3. Edit Transform

**UI Path**: Right Panel ? Change X/Y/Z or Roll/Pitch/Yaw values

**What Happens**:
- Spinbox value changes
- Domain Model updated
- (VTK update pending full integration)

**Architecture Flow**:
```
User Edit Spinbox
  ? PropertiesPanel::onTransformSpinBoxChanged()
  ? MainWindowViewModel::updateModelTransform(id, transform)
  ? Model::setTransform(transform)
  ? transformChanged signal emitted
  ? VtkModelRenderer::updateModelTransform() (when connected)
```

---

### 4. Load Configuration

**UI Path**: Top Ribbon ? Click **[?? Add Configs]**

**What Happens**:
- File dialog opens
- Select JSON config file
- Config path stored in ViewModel
- Log shows confirmation

**Code**:
```cpp
void MainWindow::LoadbuildConfigurations() {
    QString fileName = QFileDialog::getOpenFileName(...);
    m_viewModel->setConfigPath(fileName);  // NEW
}
```

---

### 5. Slice Models

**UI Path**: Top Ribbon ? Click **[?? Slice]**

**Prerequisites**:
- ? At least one model loaded
- ? Configuration file selected

**What Happens**:
- Progress bar appears
- ViewModel validates inputs
- DLL is initialized
- Models sent to DLL
- Config applied
- SLM file exported
- Success message displayed

**Architecture Flow**:
```
User Click [Slice]
  ? MainWindow::onSliceRequested()
  ? MainWindowViewModel::sliceModels()
       ?? MarcDllAdapter::initialize()
       ?? MarcDllAdapter::setModels(models)
       ?? MarcDllAdapter::setConfig(configPath)
       ?? MarcDllAdapter::updateModel()
       ?? MarcDllAdapter::exportSlmFile()
  ? slicingCompleted signal
  ? MainWindow::onSlicingCompleted()
  ? Success message box
```

---

## ?? UI Overview

### Industrial 3-Panel Layout

```
??????????????????????????????????????????????????????
? Ribbon: [Settings][Add Configs][Slice][Show Hatches] ?
??????????????????????????????????????????????????????
? Models   ?  3D Viewport        ?  Properties       ?
?          ?                     ?                   ?
? ? model1 ?                     ?  Transform        ?
? ? model2 ?   [3D View]         ?  X: [...]mm       ?
? ? model3 ?                     ?  Y: [...]mm       ?
?          ?                     ?  Z: [...]mm       ?
? [Add]    ?                     ?  Roll: [...]°     ?
? [Remove] ?                     ?  Pitch: [...]°    ?
? [Clear]  ?                     ?  Yaw: [...]°      ?
?          ?                     ?                   ?
? Models:3 ?                     ?  [Auto-Orient]    ?
?          ?                     ?  [Reset]          ?
??????????????????????????????????????????????????????
?                                ?  Log              ?
?                                ?  - messages       ?
??????????????????????????????????????????????????????
```

**Color Scheme**: Nord Dark Theme
- Background: Dark blue-gray (#2E3440)
- Accent: Blue (#5E81AC)
- Text: Off-white (#ECEFF4)

---

## ?? Configuration

### Build Config JSON Example

```json
{
  "buildPlateRadius": 100.0,
  "buildHeight": 200.0,
  "layerThickness": 0.03,
  "laserPower": 200,
  "scanSpeed": 1200
}
```

**Location**: Select via **[?? Add Configs]** button

---

## ?? Architecture Highlights

### Component Layers

```
Presentation Layer (Qt Widgets)
  ?? MainWindow (UI shell)
  ?? MainWindowViewModel (business logic coordinator)
  ?? ModelListWidget (left panel)
  ?? PropertiesPanel (right panel)
       ? Signals/Slots
       
Application Layer (Use Cases)
  ?? AddModelUseCase
  ?? ExportToSlicerUseCase (future)
       ? Interfaces
       
Infrastructure Layer (Services)
  ?? VtkStlFileLoader (STL loading)
  ?? VtkModelRenderer (VTK rendering)
  ?? MarcDllAdapter (DLL integration)
       ? Domain Objects
       
Domain Layer (Business Logic)
  ?? BuildPlate (model collection)
  ?? Model (3D model entity)
  ?? Transform (position + orientation)
```

### Data Flow

```
STL File
  ? (IStlFileLoader)
MeshData
  ? (AddModelUseCase)
Model (domain)
  ? (BuildPlate)
Stored in memory
  ? (MarcDllAdapter)
GuiDataArray (DLL format)
  ? (MARC API)
SLM Output File
```

---

## ?? Troubleshooting

### Issue: Models don't render in viewport

**Cause**: VTK integration not fully connected yet.

**Status**: Known limitation, planned for next phase.

**Workaround**: Models still load into BuildPlate and can be sliced.

---

### Issue: Transform changes don't update viewport

**Cause**: VtkModelRenderer not synced with domain Model.

**Fix**: 
```cpp
// Add this connection in MainWindow::connectNewArchitectureSignals():
connect(m_propertiesPanel, &PropertiesPanel::transformUpdated,
        [this](int modelId, const Transform& transform) {
            // Update renderer
            int actorId = getActorId(modelId);
            m_modelRenderer->updateModelTransform(actorId, transform);
            m_modelRenderer->render();
        });
```

---

### Issue: Slicing fails with "No configuration"

**Solution**: 
1. Click **[?? Add Configs]**
2. Select a valid JSON file
3. Try slicing again

---

## ?? Documentation

- **Architecture Design**: `docs/ARCHITECTURE.md`
- **Integration Guide**: `docs/INTEGRATION_GUIDE.md`
- **Phase 4 Summary**: `docs/PHASE4_COMPLETION.md`
- **Code Examples**: `docs/IntegrationExample.cpp`

---

## ? Verification Checklist

After launching:

- [ ] Application window opens
- [ ] Left panel (ModelListWidget) visible with dark theme
- [ ] Right panel (PropertiesPanel) visible and disabled
- [ ] Center viewport (StlViewer) visible
- [ ] Log window at bottom-right shows welcome message
- [ ] Ribbon buttons responsive
- [ ] Click [Add] opens file dialog
- [ ] Select STL adds to list
- [ ] Click model in list enables PropertiesPanel
- [ ] Click [?? Add Configs] loads JSON
- [ ] Click [?? Slice] (with models + config) shows progress

---

## ?? Next Steps

1. **Test Slicing**: Add model ? Load config ? Click Slice ? Verify output
2. **Explore UI**: Try all buttons, panels, and controls
3. **Check Logs**: Review messages in log window
4. **Report Issues**: Document any unexpected behavior
5. **Plan Enhancements**: Review `docs/ROADMAP.md` for future features

---

**Welcome to the new industrial-grade architecture! ??**
