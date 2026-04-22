#include <cortexkernel/connectors/ai/litert/LiteRTConnector.h>
#include <cortexkernel/kernel/Kernel.h>
#include <cortexkernel/memory/Memory.h>
#include <memory/version.h>

#include <cxxopts.hpp>
#include <iostream>
#include <string>
#include <string_view>

namespace {

// Maps CLI language codes to LanguageCode without hash-map overhead for four
// values.
bool ParseLanguageCode(std::string_view code,
                       cortexkernel::memory::LanguageCode* lang_out) {
  if (code == "en") {
    *lang_out = cortexkernel::memory::LanguageCode::EN;
    return true;
  }
  if (code == "de") {
    *lang_out = cortexkernel::memory::LanguageCode::DE;
    return true;
  }
  if (code == "es") {
    *lang_out = cortexkernel::memory::LanguageCode::ES;
    return true;
  }
  if (code == "fr") {
    *lang_out = cortexkernel::memory::LanguageCode::FR;
    return true;
  }
  return false;
}

}  // namespace

int main(int argc, char* argv[]) {
  cxxopts::Options options(*argv, "A program to welcome the world!");

  std::string language;
  std::string name;

  // clang-format off
  options.add_options()
    ("h,help", "Show help")
    ("v,version", "Print the current version number")
    ("n,name", "Name to greet", cxxopts::value(name)->default_value("World"))
    ("l,lang", "Language code to use", cxxopts::value(language)->default_value("en"))
  ;
  // clang-format on

  auto result = options.parse(argc, argv);

  if (result["help"].as<bool>()) {
    std::cout << options.help() << std::endl;
    return 0;
  }

  if (result["version"].as<bool>()) {
    std::cout << "CortexKernel, version " << CORTEXKERNELMEMORY_VERSION
              << std::endl;
    return 0;
  }

  cortexkernel::memory::LanguageCode lang{};
  if (!ParseLanguageCode(language, &lang)) {
    std::cerr << "unknown language code: " << language << std::endl;
    return 1;
  }

  const auto memory = cortexkernel::memory::Memory::make(name);
  std::cout << memory->greet(lang) << std::endl;

  const auto kernel = cortexkernel::kernel::Kernel::make();
  std::cout << kernel->hello_world() << std::endl;

  const auto litert = cortexkernel::connectors::ai::litert::LiteRTConnector::make();
  std::cout << litert->hello_world() << std::endl;

  return 0;
}
