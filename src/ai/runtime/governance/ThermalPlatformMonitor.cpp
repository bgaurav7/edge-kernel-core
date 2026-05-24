#include "ThermalPlatformMonitor.h"

#include "../host/RuntimeHost.h"
#include "ResourceGovernor.h"

namespace cortexkernel::ai::runtime {

void thermal_platform_apply_thermal(int android_or_ios_state, float headroom,
                                    bool headroom_valid) {
  ThermalSnapshot snapshot;
  snapshot.state = static_cast<ThermalState>(android_or_ios_state);
  snapshot.headroom = headroom;
  snapshot.headroom_valid = headroom_valid;
  RuntimeHost::instance().governor().thermal().update(snapshot);
}

void thermal_platform_apply_battery(BatteryLevel level) {
  RuntimeHost::instance().governor().set_battery_level(level);
}

void thermal_platform_apply_background(bool background) {
  RuntimeHost::instance().governor().set_background_suppression(background);
}

#if !defined(__ANDROID__)
#if !defined(__APPLE__)
void thermal_platform_monitor_ensure_started() {}
void thermal_platform_monitor_stop() {}
#else
#include <TargetConditionals.h>
#if !TARGET_OS_IPHONE && !TARGET_OS_TV && !TARGET_OS_WATCH
void thermal_platform_monitor_ensure_started() {}
void thermal_platform_monitor_stop() {}
#endif
#endif
#endif

}  // namespace cortexkernel::ai::runtime
