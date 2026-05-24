#include "ThermalPlatformApi.h"

#include "ThermalPlatformMonitor.h"

extern "C" {

void runtime_update_thermal(int state, float headroom, int headroom_valid) {
  cortexkernel::ai::runtime::thermal_platform_apply_thermal(
      state, headroom, headroom_valid != 0);
}

void runtime_update_battery(int level) {
  cortexkernel::ai::runtime::thermal_platform_apply_battery(
      static_cast<cortexkernel::ai::runtime::BatteryLevel>(level));
}

void runtime_update_background(int background) {
  cortexkernel::ai::runtime::thermal_platform_apply_background(background != 0);
}

}  // extern "C"
