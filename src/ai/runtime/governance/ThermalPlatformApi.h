#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Optional C exports for tests or external tooling.
 * Mobile apps use ThermalPlatformMonitor_* (C++/ObjC++), not these directly.
 */
void runtime_update_thermal(int state, float headroom, int headroom_valid);

/** @param level BatteryLevel as int: 0=normal, 1=low, 2=critical, 3=unknown */
void runtime_update_battery(int level);

/** @param background 1 if app is backgrounded, 0 if foreground */
void runtime_update_background(int background);

#ifdef __cplusplus
}
#endif
