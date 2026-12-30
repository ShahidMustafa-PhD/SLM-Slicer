#ifndef MARCSLM_CORE_MACHINE_MACHINEPROFILE_HPP
#define MARCSLM_CORE_MACHINE_MACHINEPROFILE_HPP

#include <string>
#include <vector>

namespace MarcSLM {
namespace Core {
namespace Machine {

struct MachineProfile {
    std::string id;                   // Stable identifier passed via --machine <id>
    std::string displayName;          // Human-readable UI selector label
    std::string printerConfigId;      // Maps to BuildConfig "printer_id"
    double plateRadiusMm = 100.0;     // Circular build-plate radius (mm)
    double maxBuildHeightMm = 200.0;  // Maximum Z build height (mm)
    bool defaultSimulationMode = false;
};

inline std::vector<MachineProfile> defaultMachineProfiles() {
    return {
        MachineProfile{
            "marc-slm-200",
            "MarcSLM-200 DMLS (RTC5 + OPC UA, D200x200 mm)",
            "MarcSLM-200",
            100.0,
            200.0,
            false
        },
        MachineProfile{
            "marc-slm-280",
            "MarcSLM-280 Production (RTC5 + OPC UA, D280x300 mm)",
            "MarcSLM-280",
            140.0,
            300.0,
            false
        },
        MachineProfile{
            "marc-slm-sim",
            "MarcSLM Virtual Twin (3D Thermal Simulation, D200x200 mm)",
            "MarcSLM-Sim",
            100.0,
            200.0,
            true
        }
    };
}

} // namespace Machine
} // namespace Core
} // namespace MarcSLM

#endif // MARCSLM_CORE_MACHINE_MACHINEPROFILE_HPP
