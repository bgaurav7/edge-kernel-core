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
    governance/GpuHealthState.cpp
    governance/ThermalPlatformApi.cpp
    governance/ThermalPlatformMonitor.cpp
    governance/ThermalPlatformMonitor_android.cpp
    orchestration/BackendCapabilityRegistry.cpp
    orchestration/RuntimeModelPool.cpp
    orchestration/ModelOrchestrator.cpp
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

# Use find_package to ensure abseil is found correctly when building tests
find_package(absl CONFIG)
if(absl_FOUND)
  # PUBLIC: propagate includes to LiteRT-LM and other consumers.
  target_link_libraries(CortexKernelAiRuntime PUBLIC absl::statusor absl::status)
endif()

target_link_libraries(CortexKernelAiRuntime PUBLIC CortexKernelCore)

if(ANDROID)
  target_link_libraries(CortexKernelAiRuntime PUBLIC log android)
  target_sources(CortexKernelAiRuntime PRIVATE governance/ThermalPlatformApi_jni.cpp)
endif()

if(CMAKE_GENERATOR STREQUAL "Xcode")
  target_link_libraries(CortexKernelAiRuntime PUBLIC "-framework Foundation")
  if(CMAKE_SYSTEM_NAME STREQUAL "iOS" OR CMAKE_OSX_SYSROOT MATCHES "iphoneos")
    target_link_libraries(CortexKernelAiRuntime PUBLIC "-framework UIKit")
  endif()
endif()

# Platform monitors live in runtime; Core (and LiteRtLm) link runtime.
target_link_libraries(CortexKernelCore PRIVATE CortexKernelAiRuntime)
