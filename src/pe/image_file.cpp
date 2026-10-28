#include "pe/image_file.hpp"

#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>

namespace bl2::pe {

ImageFile::ImageFile(const std::filesystem::path &path) : path_(path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    throw std::runtime_error(path.string() + ": cannot open");
  }
  bytes_.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  const X86pPeStatus status = x86p_pe_parse(bytes_.data(), bytes_.size(), &headers_);
  if (status != kX86pPeOk) {
    throw std::runtime_error(path.string() + ": " + x86p_pe_status_name(status));
  }
}

} // namespace bl2::pe
