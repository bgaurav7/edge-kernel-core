#pragma once

#include "ResourceGovernor.h"
#include "ThermalGovernor.h"

namespace cortexkernel::ai::runtime {

/** Apply platform signals to ResourceGovernor (shared by C++ monitors and iOS C API). */
void thermal_platform_apply_thermal(int android_or_ios_state, float headroom,
                                    bool headroom_valid);
void thermal_platform_apply_battery(BatteryLevel level);
void thermal_platform_apply_background(bool background);

/** Platform monitors (Android NDK AThermal_*; iOS NSProcessInfo / UIKit). */
void thermal_platform_monitor_ensure_started();
void thermal_platform_monitor_stop();

}  // namespace cortexkernel::ai::runtime
