#pragma once

namespace cortexkernel::ai::runtime {

class ModelOrchestrator;

/**
 * IBackendRegistrationPolicy: Pluggable strategy for populating the
 * ModelOrchestrator with backend adapters at runtime startup.
 *
 * The default policy (LiteRtLmRegistrationPolicy, defined in LiteRtLmFactories.cpp)
 * registers LiteRtLmBackendAdapter with full capabilities. Alternative policies
 * can register custom or multiple backends.
 *
 * Usage (custom policy before first factory call):
 *   RuntimeHost::instance().setRegistrationPolicy(
 *       std::make_unique<MyCustomPolicy>());
 *   RuntimeHost::instance().initialize();
 *
 * For tests, call RuntimeHost::instance().resetForTest() and then register
 * backends directly via setBackend() or setRegistrationPolicy().
 */
class IBackendRegistrationPolicy {
 public:
  virtual ~IBackendRegistrationPolicy() = default;

  // Called once during RuntimeHost::initialize().
  // Implementations should call orchestrator.registerAdapter(...) here.
  virtual void registerBackends(ModelOrchestrator& orchestrator) = 0;
};

}  // namespace cortexkernel::ai::runtime
