#include <doctest/doctest.h>

#include "ai/runtime/host/RuntimeHost.h"
#include "ai/runtime/sessions/SessionCoordinator.h"

namespace runtime = ::litekernel::ai::runtime;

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

  TEST_CASE("cancelAgentScope with an unknown tag is a no-op") {
    runtime::RuntimeHost::instance().resetForTest();
    runtime::SessionCoordinator coordinator;
    const auto id = coordinator.createSession("model1");
    const auto before = coordinator.activeSessionCount();

    CHECK_NOTHROW(coordinator.cancelAgentScope("no-such-agent"));

    CHECK(coordinator.activeSessionCount() == before);
    CHECK(coordinator.getSession(id) != nullptr);
  }

  TEST_CASE("cancelSession with an unknown id is a no-op") {
    runtime::RuntimeHost::instance().resetForTest();
    runtime::SessionCoordinator coordinator;
    const auto id = coordinator.createSession("model1");
    const auto before = coordinator.activeSessionCount();

    CHECK_NOTHROW(coordinator.cancelSession("sess_does_not_exist"));

    CHECK(coordinator.activeSessionCount() == before);
    CHECK(coordinator.getSession(id) != nullptr);
  }

  TEST_CASE("destroySession called twice is a no-op") {
    runtime::RuntimeHost::instance().resetForTest();
    runtime::SessionCoordinator coordinator;
    const auto id = coordinator.createSession("model1");

    CHECK_NOTHROW(coordinator.destroySession(id));
    CHECK(coordinator.getSession(id) == nullptr);
    CHECK(coordinator.activeSessionCount() == 0);

    CHECK_NOTHROW(coordinator.destroySession(id));
    CHECK(coordinator.getSession(id) == nullptr);
    CHECK(coordinator.activeSessionCount() == 0);
  }
}
