#include "title/retail_build.hpp"

#include <lucent/content.h>

#include <iterator>
#include <stdexcept>

namespace bl2::title {

void require_retail_build(const win32guest::image::ImageFile &file) {
  const std::string digest = lucent::content::sha256_hex(lucent::content::sha256(std::as_bytes(file.bytes())));
  if (digest != kExeSha256) {
    throw std::runtime_error(file.path().string() + " has SHA-256 " + digest + ", not the supported build " +
                             std::string(kExeSha256));
  }
}

std::filesystem::path install_root(const std::filesystem::path &executable) {
  const std::filesystem::path relative(kExeRelativePath);
  std::filesystem::path root = std::filesystem::absolute(executable);
  for (auto depth = std::distance(relative.begin(), relative.end()); depth > 0; --depth) {
    root = root.parent_path();
  }
  return root;
}

} // namespace bl2::title
