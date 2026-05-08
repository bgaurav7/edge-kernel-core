#pragma once

namespace cortexkernel::litertlm {

// Minimal 1×1 white JPEG (JFIF 1.01, 72 dpi, 3-component baseline DCT).
// Used by the vision probe in defaultCreator to detect Fail-mode-B silently:
// engine CreateDefault returns OK, but SendMessage crashes on the first call
// (e.g. Pixel 8 Pro Tensor G3 without OpenCL, or iOS wrong-arch Metal dylib).
//
// Verified with: echo "<value>" | base64 -d | file -   → JPEG image data
// Override via EngineConfig::probeImageBase64 in tests to supply a custom image.
inline constexpr const char kDefaultProbeImageBase64[] =
    "/9j/4AAQSkZJRgABAQEASABIAAD/2wBDAAgGBgcGBQgHBwcJCQgKDBQNDAsLDB"
    "kSEw8UHRofHh0aHBwgJC4nICIsIxwcKDcpLDAxNDQ0Hyc5PTgyPC4zNDL/2wBD"
    "AQkJCQwLDBgNDRgyIRwhMjIyMjIyMjIyMjIyMjIyMjIyMjIyMjIyMjIyMjIyMj"
    "IyMjIyMjIyMjIyMjIyMjL/wAARCAABAAEDASIAAhEBAxEB/8QAFgABAQEAAAAA"
    "AAAAAAAAAAAAAAcH/xAAUEAEAAAAAAAAAAAAAAAAAAAAA/8QAFAEBAAAAAAAAAA"
    "AAAAAAAAAAP/8QAFBEBAAAAAAAAAAAAAAAAAAAAAP/aAAwDAQACEQMRAD8AKwAB/9k=";

}  // namespace cortexkernel::litertlm
