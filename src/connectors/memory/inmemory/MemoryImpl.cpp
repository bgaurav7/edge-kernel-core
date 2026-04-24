#include <cortexkernel/connectors/memory/inmemory/Memory.h>
#include <fmt/format.h>

#include <string>
#include <utility>

namespace {

class MemoryImpl final
    : public cortexkernel::connectors::memory::inmemory::Memory {
 public:
  explicit MemoryImpl(std::string name) : name_(std::move(name)) {}

  std::string greet(
      const cortexkernel::connectors::memory::inmemory::LanguageCode lang)
      override {
    using cortexkernel::connectors::memory::inmemory::LanguageCode;
    // Compare with enumerators (not switch) so invalid LanguageCode values from
    // FFI do not rely on switching on a non-enumerator value.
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

namespace cortexkernel::connectors::memory::inmemory {

std::shared_ptr<Memory> Memory::make(const std::string &name) {
  return std::make_shared<MemoryImpl>(name);
}

}  // namespace cortexkernel::connectors::memory::inmemory
