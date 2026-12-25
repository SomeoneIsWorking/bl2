#include "steam/steam_saves.hpp"

#include "win32guest/files/known_folders.hpp"

#include <lucent/log.h>
#include <lucent/text.h>

#include <array>
#include <string>
#include <string_view>

namespace bl2::steam {
namespace {

constexpr std::array<std::string_view, 5> kSaves = {"Documents", "My Games", "Borderlands 2", "WillowGame", "SaveData"};

// `name` in `folder` in whatever case it is there; as written when it is not.
std::filesystem::path entry(const std::filesystem::path &folder, std::string_view name) {
  std::error_code none;
  for (const auto &found : std::filesystem::directory_iterator(folder, none)) {
    if (lucent::text::ascii_iequals(found.path().filename().string(), name)) {
      return found.path();
    }
  }
  return folder / name;
}

} // namespace

win32guest::files::Mount steam_saves(const std::filesystem::path &windows_user, std::uint64_t account) {
  const std::string id = std::to_string(account);
  std::filesystem::path host = windows_user;
  std::string guest(win32guest::files::kProfileFolder);
  for (const std::string_view part : kSaves) {
    host = entry(host, part);
    guest.append("\\").append(part);
  }
  const std::filesystem::path kept = host / (id + "-before-native-port");
  host /= id;
  guest.append("\\").append(id);
  std::filesystem::create_directories(host);
  if (!std::filesystem::exists(kept)) {
    // Under another name until it is whole.
    std::filesystem::path part = kept;
    part += ".part";
    std::filesystem::remove_all(part);
    std::filesystem::copy(host, part, std::filesystem::copy_options::recursive);
    std::filesystem::rename(part, kept);
    lucent::info("steam", "the saves as they were are in {}", kept.string());
  }
  lucent::info("steam", "saves in {}", host.string());
  return {.guest_root = guest, .host_root = host, .writable = true};
}

} // namespace bl2::steam
