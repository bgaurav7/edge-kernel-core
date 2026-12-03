set(_EDGEKERNEL_RUNTIME_SOURCES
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

set(_EDGEKERNEL_RUNTIME_MOBILE OFF)
if(ANDROID)
  set(_EDGEKERNEL_RUNTIME_MOBILE ON)
elseif(CMAKE_GENERATOR STREQUAL "Xcode" AND CMAKE_SYSTEM_NAME STREQUAL "iOS")
  set(_EDGEKERNEL_RUNTIME_MOBILE ON)
endif()

if(_EDGEKERNEL_RUNTIME_MOBILE)
  add_library(EdgeKernelAiRuntime OBJECT ${_EDGEKERNEL_RUNTIME_SOURCES})
  set_target_properties(EdgeKernelAiRuntime PROPERTIES POSITION_INDEPENDENT_CODE
                                                                  ON)
else()
  add_library(EdgeKernelAiRuntime STATIC ${_EDGEKERNEL_RUNTIME_SOURCES})
endif()

if(CMAKE_GENERATOR STREQUAL "Xcode")
  target_sources(EdgeKernelAiRuntime PRIVATE
                 governance/ThermalPlatformMonitor_ios.mm)
elseif(CMAKE_SYSTEM_NAME STREQUAL "iOS")
  target_compile_definitions(EdgeKernelAiRuntime PRIVATE
                             EDGEKERNEL_THERMAL_NO_PLATFORM=1)
endif()

set_target_properties(EdgeKernelAiRuntime PROPERTIES CXX_STANDARD ${EDGEKERNEL_CXX_STANDARD})

target_include_directories(EdgeKernelAiRuntime PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}/../..>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}/..>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}>)

if(_EDGEKERNEL_RUNTIME_MOBILE)
  # Compile against Core + Gluecodium headers without a CMake link cycle.
  target_include_directories(
    EdgeKernelAiRuntime
    PUBLIC $<TARGET_PROPERTY:EdgeKernelCore,INTERFACE_INCLUDE_DIRECTORIES>
           $<TARGET_PROPERTY:EdgeKernelCore,INCLUDE_DIRECTORIES>)
  add_dependencies(EdgeKernelAiRuntime EdgeKernelCore.gluecodium.generate)
else()
  target_link_libraries(EdgeKernelAiRuntime PUBLIC EdgeKernelCore)
endif()

if(ANDROID)
  target_link_libraries(EdgeKernelAiRuntime PUBLIC log android)
endif()

if(CMAKE_GENERATOR STREQUAL "Xcode")
  target_link_libraries(EdgeKernelAiRuntime PUBLIC "-framework Foundation")
  if(CMAKE_SYSTEM_NAME STREQUAL "iOS" OR CMAKE_OSX_SYSROOT MATCHES "iphoneos")
    target_link_libraries(EdgeKernelAiRuntime PUBLIC "-framework UIKit")
  endif()
endif()

set(EDGEKERNEL_RUNTIME_IS_MOBILE ${_EDGEKERNEL_RUNTIME_MOBILE} PARENT_SCOPE)
