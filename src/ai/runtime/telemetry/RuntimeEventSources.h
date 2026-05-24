#pragma once

namespace cortexkernel::ai::runtime::telemetry {

// Stable `RuntimeEvent::source` identifiers for internal observability (C++ only;
// not exposed via Gluecodium). Use these constants at every publish() call site.

inline constexpr const char kLiteRtLmChatCompletion[] = "LiteRtLmChatCompletion";
inline constexpr const char kLiteRtLmChatSession[] = "LiteRtLmChatSession";
inline constexpr const char kLiteRtLmEnginePool[] = "LiteRtLmEnginePool";

}  // namespace cortexkernel::ai::runtime::telemetry
