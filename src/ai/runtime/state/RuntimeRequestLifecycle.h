#pragma once

#include <string>

namespace cortexkernel::ai::runtime {

enum class RequestState {
  CREATED,
  QUEUED,
  PREFILL,
  DECODE,
  STREAMING,
  COMPLETED,
  FAILED,
  CANCELLED
};

const char* toString(RequestState state);

}  // namespace cortexkernel::ai::runtime
