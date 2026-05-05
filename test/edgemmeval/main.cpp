#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>

#include "c/litert_lm_logging.h"

int main(int argc, char** argv) {
    // Suppress verbose LiteRT-LM init output (jinja_prompt_template, section listings).
    // 0=INFO 1=WARNING 2=ERROR 3=FATAL
    litert_lm_set_min_log_level(2);

    doctest::Context ctx;
    ctx.applyCommandLine(argc, argv);
    return ctx.run();
}
