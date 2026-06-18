#if defined(__APPLE__)

#include "ThermalPlatformMonitor.h"

#include "../host/RuntimeHost.h"

#import <Foundation/Foundation.h>
#import <TargetConditionals.h>

#if TARGET_OS_IOS
#import <UIKit/UIKit.h>
#endif

#include <dispatch/dispatch.h>

#include <atomic>
#include <mutex>

#if TARGET_OS_IOS || TARGET_OS_TV || TARGET_OS_WATCH

@interface CKThermalPlatformObserver : NSObject
@end

@implementation CKThermalPlatformObserver

- (void)start {
  [[NSNotificationCenter defaultCenter]
      addObserver:self
         selector:@selector(thermalStateChanged)
             name:NSProcessInfoThermalStateDidChangeNotification
           object:nil];
  [self thermalStateChanged];

#if TARGET_OS_IOS
  dispatch_async(dispatch_get_main_queue(), ^{
    [UIDevice currentDevice].batteryMonitoringEnabled = YES;
    [[NSNotificationCenter defaultCenter]
        addObserver:self
           selector:@selector(batteryStateChanged)
               name:UIDeviceBatteryLevelDidChangeNotification
             object:nil];
    [self batteryStateChanged];

    [[NSNotificationCenter defaultCenter]
        addObserver:self
           selector:@selector(appDidEnterBackground)
               name:UIApplicationDidEnterBackgroundNotification
             object:nil];
    [[NSNotificationCenter defaultCenter]
        addObserver:self
           selector:@selector(appWillEnterForeground)
               name:UIApplicationWillEnterForegroundNotification
             object:nil];
  });
#endif
}

- (void)stop {
  [[NSNotificationCenter defaultCenter] removeObserver:self];
}

- (void)thermalStateChanged {
  const NSProcessInfoThermalState state = [NSProcessInfo processInfo].thermalState;
  int mapped = 0;
  switch (state) {
    case NSProcessInfoThermalStateNominal:
      mapped = static_cast<int>(cortexkernel::ai::runtime::ThermalState::NOMINAL);
      break;
    case NSProcessInfoThermalStateFair:
      mapped = static_cast<int>(cortexkernel::ai::runtime::ThermalState::FAIR);
      break;
    case NSProcessInfoThermalStateSerious:
      mapped = static_cast<int>(cortexkernel::ai::runtime::ThermalState::SERIOUS);
      break;
    case NSProcessInfoThermalStateCritical:
      mapped = static_cast<int>(cortexkernel::ai::runtime::ThermalState::CRITICAL);
      break;
    default:
      mapped = static_cast<int>(cortexkernel::ai::runtime::ThermalState::NOMINAL);
      break;
  }
  cortexkernel::ai::runtime::thermal_platform_apply_thermal(mapped, 0.f, false);
}

#if TARGET_OS_IOS
- (void)batteryStateChanged {
  const float level = [UIDevice currentDevice].batteryLevel;
  cortexkernel::ai::runtime::BatteryLevel mapped =
      cortexkernel::ai::runtime::BatteryLevel::normal;
  if (level < 0.f) {
    mapped = cortexkernel::ai::runtime::BatteryLevel::unknown;
  } else if (level <= 0.05f) {
    mapped = cortexkernel::ai::runtime::BatteryLevel::critical;
  } else if (level <= 0.15f) {
    mapped = cortexkernel::ai::runtime::BatteryLevel::low;
  }
  cortexkernel::ai::runtime::thermal_platform_apply_battery(mapped);
}

- (void)appDidEnterBackground {
  cortexkernel::ai::runtime::thermal_platform_apply_background(true);
}

- (void)appWillEnterForeground {
  cortexkernel::ai::runtime::thermal_platform_apply_background(false);
}
#endif

@end

#endif  // TARGET_OS_IOS || TARGET_OS_TV || TARGET_OS_WATCH

namespace cortexkernel::ai::runtime {
namespace {

#if TARGET_OS_IOS || TARGET_OS_TV || TARGET_OS_WATCH

std::once_flag g_start_once;
std::atomic<bool> g_stopped{false};

static CKThermalPlatformObserver* g_observer = nil;
static std::mutex g_observer_mutex;

void start_on_main_thread() {
  dispatch_async(dispatch_get_main_queue(), ^{
    if (g_stopped.load()) {
      return;
    }
    std::lock_guard<std::mutex> lock(g_observer_mutex);
    if (g_observer != nil) {
      return;
    }
    g_observer = [[CKThermalPlatformObserver alloc] init];
    [g_observer start];
  });
}

void stop_on_main_thread() {
  dispatch_sync(dispatch_get_main_queue(), ^{
    std::lock_guard<std::mutex> lock(g_observer_mutex);
    if (g_observer != nil) {
      [g_observer stop];
      g_observer = nil;
    }
  });
}

#endif  // TARGET_OS_IOS || TARGET_OS_TV || TARGET_OS_WATCH

}  // namespace

void thermal_platform_monitor_ensure_started() {
#if TARGET_OS_IOS || TARGET_OS_TV || TARGET_OS_WATCH
  std::call_once(g_start_once, []() {
    g_stopped.store(false);
    RuntimeHost::instance();
    start_on_main_thread();
  });
#endif
}

void thermal_platform_monitor_stop() {
#if TARGET_OS_IOS || TARGET_OS_TV || TARGET_OS_WATCH
  g_stopped.store(true);
  stop_on_main_thread();
#endif
}

}  // namespace cortexkernel::ai::runtime

#endif  // __APPLE__
