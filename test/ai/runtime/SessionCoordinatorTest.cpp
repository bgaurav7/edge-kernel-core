#include <doctest/doctest.h>

#include "ai/runtime/sessions/SessionCoordinator.h"

namespace runtime = ::cortexkernel::core::ai::runtime;

TEST_SUITE("core::ai::runtime::SessionCoordinator") {
  TEST_CASE("createSession returns unique ids") {
    runtime::SessionCoordinator coordinator;
    const auto id1 = coordinator.createSession();
    const auto id2 = coordinator.createSession();
    CHECK(runtime::isValidSessionId(id1));
    CHECK(runtime::isValidSessionId(id2));
    CHECK(id1 != id2);
    CHECK(coordinator.activeSessionCount() == 2);
  }

  TEST_CASE("findSession and destroySession") {
    runtime::SessionCoordinator coordinator;
    const auto id = coordinator.createSession();
    auto found = coordinator.findSession(id);
    REQUIRE(found.has_value());
    CHECK(found->id == id);
    CHECK(coordinator.destroySession(id));
    CHECK_FALSE(coordinator.findSession(id).has_value());
    CHECK(coordinator.activeSessionCount() == 0);
  }
}
