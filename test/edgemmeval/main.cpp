#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>

#include "runtime/util/logging.h"
#include "testutil/RuntimeTestBootstrap.h"

int main(int argc, char** argv) {
  TestUtil::ensureRuntimeBootstrapped();
  // Suppress verbose LiteRT-LM init output (jinja_prompt_template, section
  // listings).
  litert::lm::SetMinLogSeverity(litert::lm::LogSeverity::kError);

  doctest::Context ctx;
  ctx.applyCommandLine(argc, argv);
  return ctx.run();
}
