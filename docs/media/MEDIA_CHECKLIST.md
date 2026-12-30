# MarcSLM GitHub Media Showcase Checklist

Drop your captured PNG screenshots and representative sliced layer SVGs into the exact paths below. `README.md` already links to these exact filenames, and `.gitignore` is configured with explicit `!` exceptions so Git tracks every file inside `docs/media/gui/` and `docs/media/layers/`.

---

## 1. GUI Screenshots (`docs/media/gui/`)

**Recommended capture settings:**
- Display resolution: `1920 x 1080` (or `2560 x 1440` at `125%–150%` Windows HiDPI scaling)
- Format: **PNG** (`.png`, lossless crispness for CAD ribbons, text, and thin laser vectors)
- Capture tool: `Win + Shift + S` (Window Snip) so window chrome is clean and uniform

| Exact Filename to Drop into `docs/media/gui/` | What to Show on Screen |
|---|---|
| `01_slicer_build_plate_ribbon.png` | **Slicer Main Workspace (`Midnight Precision Dark`):** Full-width Industrial Top Ribbon (`Prepare` or `Supports` tab), circular DMLS build plate with an unselected **green** part, a selected **blue** part with 3D transform gizmo, **amber/gold** 3D support structures, Left `Build Plate Objects` dock, and Right `XYZ & Orientation Inspector`. |
| `02_global_and_per_part_laser_settings.png` | **DMLS Process & 22-Segment Laser Styles Editor:** `Global Settings` or `Per-Part Parameters` dialog open on the **Laser Scan Styles (22)** tab showing power (W), mark speed (mm/s), focus, live computed **VED ($\text{J/mm}^3$)**, SCANLAB RTC5 microsecond delays, and per-part override badges. |
| `03_mesh_interconversion_v22.png` | **ABI v2.2 5×5 Mesh Interconversion Dialog:** `File -> Convert Mesh...` (or `Export Selected`) showing multi-format options (`STL` / `OBJ` / `AMF` / `3MF` / `POV-Ray`), stage progress bar, structured diagnostics log, and completion summary card. |
| `04_layer_preview_2d_3d_wireframe.png` | **2D/3D Scan-Vector Layer Preview Window:** Split view showing high-zoom vector-sharp 2D SVG scan lines on the left alongside the reconstructed 3D VTK outer-perimeter wireframe / `Animate 3D` build progression on the right. |
| `05_machine_control_3d_thermal_sim.png` | **Machine Control — 3D Laser-Melting Simulation:** `MarcSLM_Launcher` window on the `Simulation` Ribbon tab with a `.marc` v2 build loaded, showing growing 3D sintered strata (`SimViewport3D`), active glowing red laser spot + hot trail, 22-segment `ThermalLegendWidget`, and live `SimTelemetryHud` (Power, Speed, VED, Z-height). |
| `06_machine_control_live_rtc5_opcua.png` | **Machine Control — Hardware & OPC UA Interface:** `Machine` or `Process` Ribbon tab highlighting the pinned red `EMERGENCY STOP` button, SCANLAB RTC5 initialization / 0 W Pilot Scanner Test controls, and the live OPC UA PLC cylinder & powder-bed telemetry dock. |

---

## 2. Representative Sliced Layer SVGs (`docs/media/layers/`)

GitHub renders `.svg` files natively inside Markdown `<img>` tags with infinite vector zoom crispness. Copy 3 representative layer `.svg` files generated in `%USERPROFILE%\Documents\MarcSLM\OutPut\` and rename them to:

| Exact Filename to Drop into `docs/media/layers/` | Recommended Layer Choice |
|---|---|
| `layer_checkerboard_islands.svg` | Mid-height solid part cross-section illustrating **`checkerboard` islands** ($5 \times 5\text{ mm}$ alternating $90^\circ$ cells), $67^\circ$ layer rotation, and multi-loop contour perimeters. |
| `layer_overhang_and_supports.svg` | Lower/mid layer containing both **part downskin overhangs** and **3D support cross-sections**, showing distinct color-coded thermal segments (`CoreOverhangHatch`, `SupportContourVolume`, `SupportHatch`). |
| `layer_stripes_or_multiparts.svg` | Multi-part DoE plate layer (or `stripes` scan strategy layer) demonstrating **gas-flow-ordered** island exposure (`-Y -> +Y`) across multiple parts on the same recoater bed. |

> **Tip:** Prefer mid-complexity layers (`~100 KB – 2.5 MB` per `.svg`) so GitHub renders them instantaneously in browsers.
