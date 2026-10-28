#include "title/retail_build.hpp"

#include <lucent/content.h>

#include <stdexcept>

namespace bl2::title {

void require_retail_build(const pe::ImageFile &file) {
  const std::string digest = lucent::content::sha256_hex(lucent::content::sha256(std::as_bytes(file.bytes())));
  if (digest != kExeSha256) {
    throw std::runtime_error(file.path().string() + " has SHA-256 " + digest + ", not the supported build " +
                             std::string(kExeSha256));
  }
}

} // namespace bl2::title
