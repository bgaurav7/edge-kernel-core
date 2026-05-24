add_library(CortexKernelAiRuntime STATIC
    host/RuntimeHost.cpp
    events/RuntimeEventBus.cpp
    sessions/SessionCoordinator.cpp
    kv/HistoryPrefixTracker.cpp
    kv/TokenBudgetEstimator.cpp
    kv/HistoryTruncator.cpp
    scheduler/GlobalInferenceScheduler.cpp
    state/RuntimeRequestLifecycle.cpp
)

set_target_properties(CortexKernelAiRuntime PROPERTIES CXX_STANDARD ${CK_CXX_STANDARD})

target_include_directories(CortexKernelAiRuntime PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}/../..>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}/..>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}>
)

target_link_libraries(CortexKernelAiRuntime PUBLIC CortexKernelCore)
