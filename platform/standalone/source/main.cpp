#include <cortexkernel/connectors/litert/LiteRTConnector.h>
#include <cortexkernel/greeter/Greeter.h>
#include <cortexkernel/kernel/Kernel.h>
#include <greeter/version.h>

#include <cxxopts.hpp>
#include <iostream>
#include <string>
#include <unordered_map>

auto main(int argc, char **argv) -> int {
  const std::unordered_map<std::string, cortexkernel::greeter::LanguageCode>
      languages{
          {"en", cortexkernel::greeter::LanguageCode::EN},
          {"de", cortexkernel::greeter::LanguageCode::DE},
          {"es", cortexkernel::greeter::LanguageCode::ES},
          {"fr", cortexkernel::greeter::LanguageCode::FR},
      };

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
    std::cout << "CortexKernel, version " << CORTEXKERNELGREETER_VERSION
              << std::endl;
    return 0;
  }

  auto langIt = languages.find(language);
  if (langIt == languages.end()) {
    std::cerr << "unknown language code: " << language << std::endl;
    return 1;
  }

  const auto greeter = cortexkernel::greeter::Greeter::make(name);
  std::cout << greeter->greet(langIt->second) << std::endl;

  const auto kernel = cortexkernel::kernel::Kernel::make();
  std::cout << kernel->hello_world() << std::endl;

  const auto litert = cortexkernel::connectors::litert::LiteRTConnector::make();
  std::cout << litert->hello_world() << std::endl;

  return 0;
}
