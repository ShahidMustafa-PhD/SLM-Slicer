# MarcSLM — Industrial DMLS / LPBF Build Processor & Machine Control Suite

![Platform](https://img.shields.io/badge/Platform-Windows%2010%2F11%20x64-0078D4)
![Standard](https://img.shields.io/badge/C%2B%2B-17%20(MSVC)-68217A)
![GUI](https://img.shields.io/badge/Qt-6.9.3%20HiDPI-41CD52)
![3D%20Engine](https://img.shields.io/badge/VTK-9.5%20Static%20%7C%20OpenGL%203.3%20Core-0EA5E9)
![Suite%20Version](https://img.shields.io/badge/Suite-v4.1.0%20%7C%20Slicer%20ABI%20v2.2-F97316)

**MarcSLM** is an end-to-end **Direct Metal Laser Sintering (DMLS) / Selective Laser Melting (SLM / LPBF)** desktop software suite unifying **3D CAD build-plate preparation, multi-format slicing, 3D support generation, 22-segment thermal laser exposure modeling, physically-timed 3D laser-melting simulation, and real-time SCANLAB RTC5 + OPC UA machine execution** in a single cohesive Windows x64 package.

Engineered with a strict Clean Architecture core (`core/` $\leftarrow$ `infrastructure/` $\leftarrow$ `presentation/`) and an **out-of-process companion machine host** (`MarcSLM.exe` $\leftrightarrow$ `MarcSLM_Launcher.exe` + `MarcControl.dll`), MarcSLM delivers studio-grade 3D CAD ergonomics while isolating active laser builds from heavy 3D slicing workloads.

---

## Table of Contents
- [Visual Showcase](#visual-showcase)
  - [GUI Workflow Gallery](#gui-workflow-gallery)
  - [Native Vector-Sharp DMLS Layer Scan Patterns (SVG)](#native-vector-sharp-dmls-layer-scan-patterns-svg)
- [System Architecture & Process Isolation](#system-architecture--process-isolation)
- [Core Engineering Capabilities](#core-engineering-capabilities)
  - [1. Multi-Format 3D Mesh Ingestion & 5×5 Interconversion (ABI v2.2)](#1-multi-format-3d-mesh-ingestion--55-interconversion-abi-v22)
  - [2. DMLS Scan-Pattern Engine & 3D Support Architecture](#2-dmls-scan-pattern-engine--3d-support-architecture)
  - [3. 22-Segment Thermal Laser Styles & Multi-Part DoE Experimentation](#3-22-segment-thermal-laser-styles--multi-part-doe-experimentation)
  - [4. High-Zoom 2D SVG Vector Inspector & 2D-to-3D Wireframe Reconstruction](#4-high-zoom-2d-svg-vector-inspector--2d-to-3d-wireframe-reconstruction)
  - [5. Self-Contained `.marc` v2 Binary Build Specification (CRC32 + O(1) Layer Index)](#5-self-contained-marc-v2-binary-build-specification-crc32--o1-layer-index)
  - [6. Hardware-Isolated 3D Thermal Melting Simulator & Live RTC5 / OPC UA Control](#6-hardware-isolated-3d-thermal-melting-simulator--live-rtc5--opc-ua-control)
- [Performance Engineering & Benchmark Template](#performance-engineering--benchmark-template)
- [Repository Layout](#repository-layout)
- [Build, Test & Self-Contained Deployment](#build-test--self-contained-deployment)
- [Keyboard Shortcuts](#keyboard-shortcuts)
- [Documentation & User Guides](#documentation--user-guides)
- [License & Attribution](#license--attribution)

---

## Visual Showcase

> *Maintainer note:* Drop captured PNG screenshots into [`docs/media/gui/`](docs/media/gui/) and representative sliced `.svg` layers into [`docs/media/layers/`](docs/media/layers/) following [`docs/media/MEDIA_CHECKLIST.md`](docs/media/MEDIA_CHECKLIST.md).

### GUI Workflow Gallery

| Build-Plate Preparation & Industrial Ribbon | 22-Segment Laser Styles & Per-Part DoE Overrides |
| :---: | :---: |
| <img src="docs/media/gui/01_slicer_build_plate_ribbon.png" alt="MarcSLM Build Plate & Industrial Top Ribbon" width="100%"/> | <img src="docs/media/gui/02_global_and_per_part_laser_settings.png" alt="Global & Per-Part 22-Segment Laser Settings" width="100%"/> |
| *Circular DMLS build plate (Static VTK 9.5), green/blue selection contrast, aligned 3D supports, and 7-tab Top Ribbon (`Midnight Precision Dark`).* | *Graphical 89-parameter DMLS editor + 22 thermal scan styles (`buildStyles`) with live Volumetric Energy Density ($\text{J/mm}^3$) & RTC5 galvo delays.* |

| ABI v2.2 5×5 Mesh Interconversion & Export | 2D/3D Scan-Vector Layer Preview & Animation |
| :---: | :---: |
| <img src="docs/media/gui/03_mesh_interconversion_v22.png" alt="5x5 Mesh Interconversion Dialog" width="100%"/> | <img src="docs/media/gui/04_layer_preview_2d_3d_wireframe.png" alt="2D SVG Scan Vector & 3D Wireframe Layer Preview" width="100%"/> |
| *Atomic conversion & build-plate part export across `STL`, `OBJ`, `AMF`, `3MF`, and `POV-Ray` with live stage progress and structured diagnostics.* | *500×+ vector-crisp 2D laser scan canvas paired with containment-depth 2D-to-3D VTK outer-perimeter wireframe reconstruction and `Animate 3D`.* |

| Machine Control — 3D Laser-Melting Simulation | Machine Control — Live SCANLAB RTC5 & OPC UA HMI |
| :---: | :---: |
| <img src="docs/media/gui/05_machine_control_3d_thermal_sim.png" alt="OpenGL 3.3 Core 3D Laser-Melting Simulation" width="100%"/> | <img src="docs/media/gui/06_machine_control_live_rtc5_opcua.png" alt="Live SCANLAB RTC5 & OPC UA Machine Control" width="100%"/> |
| *OpenGL 3.3 Core `SimViewport3D`: growing 3D sintered strata (`128 MB` VRAM budget), active glowing laser spot + hot wake, and live VED telemetry HUD.* | *Dedicated machine HMI featuring pinned `EMERGENCY STOP`, 0 W fiber-laser pilot scanner diagnostics, and OPC UA PLC cylinder/recoater telemetry.* |

### Native Vector-Sharp DMLS Layer Scan Patterns (SVG)

| Checkerboard Islands & Multi-Loop Contours | Downskin Overhangs & 3D Support Cross-Sections | Multi-Part Gas-Flow-Ordered Exposure |
| :---: | :---: | :---: |
| <img src="docs/media/layers/layer_checkerboard_islands.svg" alt="Checkerboard Islands Sliced Layer SVG" width="100%"/> | <img src="docs/media/layers/layer_overhang_and_supports.svg" alt="Overhang and 3D Support Sliced Layer SVG" width="100%"/> | <img src="docs/media/layers/layer_stripes_or_multiparts.svg" alt="Multi-Part Gas-Flow Sliced Layer SVG" width="100%"/> |
| *Alternating $90^\circ$ checkerboard islands with $67^\circ$ inter-layer rotation and XY seam shifting.* | *Differentiated thermal exposure segments for downskin overhangs, support borders, and support hatches.* | *Shielding-gas-ordered (`-Y -> +Y`) exposure preventing spatter/plume condensate redeposition.* |

---

## System Architecture & Process Isolation

MarcSLM enforces strict **compile-time architectural layering** inside the Slicer alongside **OS-level process isolation** between 3D build preparation and real-time machine control:

```mermaid
flowchart LR
    subgraph SlicerProc["MarcSLM.exe (3D Build Processor & Slicer)"]
        direction TB
        Pres["presentation/<br/>Qt 6.9 Top Ribbon, ThemeManager,<br/>QUndoStack, Dialogs, 2D SVG Canvas"]
        Infra["infrastructure/<br/>Static VTK 9.5 Viewport, MarcApiService (ABI v2.2),<br/>SupportPreviewController, PreviewProxyCache,<br/>SuitePaths, MachineControlBridge"]
        Core["core/ (Pure C++17 — Zero Qt / Zero VTK)<br/>TransformMath, 89-Key + 22-Style BuildConfig,<br/>MarcMeshIoContract, SvgLayerParser & PerimeterExtractor"]
        Dll["libmarcapi.dll (C-ABI v2.2)<br/>5x5 Mesh Engine, 3D Supports,<br/>DMLS Hatching & .marc v2 Writer"]

        Pres --> Infra --> Core
        Infra -- "extern 'C' ABI v2.2<br/>(cross-CRT free_*)" --> Dll
    end

    subgraph MachineProc["MarcSLM_Launcher.exe + MarcControl.dll (Machine Control & 3D Sim)"]
        direction TB
        Host["MarcSLM_Launcher.exe<br/>Executable-Relative DLL Host"]
        CtrlUI["MarcControl.dll<br/>Industrial Ribbon HMI, ProjectManager,<br/>Single-Instance Guard & Active-Build Close Guard"]
        Sim["Hardware-Isolated 3D Simulator<br/>OpenGL 3.3 Core SimViewport3D (128 MB VBO Cap)<br/>+ 2-Layer Lookahead SimPlaybackController"]
        HW["Live Hardware Supervision<br/>Thread-Affinitized RTC5DLLManager (RTC5DLLx64.dll)<br/>+ open62541 OPC UA PLC Handshake"]

        Host --> CtrlUI
        CtrlUI --> Sim
        CtrlUI --> HW
    end

    Infra <== "QLocalServer / QLocalSocket JSON IPC<br/>(< 15 ms Window Switch + .marc v2 & JSONC Handoff)" ==> CtrlUI
```

### Why Out-of-Process Machine Isolation Matters
1. **Zero Event-Loop or OpenGL Context Contention:** Heavy 3D mesh triangulation, background slicing, or VTK camera orbiting in `MarcSLM.exe` never competes with `MarcControl.dll`'s OpenGL 3.3 Core 4× MSAA simulation clock, SCANLAB RTC5 command-list streaming, or operator `EMERGENCY STOP` responsiveness.
2. **Fault & Lifecycle Independence:** `MarcSLM_Launcher.exe` is spawned detached (`QProcess::startDetached`). Closing the Slicer **never** terminates an active laser build, while closing Machine Control triggers an active-process safety check and deterministically returns **100% of its RAM and GPU buffers** to Windows (eliminating unsafe in-process `FreeLibrary` teardown on Qt/OpenGL/hardware DLLs).
3. **Single-Instance Hardware Guard:** Launching Machine Control when already running (from Slicer, Desktop shortcut, or `.marc` file association) forwards the focus and slice-handoff payload over `MarcSLM_MachineControl_IPC_v1` in `< 15 ms`, preventing duplicate processes from contending over the physical RTC5 board.
4. **Read-Only `Program Files` vs. Writable Workspace Separation:** `SuitePaths` keeps all binaries and firmware read-only under `bin/` while routing generated `.marc` builds, SVG layers, configs, and projects to `%USERPROFILE%\Documents\MarcSLM\`.

---

## Core Engineering Capabilities

### 1. Multi-Format 3D Mesh Ingestion & 5×5 Interconversion (ABI v2.2)
- **Five Native AM/CAD Formats:** Import, drag-and-drop, orient, slice, and interconvert across **`STL`** (Binary & ASCII), **`OBJ`** (Wavefront), **`AMF`** (ISO/ASTM 52915 XML & ZIP-compressed), **`3MF`** (Core OPC packages with build-item transforms & units), and **`POV-Ray`** (explicit `mesh` / `mesh2` geometry, `.pov` / `.inc`).
- **Magic-Byte Format Sniffing & Bit-Exact Preview Proxies:** Incoming files are inspected via `detect_mesh_format()` (catching misnamed extensions automatically). Non-STL or custom-scaled formats generate session-scoped binary preview proxies (`PreviewProxyCache`) *without* premature centering or Z-shifting, guaranteeing sub-micron bounding-box and rotation-pivot parity between VTK and the slicer DLL while submitting canonical source paths directly through `set_models_v3()`.
- **Per-Part Unit & Handedness Controls:** Per-model `unit_scale_override` (`Auto`, `mm`, `cm`, `m`, `inch = 25.4`, or custom multiplier) and POV-Ray coordinate conversion (`MARC_POV_AXIS_PRESERVE_XYZ` vs. `MARC_POV_AXIS_LH_YUP_TO_RH_ZUP` with triangle-winding flip).
- **Standalone & Build-Plate Export (`File -> Mesh Interconversion`):** Convert disk files directly (`convert_mesh_file`) or export any placed build-plate part (`export_loaded_model`) with optional baked world transforms (`MARC_CONV_FLAG_APPLY_WORLD_TRAFO`), topology repair, live stage progress (`Sniffing` $\rightarrow$ `Finalizing`), cooperative cancellation, and cross-CRT RAII memory cleanup.

### 2. DMLS Scan-Pattern Engine & 3D Support Architecture
- **Industrial Scan Strategies (`scan_strategy`):**
  - `checkerboard` (configurable island width/height, $90^\circ$ cell hatch alternation, positive inter-island overlap, and per-layer XY grid shifting to stagger vertical seams)
  - `stripes` (configurable band width & stripe overlap), `meander`, `unidirectional`, and `concentric`
  - Independent **Upskin** (`scan_upskin_strategy`) and **Downskin** (`scan_downskin_strategy`) overrides, **$67^\circ$ quasi-isotropic per-layer hatch rotation**, and **`gas_flow`** ($-Y \rightarrow +Y$), `checkerboard_2pass`, `randomized`, or `raster` island exposure ordering.
- **3D Mesh-Based Support Structures (`support_type`):**
  - Five selectable architectures: **`pillar`** (`cylinder`, `square`, or `cross` shafts), **`tree`**, **`block`**, **`contour`**, and **`gusset`**.
  - Full metallurgical interface tuning: critical overhang angle, downward sharp-edge & local-minima pinning, wall-proximity shaft slimming, conical **breakaway teeth** (`support_tip_diameter`, `support_tip_height`, `support_tooth_penetration`), flared build-plate anchor feet, and controlled 2D melt-pool overlap.
  - **Responsive Non-Blocking 3D VTK Preview:** Background debounced generation (`SupportPreviewController`) with monotonic `transformEpoch` stale-result discard, non-pickable subordinate support actors, and Translucent / Solid Metallic / Wireframe viewport shading.

### 3. 22-Segment Thermal Laser Styles & Multi-Part DoE Experimentation
- **Full-Schema Graphical Settings (`89` Scalar Keys + `22` Laser Build Styles):** Zero hidden JSON keys—every machine safety ceiling (`machine_limits.*`), optical parameter, contour offset, support dimension, and scan-pattern control is exposed with typed spinboxes, units, ranges, search filtering, and group/global reset.
- **22 Canonical Thermal Exposure Segments (`buildStyles` IDs `1..22`):** Dedicated laser power ($\text{W}$), mark speed ($\text{mm/s}$), focal offset ($\text{mm}$), hatch pitch ($\text{mm}$), pulsed point distance/delay/exposure, jump speed, and **SCANLAB RTC5 galvo microsecond delays** (`jumpDelay`, `markDelay`, `polygonDelay`) across Core Volume/Overhang Contours, Hollow Shell 1 & 2 Contours/Hatches, Core Normal/Overhang/Contour Hatches, Support Contours/Hatches, Point Sequences, and External Supports.
- **Live Energy Density Physics & Safety Validation:** Real-time calculation of Volumetric Energy Density:
  $$\text{VED} = \frac{P_{\text{laser}}}{v_{\text{mark}} \cdot h_{\text{hatch}} \cdot t_{\text{layer}}} \quad \left[\text{J/mm}^3\right]$$
  with automatic keyhole/overheating warnings against `machine_limits.max_ved_warn_j_mm3`.
- **Per-Part Design-of-Experiments (DoE) Overrides:** Assign distinct scan strategies, hatch spacings, laser powers/speeds, or support types to individual parts on the same build plate (`Ctrl+P`, copy/paste overrides, custom JSONC profile generation) while strictly locking physical plate-wide parameters such as recoater **`layer_thickness`** (`GlobalLocked`).

### 4. High-Zoom 2D SVG Vector Inspector & 2D-to-3D Wireframe Reconstruction
- **Extreme-Zoom Vector Canvas (`SvgVectorCanvasWidget`):** Inspect individual hatch vectors, skywriting jumps, contour offsets, and island seams at **$10\times\text{–}500\times+$ magnification** without raster blur, featuring logarithmic zoom, pan/zoom preservation across layer scrubbing, previous-layer **Onion-Skin** ghosting, live millimeter cursor readout, and semantic color/group visibility filters.
- **Multi-Part 2D-to-3D Wireframe & `Animate 3D` (`OuterPerimeterExtractor` + `LayerWireframeViewport`):** Streaming `QXmlStreamReader` SVG geometry normalizer with Y-axis CAD alignment, endpoint chaining, and ray-cast containment-depth classification (extracting true exterior silhouettes across multi-island / multi-part plates into a single batched `vtkPolyData` actor with progressive layer-by-layer build animation).

### 5. Self-Contained `.marc` v2 Binary Build Specification (CRC32 + O(1) Layer Index)
Defined in standalone zero-dependency C++17 ([`Machine/io/MarcFormatV2.hpp`](Machine/io/MarcFormatV2.hpp)), every exported `.marc` v2 build package embeds:
- **Fixed `256 B` `MarcHeaderV2`:** Magic `'MARC'`, version `2`, printer/alloy/slicer IDs, locked layer thickness, bed dimensions, shielding gas-flow angle, section offsets, `headerCrc32`, and `fileCrc32`.
- **Build-Plate `PartEntry` Registry (`256 B` each) & Deduplicated `LaserParamRecord` Table (`192 B` each):** Preserves per-part world transforms, AABBs, VED/LED metrics, and microsecond-to-RTC5 `[10 us]` tick conversions directly inside the job file.
- **Per-Layer `LayerHeaderV2` (`48 B`) + `ScanBlockHeader` (`32 B`) Streams:** Compact IEEE-754 `float32` millimeter primitives (`Hatch`, `Polyline`, `Polygon`, `Point`, `Circle`) tagged with `partId`, `paramSetId`, and thermal `GeometryType` (`101..122`), each protected by `layerCrc32`.
- **EOF Random-Access `LayerIndexEntry` Table (`32 B` per layer):** Enables instant **$O(1)$ disk seeking** to any layer in multi-hundred-megabyte builds without scanning preceding layers.

### 6. Hardware-Isolated 3D Thermal Melting Simulator & Live RTC5 / OPC UA Control
- **Hardware-Free 3D Melting Simulation (`SimViewport3D` + `SimPlaybackController`):**
  - Runs on any Windows PC with zero scanner hardware attached.
  - **Two-Tier Memory-Bounded GPU Pipeline:** Tier-1 accumulates completed layers into chunked OpenGL 3.3 Core VBOs (shaded sintered-metal strata or outer-perimeter wireframe) strictly bounded to **`128 MB` VRAM** via automatic stride/simplification budgeting; Tier-2 renders the active melting layer at full vector fidelity with partial-segment interpolation, a fading hot wake, a constant-screen-size laser spot, and animated recoater sweeps.
  - **2-Layer Lookahead Background Streamer:** Streams and pre-compiles `.marc` v2 layers off the UI thread while driving a 60 Hz variable-speed physics clock and live `SimTelemetryHud` (Power, Mark/Jump Speed, Focus, VED, Z-height, and elapsed/simulated build time).
- **Live Machine Execution (`Scanner.cpp` + `opcserverua.cpp`):**
  - **SCANLAB RTC5 Integration:** Process-wide reference-counted `RTC5DLLManager` with strict owner-thread assertions, automatic DSP/FPGA firmware loading (`RTC5Out.out`, `RTC5RBF.rbf`, `RTC5Dat.dat`), 2D correction table selection, single-list command execution, and a dedicated **0 W Fiber-Laser Pilot Square Diagnostics Mode** (acquiring RTC5 Card 1 with zero OPC UA side effects).
  - **Industrial OPC UA & Safety Controls:** `open62541`-powered PLC cylinder, powder-dosing, and recoater handshake supervision, active-build window-close protection, and an always-visible red **`EMERGENCY STOP`** pinned to the top-right of the Machine Control Ribbon.

---

## Performance Engineering & Benchmark Template

### Verified Architectural Performance Invariants
| Subsystem | Architectural Mechanism | Verified Guarantee |
|---|---|---|
| **Core Unit-Test Inner Loop** | `MARC_CORE_ONLY=ON` (`MarcCore` pure C++17, zero Qt/VTK linkage) | Builds & runs all 4 CTest suites in **`< 0.5 s`** |
| **3D Slicer Graphics Linkage** | Static VTK 9.5 enforcement in `CMakeLists.txt` | **`0` external `vtk*.dll`** runtime dependencies |
| **Slicer $\leftrightarrow$ Machine Focus Switch** | Named pipe `QLocalSocket` + Win32 `AllowSetForegroundWindow` | **`< 15 ms`** single-instance window switch; **`0`** duplicate controllers |
| **`.marc` v2 Layer Seeking** | End-of-file 32-byte `LayerIndexEntry` offset table | **$O(1)$** random-access layer seek + per-layer IEEE-802.3 CRC32 verification |
| **3D Thermal Sim GPU Memory** | `SimViewport3D::MAX_TIER1_VRAM_BYTES` & 2-layer lookahead queue | Hard **`128 MB` Tier-1 VRAM ceiling** across 1,500+ layer builds |
| **Machine Control Teardown** | Detached out-of-process `MarcSLM_Launcher.exe` lifecycle | **100% OS RAM & GPU buffer reclamation** immediately on window close |

### Empirical Workload Benchmarks *(Template — Fill From Local Target Workstation)*
> *Note: Per engineering policy, machine-dependent timing numbers are left as `TBD` below until recorded on your reference benchmark workstation.*

| Benchmark Workload | Mesh Triangles | Layer Count ($t_{\text{layer}}$) | Support Preview Time | Full Slice + `.marc` v2 Export | `.marc` v2 File Size | Peak RAM (Slicer / Sim) |
|---|---:|---:|---:|---:|---:|---:|
| Calibration Cube ($20\times20\times20\text{ mm}$, Checkerboard) | *TBD* | *TBD* | *TBD* | *TBD* | *TBD* | *TBD* |
| Aerospace Bracket (`3MF` + Pillar Supports) | *TBD* | *TBD* | *TBD* | *TBD* | *TBD* | *TBD* |
| Multi-Part 6-Sample DoE Plate (Distinct Laser Styles) | *TBD* | *TBD* | *TBD* | *TBD* | *TBD* | *TBD* |

---

## Repository Layout

```text
SLM-Slicer/
├── core/                       # Pure C++17 domain & algorithms (ZERO Qt / ZERO VTK headers)
│   ├── config/                 #   89-key + 22-style DMLS schema, BuildConfig, RFC-safe JSONC stripper
│   ├── domain/                 #   BuildPlate, Model, BoundingBox, Transform entities
│   ├── io/                     #   ABI v2.2 MarcMeshIoContract & pinned ModelSpecV3Batch builder
│   ├── machine/                #   MachineProfile catalog (MarcSLM-200, MarcSLM-280, Virtual Twin)
│   ├── scene/                  #   Quaternion + Extrinsic-XYZ TransformMath (GUI <-> DLL parity)
│   └── svg/                    #   Streaming SvgLayerParser & ray-cast OuterPerimeterExtractor
├── infrastructure/             # VTK 9.5, C-ABI DLL service, OS process & filesystem adapters
│   ├── config/                 #   JsoncConfigReader / writer
│   ├── io/                     #   Session-scoped PreviewProxyCache
│   ├── machine/                #   Out-of-process MachineControlBridge (QLocalServer/QLocalSocket IPC)
│   ├── paths/                  #   SuitePaths (read-only Program Files vs writable Documents\MarcSLM)
│   ├── scene/                  #   BuildPlateScene & async epoch-checked SupportPreviewController
│   ├── vtk/                    #   BuildPlateViewport, 3D TransformGizmoManager, LayerWireframeViewport
│   └── MarcApiService.*        #   Thread-safe ABI v2.2 dynamic loader & cross-CRT RAII adapter
├── presentation/               # Qt 6.9 industrial UI layer
│   ├── commands/               #   QUndoCommand implementations (Add, Remove, Transform, Configs)
│   ├── resources/              #   ribbon_icons.qrc + 30 multi-color 2-tone HiDPI SVG icons
│   ├── theme/                  #   ThemeManager (Midnight Precision Dark & Brushed Silver Light)
│   └── widgets/                #   IndustrialRibbonBar, GlobalSettingsDialog, PartConfigDialog,
│                               #   LaserScanStylesWidget, MeshInterconversionDialog, LayerPreviewWindow
├── marc_qtsrc/                 # Application entry (Main.cpp, MainWindow) & MarcAPIInterface.h (v2.2)
├── Machine/                    # Integrated Machine Control & 3D Melting Simulator submodule
│   ├── launcher/               #   MarcSLM_Launcher.exe, MarcControlEntry, MainWindow, SimViewport3D
│   ├── controllers/            #   Process, Scanner, OPC UA, SimPlayback & LayerCompiler controllers
│   ├── io/                     #   MarcFormatV2.hpp/.cpp, streaming reader, CRC32 validator, RTC blocks
│   ├── scanner/                #   Thread-affinitized SCANLAB RTC5 driver wrapper (Scanner.cpp)
│   ├── opcserver/              #   open62541 OPC UA client/server integration
│   └── RTC5 Files/             #   SCANLAB RTC5 import libraries, explicit loader & DSP/FPGA firmware
├── tests/                      # CTest unit-test suites (TransformMath, BuildConfig, SvgLayer, MeshIo)
├── installer/                  # CMake runtime deployment module & Inno Setup 6 script (MarcSLM_Suite.iss)
├── scripts/                    # build.cmd, verify_install.ps1 (dumpbin PE audit), package_installer.ps1
└── docs/                       # Architecture, User Guide, and GitHub showcase media (docs/media/)
```

---

## Build, Test & Self-Contained Deployment

### Prerequisites (Development Machine)
- **OS & Compiler:** Windows 10 / 11 x64, Visual Studio 2022 (or newer MSVC C++17 toolset) + Ninja
- **CMake:** `3.28+`
- **Qt:** `Qt 6.9.3` (`msvc2022_64`) — components: `Core`, `Gui`, `Widgets`, `Svg`, `Xml`, `SvgWidgets`, `Concurrent`, `Network`, `OpenGL`, `OpenGLWidgets`
- **VTK:** `VTK 9.5` built as **static libraries** (`BUILD_SHARED_LIBS=OFF`)
- **vcpkg (`x64-windows`):** `nlohmann-json` (required by `Machine`), `open62541` (optional, enables embedded OPC UA runtime)
- **Vendor Runtime Assets (Local Workspace):** `libmarcapi.dll` + `libmarcapi.dll.a` (with MSYS2 MinGW UCRT64 runtime DLLs) at repo root; SCANLAB `RTC5DLLx64.dll` / `RTC5DLL.dll` + `.dat`/`.out`/`.rbf` firmware inside `Machine/RTC5 Files/`.

### Fast Build & Test Commands
Always invoke builds through `scripts\build.cmd`, which automatically locates `vcvars64.bat` and drives CMake Presets:

```bat
:: 1. Fast Core C++17 unit tests (no Qt/VTK required — completes in < 1 second)
scripts\build.cmd core-tests

:: 2. Full integrated Suite — Debug symbols, unoptimized (/MD RelWithDebInfo matching static VTK)
scripts\build.cmd debug

:: 3. Full integrated Suite — Optimized Release build (outputs to MarcSLM\)
scripts\build.cmd release

:: 4. Stage 100% self-contained distribution folder into MarcSLM_Install\
scripts\build.cmd release-install
```

### Key CMake Options
| CMake Option | Default | Description |
|---|---:|---|
| `MARC_CORE_ONLY` | `OFF` | Builds only `MarcCore` + the 4 CTest unit-test executables (`core-tests` preset). |
| `MARCSLM_BUILD_MACHINE` | `ON` | Builds and integrates `Machine/` (`MarcSLM_Launcher.exe` + `MarcControl.dll`). |
| `MARCSLM_BUILD_MACHINE_EXTRAS` | `OFF` | Builds optional lab utilities (`Demo3`, `OPCUASimulator`, `OPCUAServer`). |

### Dependency Audit & Novice-Friendly Windows Installer
1. **Verify Zero Missing DLLs (`dumpbin` PE Import Audit):**
   ```powershell
   powershell -NoProfile -ExecutionPolicy Bypass -File scripts\verify_install.ps1
   ```
   Verifies every executable, Qt plugin, `qt.conf`, MSVC/MinGW runtime, `libmarcapi.dll`, `MarcControl.dll`, `open62541.dll`, and SCANLAB RTC5 DLL/firmware file inside `MarcSLM_Install\bin\`.
2. **Generate Redistributable Windows Setup `.exe` & Portable `.zip` (`dist\`):**
   ```powershell
   powershell -NoProfile -ExecutionPolicy Bypass -File scripts\package_installer.ps1
   ```
   Produces `dist\MarcSLM_Suite_4.1.0_Portable_x64.zip` + `dist\SHA256SUMS.txt`, and—when **Inno Setup 6** (`winget install JRSoftware.InnoSetup`) is installed—compiles [`installer/MarcSLM_Suite.iss`](installer/MarcSLM_Suite.iss) into a single redistributable **`dist\MarcSLM_Suite_Setup_4.1.0_x64.exe`** with Start Menu/Desktop shortcuts, `.marc` file association, writable `Documents\MarcSLM` workspace creation, and a clean uninstaller.

---

## Keyboard Shortcuts

| Shortcut | Action |
|---|---|
| `Ctrl + O` | Import 3D Model(s) (`STL`, `OBJ`, `AMF`, `3MF`, `POV-Ray`) |
| `Ctrl + B` | **Slice & Export** `.marc` v2 Build Package |
| `Ctrl + G` | Generate / Update 3D Support Structure Preview |
| `Ctrl + L` | Open High-Zoom 2D/3D Scan-Vector Layer Preview |
| `Ctrl + ,` | Open Global DMLS & 22-Segment Laser Settings |
| `Ctrl + P` | Edit Selected Part(s) Experimental DoE Parameters |
| `Ctrl + M` | Launch or Switch to **MarcSLM Machine Control** Window |
| `Ctrl + Shift + M` | **Send Latest `.marc` Slice** Directly to Machine Control |
| `Q` / `T` / `R` / `F` | Select / Translate / Rotate / Lay-Flat Face Gizmo Mode |
| `Space` / `Z` / `0..5` | Fit Entire Build Plate / Focus Selected Part / Camera Presets (`Iso`, `Top`, `Front`, `Back`, `Left`, `Right`) |
| `Ctrl + Z` / `Ctrl + Y` | Undo / Redo Build-Plate Operations |

---

## Documentation & User Guides
- **End-User & Operator Help Guide:** [`docs/USER_GUIDE.md`](docs/USER_GUIDE.md) (also installed as `README.txt` in `MarcSLM_Install`)
- **System Architecture Reference:** [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md)
- **Build & Toolchain Guide:** [`BUILD_GUIDE.md`](BUILD_GUIDE.md)
- **Media Capture Checklist:** [`docs/media/MEDIA_CHECKLIST.md`](docs/media/MEDIA_CHECKLIST.md)

---

## License & Attribution

**Proprietary Software — All Rights Reserved.**  
Copyright © 2024–2026 **Dr. Shahid Mustafa** / MarcSLM Technologies.  
See [`Machine/LICENSE.txt`](Machine/LICENSE.txt) for End-User License Agreement terms. Unauthorized copying, redistribution, or reverse engineering via any medium is strictly prohibited.

### Core Technology Acknowledgements
- **Qt 6 Framework** (The Qt Company)
- **VTK — The Visualization Toolkit** (Kitware, Inc.)
- **SCANLAB RTC5 SDK** (SCANLAB GmbH)
- **open62541** (Open-Source C99 OPC UA Implementation) & **nlohmann/json**
