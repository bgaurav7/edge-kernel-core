set(_LITEKERNEL_RUNTIME_SOURCES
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

set(_LITEKERNEL_RUNTIME_MOBILE OFF)
if(ANDROID)
  set(_LITEKERNEL_RUNTIME_MOBILE ON)
elseif(CMAKE_GENERATOR STREQUAL "Xcode" AND CMAKE_SYSTEM_NAME STREQUAL "iOS")
  set(_LITEKERNEL_RUNTIME_MOBILE ON)
endif()

if(_LITEKERNEL_RUNTIME_MOBILE)
  add_library(LiteKernelAiRuntime OBJECT ${_LITEKERNEL_RUNTIME_SOURCES})
  set_target_properties(LiteKernelAiRuntime PROPERTIES POSITION_INDEPENDENT_CODE
                                                                  ON)
else()
  add_library(LiteKernelAiRuntime STATIC ${_LITEKERNEL_RUNTIME_SOURCES})
endif()

if(CMAKE_GENERATOR STREQUAL "Xcode")
  target_sources(LiteKernelAiRuntime PRIVATE
                 governance/ThermalPlatformMonitor_ios.mm)
elseif(CMAKE_SYSTEM_NAME STREQUAL "iOS")
  target_compile_definitions(LiteKernelAiRuntime PRIVATE
                             LITEKERNEL_THERMAL_NO_PLATFORM=1)
endif()

set_target_properties(LiteKernelAiRuntime PROPERTIES CXX_STANDARD ${LITEKERNEL_CXX_STANDARD})

target_include_directories(LiteKernelAiRuntime PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}/../..>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}/..>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}>)

if(_LITEKERNEL_RUNTIME_MOBILE)
  # Compile against Core + Gluecodium headers without a CMake link cycle.
  target_include_directories(
    LiteKernelAiRuntime
    PUBLIC $<TARGET_PROPERTY:LiteKernelCore,INTERFACE_INCLUDE_DIRECTORIES>
           $<TARGET_PROPERTY:LiteKernelCore,INCLUDE_DIRECTORIES>)
  add_dependencies(LiteKernelAiRuntime LiteKernelCore.gluecodium.generate)
else()
  target_link_libraries(LiteKernelAiRuntime PUBLIC LiteKernelCore)
endif()

if(ANDROID)
  target_link_libraries(LiteKernelAiRuntime PUBLIC log android)
endif()

if(CMAKE_GENERATOR STREQUAL "Xcode")
  target_link_libraries(LiteKernelAiRuntime PUBLIC "-framework Foundation")
  if(CMAKE_SYSTEM_NAME STREQUAL "iOS" OR CMAKE_OSX_SYSROOT MATCHES "iphoneos")
    target_link_libraries(LiteKernelAiRuntime PUBLIC "-framework UIKit")
  endif()
endif()

set(LITEKERNEL_RUNTIME_IS_MOBILE ${_LITEKERNEL_RUNTIME_MOBILE} PARENT_SCOPE)
