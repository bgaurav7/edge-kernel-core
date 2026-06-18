#pragma once

#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace cortexkernel::ai::runtime {

// Portable result type for internal runtime/backend boundaries (no Abseil).
template <typename T>
struct RuntimeResult {
  std::optional<T> value;
  std::string error;

  [[nodiscard]] bool ok() const noexcept { return value.has_value(); }
  explicit operator bool() const noexcept { return ok(); }

  static RuntimeResult success(T v) {
    RuntimeResult r;
    r.value = std::move(v);
    return r;
  }

  static RuntimeResult failure(std::string msg) {
    RuntimeResult r;
    r.error = std::move(msg);
    return r;
  }
};

using EmbeddingResult = RuntimeResult<std::vector<float>>;

}  // namespace cortexkernel::ai::runtime
