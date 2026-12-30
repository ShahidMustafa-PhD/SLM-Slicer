================================================================================
MARCSLM DMLS / LPBF SOFTWARE SUITE — END-USER GUIDE & QUICK REFERENCE (v4.1.0)
================================================================================
Developer: Shahid Mustafa
Suite Components:
  1. MarcSLM Slicer & Build Processor  (bin\MarcSLM.exe)
  2. MarcSLM Machine Control & 3D Sim  (bin\MarcSLM_Launcher.exe + MarcControl.dll)

--------------------------------------------------------------------------------
1. GETTING STARTED (ZERO MANUAL SETUP)
--------------------------------------------------------------------------------
The MarcSLM Suite is 100% self-contained. Every required runtime DLL, Qt6 plugin,
C++ runtime, OPC UA library, and SCANLAB RTC5 scanner library/firmware file is
pre-bundled inside the `bin\` folder:

  - MarcSLM.exe                 : 3D Build-Plate Preparation & Multi-Format Slicer
  - MarcSLM_Launcher.exe        : Out-of-Process Machine Control Host
  - MarcControl.dll             : Machine Control UI, 3D Thermal Sim, RTC5 & OPC UA
  - libmarcapi.dll              : High-Speed Slicing, Support & 5x5 Mesh Engine
  - RTC5DLLx64.dll / RTC5DLL.dll: Bundled SCANLAB RTC5 Scanner API Libraries
  - RTC5Dat.dat / RTC5Out.out / RTC5RBF.rbf : Bundled SCANLAB RTC5 DSP & FPGA Files
  - open62541.dll               : Embedded Industrial OPC UA PLC Communication
  - qt.conf + Qt6 DLLs/Plugins  : Self-contained HiDPI Graphics & UI Runtime

HOW TO LAUNCH:
  * From Start Menu / Desktop: Click "MarcSLM Slicer" (or "MarcSLM Machine Control").
  * From Portable Folder: Double-click `MarcSLM.bat` (Slicer) or `MarcSLM_Machine.bat`.

--------------------------------------------------------------------------------
2. WRITABLE USER DATA & OUTPUT LOCATIONS
--------------------------------------------------------------------------------
When installed under `C:\Program Files\MarcSLM`, all generated slice files, logs,
configurations, and machine projects are automatically stored in your writable
Documents workspace (zero Administrator privileges required to run):

  * Generated .marc Slices & SVG Layers : %USERPROFILE%\Documents\MarcSLM\OutPut\
  * Saved Global Config Profiles        : %USERPROFILE%\Documents\MarcSLM\Configs\
  * Machine Control Build Projects      : %USERPROFILE%\Documents\MarcSLM\Projects\
  * Per-Part Experimental JSONC Configs : Saved alongside your imported 3D model files

--------------------------------------------------------------------------------
3. STEP-BY-STEP DMLS WORKFLOW (SLICER -> MACHINE CONTROL)
--------------------------------------------------------------------------------
STEP 1 — Import 3D Models (STL, OBJ, AMF, 3MF, POV-Ray):
  - Click "Add Model" (Ctrl+O) on the Top Ribbon or drag-and-drop files directly
    onto the 3D circular build plate.
  - Unselected valid models appear in Industrial Green; selected models appear in
    CAD Blue; out-of-bounds or colliding models turn Red.
  - For POV-Ray (.pov/.inc) or non-millimeter files (inch/cm/m), adjust Unit Scale
    or POV Axis Mapping in the right-hand "XYZ & Orientation Inspector".

STEP 2 — Mesh Interconversion & Export (Optional):
  - Open the "File" Ribbon tab -> "Convert Mesh..." to convert any disk file across
    STL (Binary/ASCII), OBJ, AMF (XML/Compressed), 3MF, and POV-Ray (mesh2/mesh).
  - Select any part on the build plate and click "Export Selected" to export that
    part (with optional baked build-plate XYZ/Rotation transform).

STEP 3 — Orient, Position & Preview 3D Support Structures:
  - Use Ribbon gizmos or shortcuts: Q (Select), T (Move), R (Rotate), F (Lay Flat),
    or enter exact millimeter coordinates in the right-hand XYZ Inspector.
  - Open the "Supports" tab -> click "Generate Supports" (Ctrl+G) to preview aligned
    3D support structures in real time before slicing.

STEP 4 — Configure Global & Per-Part 22-Segment Laser Parameters:
  - Click "Global Settings" (Ctrl+,) to edit layer thickness, scan patterns
    (checkerboard islands, stripe width, 67-deg hatch rotation), and all 22 laser
    thermal scan segments (power, speed, focus, VED, and SCANLAB RTC5 galvo delays).
  - To run multi-parameter material experiments on one build plate, select one or
    more parts and click "Part Params" (Ctrl+P) to attach per-part overrides
    (layer thickness remains globally locked across the recoater bed).

STEP 5 — Slice & Inspect Scan Vectors:
  - Go to the "Slice" tab -> select your target Machine Profile in the dropdown
    (e.g., MarcSLM-200 DMLS, MarcSLM-280 Production, or MarcSLM Virtual Twin).
  - Click "SLICE & EXPORT" (Ctrl+B) to generate the `.marc` build file and layer SVGs.
  - Click "Layer Preview" (Ctrl+L) to inspect high-zoom 2D laser vectors, reconstruct
    a 2D-to-3D outer-perimeter wireframe, and play a 3D layer-by-layer animation.

STEP 6 — Send Slice to Machine Control & Switch Windows Effortlessly:
  - On the "Slice" tab, click "Send Slice to Machine" (Ctrl+Shift+M).
  - MarcSLM launches Machine Control in an isolated, zero-jitter companion process
    (or switches to it instantly if already open) and automatically attaches your
    newly generated `.marc` slice file and unified JSON configuration!
  - Switch freely at any time:
      * In Slicer: Click "Machine" on the Quick Access bar, "Switch to Machine" on
        the Slice tab (Ctrl+M), or the "Machine: Ready" pill on the bottom status bar.
      * In Machine Control: Click "Switch to Slicer" on the top Quick Access bar.

--------------------------------------------------------------------------------
4. OPERATING MACHINE CONTROL (3D SIMULATION & LIVE HARDWARE)
--------------------------------------------------------------------------------
  * Offline 3D Laser-Melting Simulation (Works on ANY PC without hardware):
      - Toggle Simulation Mode ON (or use the "Simulation" Ribbon tab).
      - Scrub layers, play physically-timed laser melting with live VED/thermal HUD,
        or step block-by-block.
  * Live Hardware Operation (SCANLAB RTC5 + OPC UA PLC):
      - All required SCANLAB RTC5 runtime files (`RTC5DLLx64.dll`, `RTC5DLL.dll`,
        `RTC5Dat.dat`, `RTC5Out.out`, `RTC5RBF.rbf`) are pre-installed in `bin\`.
      - On the "Machine" tab, initialize OPC UA and RTC5 Scanner (F5), or run the
        0 W Pilot Laser Scanner Diagnostics Test.
      - An always-visible red EMERGENCY STOP button is pinned to the top-right of
        the Machine Control Ribbon at all times.
  * Memory & Safety Isolation:
      - Closing Machine Control prompts for confirmation if a build is active, and
        upon exit releases 100% of its RAM cleanly back to Windows.
      - Closing the Slicer NEVER interrupts or terminates an active Machine Control
        session.

--------------------------------------------------------------------------------
5. KEYBOARD SHORTCUTS QUICK REFERENCE
--------------------------------------------------------------------------------
  Ctrl + O         : Import 3D Model(s) (STL, OBJ, AMF, 3MF, POV)
  Ctrl + B         : Slice & Export .marc Build File
  Ctrl + G         : Generate / Update 3D Support Preview
  Ctrl + L         : Open 2D/3D Scan-Vector Layer Preview
  Ctrl + ,         : Open Global DMLS & 22-Segment Laser Settings
  Ctrl + P         : Edit Selected Part Experimental Parameters
  Ctrl + M         : Launch or Switch to Machine Control Window
  Ctrl + Shift + M : Send Latest .marc Slice Directly to Machine Control
  Ctrl + D / Del   : Duplicate / Delete Selected Part(s)
  Ctrl + Z / Y     : Undo / Redo Build-Plate Actions
  Q / T / R / F    : Select / Translate / Rotate / Lay-Flat Face Mode
  Space / Z        : Fit Entire Build Plate / Focus Selected Part
  0 .. 5           : Isometric / Top / Front / Back / Left / Right Camera Views
================================================================================
