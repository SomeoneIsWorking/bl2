#include "suspend/build_identity.hpp"

#if defined(__linux__)
#include <link.h>

#include <cstdint>
#include <cstring>
#include <format>
#include <span>
#include <string_view>
#endif

namespace bl2::suspend {

#if defined(__linux__)
namespace {

struct Search {
  std::uintptr_t inside; // an address in the program or library that is asked about
  std::string found;
};

constexpr std::size_t kNoteAlignment = 4;

std::size_t aligned(std::size_t size) {
  return (size + kNoteAlignment - 1) / kNoteAlignment * kNoteAlignment;
}

// The build ID among the notes of one segment; empty when it is not there.
std::string build_id(std::span<const std::uint8_t> notes) {
  while (notes.size() >= sizeof(ElfW(Nhdr))) {
    ElfW(Nhdr) header;
    std::memcpy(&header, notes.data(), sizeof(header));
    const std::size_t name = sizeof(header);
    const std::size_t content = name + aligned(header.n_namesz);
    const std::size_t end = content + aligned(header.n_descsz);
    if (end > notes.size()) {
      break;
    }
    const std::string_view owner(reinterpret_cast<const char *>(notes.data()) + name, header.n_namesz);
    if (header.n_type == NT_GNU_BUILD_ID && owner == std::string_view("GNU\0", 4)) {
      std::string text;
      for (const std::uint8_t byte : notes.subspan(content, header.n_descsz)) {
        text += std::format("{:02x}", byte);
      }
      return text;
    }
    notes = notes.subspan(end);
  }
  return {};
}

int look(dl_phdr_info *object, std::size_t /*size*/, void *user) {
  auto &search = *static_cast<Search *>(user);
  const std::span headers(object->dlpi_phdr, object->dlpi_phnum);
  bool here = false;
  for (const auto &header : headers) {
    const std::uintptr_t start = object->dlpi_addr + header.p_vaddr;
    here = here || (header.p_type == PT_LOAD && search.inside >= start && search.inside - start < header.p_memsz);
  }
  if (!here) {
    return 0;
  }
  for (const auto &header : headers) {
    if (header.p_type == PT_NOTE && search.found.empty()) {
      search.found =
          build_id({reinterpret_cast<const std::uint8_t *>(object->dlpi_addr + header.p_vaddr), header.p_memsz});
    }
  }
  return 1;
}

} // namespace

std::string build_identity() {
  Search search{.inside = reinterpret_cast<std::uintptr_t>(&look), .found = {}};
  dl_iterate_phdr(look, &search);
  return search.found;
}
#else
std::string build_identity() {
  return {};
}
#endif

} // namespace bl2::suspend
