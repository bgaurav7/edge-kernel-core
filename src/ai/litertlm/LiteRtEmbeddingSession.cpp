#include "LiteRtEmbeddingSession.h"

#include <iostream>

namespace cortexkernel::litertlm {

struct LiteRtEmbeddingSession::Impl {};

LiteRtEmbeddingSession::LiteRtEmbeddingSession(const EmbeddingSessionConfig& config) : config_(config) {
  impl_ = std::make_unique<Impl>();
  std::cerr
      << "[LiteRt] embedding inference is unavailable: LiteRT-LM public runtime headers do not expose "
         "the low-level tensor buffer APIs previously used by this adapter\n";
}

LiteRtEmbeddingSession::~LiteRtEmbeddingSession() = default;

std::vector<float> LiteRtEmbeddingSession::runInference(const std::vector<float>&) {
  std::cerr << "[LiteRt] embedding inference unavailable for current LiteRT-LM integration\n";
  return {};
}

int LiteRtEmbeddingSession::outputSize() const { return config_.embeddingDimension; }

}  // namespace cortexkernel::litertlm
