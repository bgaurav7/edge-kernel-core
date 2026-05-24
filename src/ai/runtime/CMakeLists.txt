add_library(CortexKernelAiRuntime STATIC
    host/RuntimeHost.cpp
    events/RuntimeEventBus.cpp
    sessions/SessionCoordinator.cpp
    kv/HistoryPrefixTracker.cpp
    kv/TokenBudgetEstimator.cpp
    kv/HistoryTruncator.cpp
    scheduler/GlobalInferenceScheduler.cpp
    state/RuntimeRequestLifecycle.cpp
    cancellation/CancellationScope.cpp
    governance/AdmissionController.cpp
    governance/MemoryBudgetManager.cpp
    governance/ThermalGovernor.cpp
    governance/ResourceGovernor.cpp
    governance/ThermalPlatformApi.cpp
    governance/ThermalPlatformMonitor.cpp
    governance/ThermalPlatformMonitor_android.cpp
    telemetry/TelemetryManager.cpp
    telemetry/DiagnosticsProvider.cpp
    connector/InferenceSubmission.cpp
)

if(CMAKE_GENERATOR STREQUAL "Xcode")
  target_sources(CortexKernelAiRuntime PRIVATE
                 governance/ThermalPlatformMonitor_ios.mm)
endif()

set_target_properties(CortexKernelAiRuntime PROPERTIES CXX_STANDARD ${CK_CXX_STANDARD})

target_include_directories(CortexKernelAiRuntime PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}/../..>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}/..>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}>
)

target_link_libraries(CortexKernelAiRuntime PUBLIC CortexKernelCore)

if(ANDROID)
  target_link_libraries(CortexKernelAiRuntime PUBLIC log android)
endif()

if(CMAKE_GENERATOR STREQUAL "Xcode")
  target_link_libraries(CortexKernelAiRuntime PUBLIC "-framework Foundation")
  if(CMAKE_SYSTEM_NAME STREQUAL "iOS" OR CMAKE_OSX_SYSROOT MATCHES "iphoneos")
    target_link_libraries(CortexKernelAiRuntime PUBLIC "-framework UIKit")
  endif()
endif()

# Platform monitors live in runtime; Core (and LiteRtLm) link runtime on mobile.
if(ANDROID OR CMAKE_GENERATOR STREQUAL "Xcode")
  target_link_libraries(CortexKernelCore PRIVATE CortexKernelAiRuntime)
endif()
