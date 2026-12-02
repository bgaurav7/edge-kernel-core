#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>

#include "ai/runtime/governance/DeviceConstraints.h"
#include "ai/runtime/host/RuntimeHost.h"

#ifdef LITEKERNEL_WITH_LITERTLM
#include "ai/litertlm/LiteRtLmBackendAdapter.h"
#endif

int main(int argc, char** argv) {
    doctest::Context context;
    context.applyCommandLine(argc, argv);

    auto& host = litekernel::ai::runtime::RuntimeHost::instance();

#ifdef LITEKERNEL_WITH_LITERTLM
    host.setBackend(
        std::make_unique<::litekernel::litertlm::LiteRtLmBackendAdapter>());
#endif

    host.initialize();

    litekernel::ai::runtime::DeviceConstraints constraints;
    constraints.device_class =
        litekernel::ai::runtime::DeviceConstraints::DeviceClass::HIGH_END;
    host.configureDeviceConstraints(constraints);

    int res = context.run();

    if (context.shouldExit()) {
        return res;
    }

    return res;
}
