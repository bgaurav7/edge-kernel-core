#include <cortexkernel/greeter/Greeter.h>
#include <fmt/format.h>

#include <string>
#include <utility>

namespace {

class GreeterImpl final : public cortexkernel::greeter::Greeter {
 public:
  explicit GreeterImpl(std::string name) : name_(std::move(name)) {}

  std::string greet(const cortexkernel::greeter::LanguageCode lang) override {
    switch (lang) {
      case cortexkernel::greeter::LanguageCode::DE:
        return fmt::format("Hallo {}!", name_);
      case cortexkernel::greeter::LanguageCode::ES:
        return fmt::format("¡Hola {}!", name_);
      case cortexkernel::greeter::LanguageCode::FR:
        return fmt::format("Bonjour {}!", name_);
      case cortexkernel::greeter::LanguageCode::EN:
      default:
        // Unknown or out-of-range LanguageCode values default to English.
        return fmt::format("Hello, {}!", name_);
    }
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
