#include <cortexkernel/greeter/Greeter.h>

#include <string>
#include <utility>

#include <fmt/format.h>

namespace {

class GreeterImpl final : public cortexkernel::greeter::Greeter {
 public:
  explicit GreeterImpl(std::string name) : name_(std::move(name)) {}

  std::string greet(const cortexkernel::greeter::LanguageCode lang) override {
    using cortexkernel::greeter::LanguageCode;
    // Compare with enumerators (not switch) so invalid LanguageCode values from FFI
    // do not rely on switching on a non-enumerator value.
    if (lang == LanguageCode::DE) {
      return fmt::format("Hallo {}!", name_);
    }
    if (lang == LanguageCode::ES) {
      return fmt::format("¡Hola {}!", name_);
    }
    if (lang == LanguageCode::FR) {
      return fmt::format("Bonjour {}!", name_);
    }
    // EN or unknown / invalid LanguageCode: default to English.
    return fmt::format("Hello, {}!", name_);
  }

 private:
  std::string name_;
};

}  // namespace

namespace cortexkernel::greeter {

std::shared_ptr<Greeter> Greeter::make(const std::string &name) {
  return std::make_shared<GreeterImpl>(name);
}

}  // namespace cortexkernel::greeter
