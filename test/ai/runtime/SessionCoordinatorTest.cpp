#include <doctest/doctest.h>

#include "ai/runtime/host/RuntimeHost.h"
#include "ai/runtime/sessions/SessionCoordinator.h"

namespace runtime = ::cortexkernel::ai::runtime;

TEST_SUITE("ai::runtime::SessionCoordinator") {
  TEST_CASE("createSession returns unique ids") {
    runtime::RuntimeHost::instance().resetForTest();
    runtime::SessionCoordinator coordinator;
    const auto id1 = coordinator.createSession("model1");
    const auto id2 = coordinator.createSession("model2");
    CHECK(runtime::isValidSessionId(id1));
    CHECK(runtime::isValidSessionId(id2));
    CHECK(id1 != id2);
    CHECK(coordinator.activeSessionCount() == 2);
  }

  TEST_CASE("getSession and destroySession") {
    runtime::RuntimeHost::instance().resetForTest();
    runtime::SessionCoordinator coordinator;
    const auto id = coordinator.createSession("model1");
    auto found = coordinator.getSession(id);
    REQUIRE(found != nullptr);
    CHECK(found->id() == id);
    CHECK(found->modelPath() == "model1");
    
    coordinator.destroySession(id);
    CHECK(coordinator.getSession(id) == nullptr);
    CHECK(coordinator.activeSessionCount() == 0);
  }
}
