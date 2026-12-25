# MarcSLM Build Configuration Quick Reference

## The Problem (Fixed)

Your CMakeLists.txt was:
1. ? Forcing `CMAKE_BUILD_TYPE = Release` unconditionally
2. ? Hardcoding `IMPORTED_LOCATION_DEBUG` for Qt6 DLL discovery
3. ? Collecting BOTH Debug and Release VTK DLLs into a single install folder
4. ? Installing with `--config Debug` even in Release mode
5. ? Always installing to `install-debug/` folder

**Result**: Release builds loaded Debug libraries ? crashes at runtime.

---

## What Was Fixed

### Main CMakeLists.txt Changes:

| **Issue** | **Before** | **After** |
|-----------|-----------|----------|
| **Build Type** | `set(CMAKE_BUILD_TYPE Release)` (forced) | `if(NOT CMAKE_BUILD_TYPE) set(...Release)` (default, override-able) |
| **Qt Location** | `IMPORTED_LOCATION_DEBUG` (hardcoded) | `if(CMAKE_BUILD_TYPE == Debug) ... else ...` (dynamic) |
| **VTK DLLs** | Collect both debug + release, install all | Collect ONLY matching build type |
| **Install Config** | `--config Debug` (hardcoded) | `--config ${CMAKE_BUILD_TYPE}` (dynamic) |
| **Install Path** | Always `install-debug/` | `install-debug/` or `install-release/` based on build |
| **Target Name** | `InstallDebug` | `Install` (more generic) |

### Installer CMakeLists.txt Changes:

| **Issue** | **Before** | **After** |
|-----------|-----------|----------|
| **Description** | `MarcSLM Debug Build` (hardcoded) | `MarcSLM ${CMAKE_BUILD_TYPE} Build` |
| **CPack Name** | `MarcSLM-1.0.0-debug` | `MarcSLM-1.0.0-${CMAKE_BUILD_TYPE}` |
| **Info Path** | `install-debug\\bin` | `install-${CMAKE_BUILD_TYPE}\\bin` |

---

## How to Build

### **Option 1: Default Release Build** (Recommended for end users)
```bash
# Configure (first time only)
cmake -B build

# Build
cmake --build build --config Release

# Install (automatic via Install target)
# Output: C:\Active_Projects\SLM-Slicer\install-release\bin\MarcSLM.exe
```

### **Option 2: Explicit Release Build**
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
# Same output as Option 1
```

### **Option 3: Debug Build**
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build --config Debug

# Output: C:\Active_Projects\SLM-Slicer\install-debug\bin\MarcSLM.exe
```

---

## What Happens at Each Step

### CMake Configure Phase (`cmake -B build`)

1. **Detects build type**
   - Default: Release (from `if(NOT CMAKE_BUILD_TYPE)`)
   - Or uses: `-DCMAKE_BUILD_TYPE=Debug` if specified

2. **Sets install prefix**
   ```
   If Debug ? ${CMAKE_CURRENT_SOURCE_DIR}/install-debug
   If Release ? ${CMAKE_CURRENT_SOURCE_DIR}/install-release
   ```

3. **Selects library locations**
   ```
   If Debug:
     - Qt6Core_LOCATION = C:/Qt/6.9.3/msvc2022_64/lib/cmake/Qt6/...debug.dll
     - VTK location = C:/vtk_install2/lib/Debug
   
   If Release:
     - Qt6Core_LOCATION = C:/Qt/6.9.3/msvc2022_64/lib/cmake/Qt6/...release.dll
     - VTK location = C:/vtk_install2/lib/Release
   ```

4. **Generates windeployqt command**
   ```
   Debug: windeployqt.exe --dir [...] --debug [exe]
   Release: windeployqt.exe --dir [...] --release [exe]
   ```

### Build Phase (`cmake --build build --config Release`)

1. Compiles source files
2. Links with Release libraries
3. **Post-build: windeployqt runs** ? This is critical
   - Debug build: copies `Qt6d.dll`, `platformd.dll`, etc.
   - Release build: copies `Qt6.dll`, `platform.dll`, etc.
4. **Post-build: MarcAPI.dll copied** (if exists)

### Install Phase (automatic via `Install` target)

1. Creates `install-{Debug|Release}/bin/` folder
2. Copies MarcSLM.exe
3. Copies DLLs from build output (already correct type from windeployqt)
4. Copies VTK DLLs (only matching build type)
5. Generates INSTALLATION_COMPLETE.txt info file

---

## Verification Checklist

After building Release:

```bash
# Check install-release folder exists
dir install-release\bin

# Verify DLL types (look for these patterns)
# Release: Qt6.dll, Qt6Gui.dll, Qt6Widgets.dll
# NOT: Qt6d.dll, Qt6Guid.dll, Qt6Widgetsd.dll (debug variants)

# Check file count (should match your setup)
dir install-release\bin\*.dll | wc -l

# Run the executable
.\install-release\bin\MarcSLM.exe
```

**Expected Result**: MarcSLM.exe launches without any "DLL not found" errors.

---

## Troubleshooting

### Issue: MarcSLM.exe won't launch
**Check:**
1. `install-release\bin\platforms\qwindows.dll` exists
2. All Qt6 DLLs in `install-release\bin\` have **no 'd' suffix**
3. Windows Event Viewer ? Windows Logs ? Application for error details

### Issue: "Qt6d.dll not found"
**Problem**: Release executable linked to Debug libraries
**Solution**: 
```bash
# Clean and rebuild
rm -r build
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

### Issue: "VTKd.dll not found"
**Problem**: VTK DLLs from wrong configuration
**Solution**: Same as above (clean rebuild)

### Issue: Mixed debug/release DLLs in bin folder
**Problem**: Someone ran both Debug and Release builds without cleaning
**Solution**: 
```bash
# Delete old install folder
rm -r install-debug install-release

# Rebuild
cmake --build build --config Release
```

---

## Key Configuration Variables

If you ever need to adjust paths:

```cmake
# In top-level CMakeLists.txt:

set(Qt6_DIR "C:/Qt/6.9.3/msvc2022_64/lib/cmake/Qt6")        # ? Qt installation
set(VTK_DIR "C:/vtk_install2/lib/cmake/vtk-9.5")             # ? VTK installation
set(CMAKE_INSTALL_PREFIX "...")                               # ? Auto-set based on build type
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/MarcSLM")  # ? Temp build output
```

---

## Summary

? **After the fix:**
- `cmake -B build` ? Release (default)
- Automatically selects Release Qt6 & VTK libraries
- `windeployqt --release` runs automatically
- Installs to `install-release/bin/`
- Only Release DLLs deployed
- MarcSLM.exe runs without dependency errors

? **Debug builds also work:**
- `cmake -B build -DCMAKE_BUILD_TYPE=Debug`
- Selects Debug Qt6 & VTK libraries
- Installs to `install-debug/bin/`
- Only Debug DLLs deployed
