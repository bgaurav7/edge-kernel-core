#include "LiteRtEmbeddingSession.h"

#if __has_include("litert/cc/litert_compiled_model.h")
#include "litert/cc/litert_compiled_model.h"
#include "litert/cc/litert_environment.h"
#include "litert/cc/litert_model.h"
#include "litert/cc/litert_tensor_buffer.h"
#endif

#include <iostream>

namespace cortexkernel::litert {

#if __has_include("litert/cc/litert_compiled_model.h")
struct LiteRtEmbeddingSession::Impl {
  ::litert::Environment env;
  ::litert::Model model;
  ::litert::CompiledModel compiled;
};

LiteRtEmbeddingSession::LiteRtEmbeddingSession(const EmbeddingSessionConfig& config) : config_(config) {
  impl_ = std::make_unique<Impl>();
  auto env = ::litert::Environment::Create({});
  if (!env.ok()) return;
  impl_->env = std::move(*env);
  auto model = ::litert::Model::CreateFromFile(config.modelPath);
  if (!model.ok()) return;
  impl_->model = std::move(*model);
  auto compiled =
      ::litert::CompiledModel::Create(impl_->env, impl_->model, kLiteRtHwAcceleratorCpu);
  if (!compiled.ok()) return;
  impl_->compiled = std::move(*compiled);
}

LiteRtEmbeddingSession::~LiteRtEmbeddingSession() = default;

std::vector<float> LiteRtEmbeddingSession::runInference(const std::vector<float>& inputData) {
  if (!impl_) return {};
  std::vector<float> output(static_cast<size_t>(config_.embeddingDimension), 0.0f);
  auto inputs = impl_->compiled.CreateInputBuffers();
  auto outputs = impl_->compiled.CreateOutputBuffers();
  if (!inputs.ok() || !outputs.ok()) {
    return {};
  }

  (*inputs)[0].Write<float>(inputData.data(), inputData.size() * sizeof(float));
  auto runStatus = impl_->compiled.Run(*inputs, *outputs);
  if (!runStatus.ok()) {
    return {};
  }

  (*outputs)[0].Read<float>(output.data(), output.size() * sizeof(float));
  return output;
}

int LiteRtEmbeddingSession::outputSize() const { return config_.embeddingDimension; }
#else
struct LiteRtEmbeddingSession::Impl {};

LiteRtEmbeddingSession::LiteRtEmbeddingSession(const EmbeddingSessionConfig& config) : config_(config) {
  std::cerr << "[LiteRt] embedding SDK headers unavailable\n";  // TODO: replace with project logger
}

LiteRtEmbeddingSession::~LiteRtEmbeddingSession() = default;

std::vector<float> LiteRtEmbeddingSession::runInference(const std::vector<float>&) { return {}; }

int LiteRtEmbeddingSession::outputSize() const { return config_.embeddingDimension; }
#endif

}  // namespace cortexkernel::litert
