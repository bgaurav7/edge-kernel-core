#pragma once

#include <vector>
#include <string>

namespace cortexkernel::ai::runtime {

/**
 * BackendCapabilities: Formal capability matrix for backends.
 * Allows ModelOrchestrator to make intelligent routing decisions.
 */
struct BackendCapabilities {
  bool supports_streaming = true;
  bool supports_kv_reuse = true;
  bool supports_vision = false;
  bool supports_audio = false;
  bool supports_embeddings = false;
  bool supports_tools = false;
  bool supports_speculative_decoding = false;
  bool supports_structured_output = false;
  bool supports_thinking = false;
  bool supports_sessions = true;

  // Supported file extensions (e.g. ".tflite", ".gguf", ".onnx")
  std::vector<std::string> supported_extensions;
};

}  // namespace cortexkernel::ai::runtime
