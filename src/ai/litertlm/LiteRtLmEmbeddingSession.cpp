#include "LiteRtLmEmbeddingSession.h"

#include <iostream>

namespace cortexkernel::litertlm {

struct LiteRtLmEmbeddingSession::Impl {};

LiteRtLmEmbeddingSession::LiteRtLmEmbeddingSession(
    const EmbeddingSessionConfig& config)
    : config_(config) {
  impl_ = std::make_unique<Impl>();
  std::cerr
      << "[LiteRtLm] embedding inference is unavailable: LiteRT-LM public "
         "runtime headers do not expose "
         "the low-level tensor buffer APIs previously used by this adapter\n";
}

LiteRtLmEmbeddingSession::~LiteRtLmEmbeddingSession() = default;

std::vector<float> LiteRtLmEmbeddingSession::runInference(
    const std::vector<float>&) {
  std::cerr << "[LiteRtLm] embedding inference unavailable for current "
               "LiteRT-LM integration\n";
  return {};
}

int LiteRtLmEmbeddingSession::outputSize() const {
  return config_.embeddingDimension;
}

}  // namespace cortexkernel::litertlm
