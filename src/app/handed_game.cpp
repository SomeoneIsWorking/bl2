#include "app/handed_game.hpp"

#include "title/retail_build.hpp"

#include "win32guest/image/image_file.hpp"

#include <android_port/handed_files.h>

#include <exception>
#include <stdexcept>

namespace bl2::app {
namespace {

// The names tools/bl2/android_set_up.py hands them over by.
constexpr const char *kInstall = "Borderlands2";
constexpr const char *kSystem32 = "system32";
constexpr const char *kManifest = "appmanifest_49520.acf"; // which DLC and language; Steam's, if there was one

void require_game(const std::filesystem::path &folder, const std::filesystem::path &system32) {
  const std::filesystem::path executable = folder / kInstall / title::kExeRelativePath;
  if (!std::filesystem::is_regular_file(executable)) {
    throw std::runtime_error("no " + std::string(kInstall) + "/" + std::string(title::kExeRelativePath) +
                             " among the files");
  }
  title::require_retail_build(win32guest::image::ImageFile(executable));
  if (!std::filesystem::is_directory(folder / kSystem32) && !std::filesystem::is_directory(system32)) {
    throw std::runtime_error("no " + std::string(kSystem32) + " folder among the files");
  }
}

} // namespace

std::optional<GameFiles> game_in(const std::filesystem::path &external) {
  // As Steam lays its library out, which the game's own services expect above the install.
  GameFiles game{.install = external / "steamapps/common/Borderlands 2", .system32 = external / kSystem32};
  if (std::filesystem::is_directory(game.install)) { // moved last, so the rest is there too
    return game;
  }
  const android_port::HandedFiles handed(external);
  if (!handed.waiting()) {
    return std::nullopt;
  }
  const auto take = [&handed](const char *name, const std::filesystem::path &place) {
    std::string reason;
    // Gone when a start cut short had moved it already.
    if (std::filesystem::exists(handed.folder() / name) && !handed.take(name, place, reason)) {
      throw std::runtime_error(reason);
    }
  };
  try {
    require_game(handed.folder(), game.system32);
    take(kManifest, game.install.parent_path().parent_path() / kManifest);
    take(kSystem32, game.system32);
    take(kInstall, game.install);
  } catch (const std::exception &failure) {
    handed.refuse(failure.what());
    throw;
  }
  static_cast<void>(handed.done());
  return game;
}

} // namespace bl2::app
