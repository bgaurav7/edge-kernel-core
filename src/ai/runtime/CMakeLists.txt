set(_CK_RUNTIME_SOURCES
    facade/RuntimeFacade.cpp
    host/RuntimeHost.cpp
    sessions/SessionCoordinator.cpp
    kv/HistoryPrefixTracker.cpp
    kv/TokenBudgetEstimator.cpp
    kv/HistoryTruncator.cpp
    scheduler/GlobalInferenceScheduler.cpp
    cancellation/CancellationScope.cpp
    governance/MemoryBudgetManager.cpp
    governance/ThermalGovernor.cpp
    governance/ResourceGovernor.cpp
    governance/GpuHealthState.cpp
    governance/ThermalPlatformMonitor.cpp
    governance/ThermalPlatformMonitor_android.cpp
    orchestration/ModelOrchestrator.cpp
    telemetry/TelemetryManager.cpp
    telemetry/DiagnosticsProvider.cpp
    connector/InferenceSubmission.cpp)

set(_CK_RUNTIME_MOBILE OFF)
if(ANDROID)
  set(_CK_RUNTIME_MOBILE ON)
elseif(CMAKE_GENERATOR STREQUAL "Xcode" AND CMAKE_SYSTEM_NAME STREQUAL "iOS")
  set(_CK_RUNTIME_MOBILE ON)
endif()

if(_CK_RUNTIME_MOBILE)
  add_library(CortexKernelAiRuntime OBJECT ${_CK_RUNTIME_SOURCES})
  set_target_properties(CortexKernelAiRuntime PROPERTIES POSITION_INDEPENDENT_CODE
                                                                  ON)
else()
  add_library(CortexKernelAiRuntime STATIC ${_CK_RUNTIME_SOURCES})
endif()

if(CMAKE_GENERATOR STREQUAL "Xcode")
  target_sources(CortexKernelAiRuntime PRIVATE
                 governance/ThermalPlatformMonitor_ios.mm)
endif()

set_target_properties(CortexKernelAiRuntime PROPERTIES CXX_STANDARD ${CK_CXX_STANDARD})

target_include_directories(CortexKernelAiRuntime PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}/../..>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}/..>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}>)

if(_CK_RUNTIME_MOBILE)
  # Compile against Core + Gluecodium headers without a CMake link cycle.
  target_include_directories(
    CortexKernelAiRuntime
    PUBLIC $<TARGET_PROPERTY:CortexKernelCore,INTERFACE_INCLUDE_DIRECTORIES>
           $<TARGET_PROPERTY:CortexKernelCore,INCLUDE_DIRECTORIES>)
  add_dependencies(CortexKernelAiRuntime CortexKernelCore.gluecodium.generate)
else()
  target_link_libraries(CortexKernelAiRuntime PUBLIC CortexKernelCore)
endif()

if(ANDROID)
  target_link_libraries(CortexKernelAiRuntime PUBLIC log android)
endif()

if(CMAKE_GENERATOR STREQUAL "Xcode")
  target_link_libraries(CortexKernelAiRuntime PUBLIC "-framework Foundation")
  if(CMAKE_SYSTEM_NAME STREQUAL "iOS" OR CMAKE_OSX_SYSROOT MATCHES "iphoneos")
    target_link_libraries(CortexKernelAiRuntime PUBLIC "-framework UIKit")
  endif()
endif()

set(CK_RUNTIME_IS_MOBILE ${_CK_RUNTIME_MOBILE} PARENT_SCOPE)
