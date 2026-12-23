#include "report/bug_reports.hpp"

#include "image/png_image.hpp"
#include "report/bug_report_form.hpp"
#include "report/form_window.hpp"
#include "title/engine_objects.hpp"
#include "title/retail_build.hpp"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_keyboard.h>
#include <lucent/content.h>
#include <lucent/log.h>
#include <lucent/platform.h>

#include <algorithm>
#include <format>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace bl2::report {
namespace {

using lucent::bug_report::AttachmentRole;
using lucent::bug_report::Draft;
using win32guest::d3d9::CapturedFrame;
using win32guest::process::Process;

constexpr std::string_view kApplication = "bl2";
constexpr std::string_view kChannel = "bug-report";
// How long a report waits for the guest's next frame; a guest that presents none in that time gets
// a report without a screenshot.
constexpr std::chrono::seconds kFrameWait{3};
constexpr std::string_view kScreenFile = "screen.png";
constexpr std::string_view kRunLogFile = "bl2native.log";
constexpr std::string_view kGameLogFile = "Launch.log";

// `text` as one word of a POSIX shell command.
std::string shell_word(std::string_view text) {
  const bool plain = !text.empty() && std::ranges::all_of(text, [](char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
           std::string_view("/._-=:,+@%").find(c) != std::string_view::npos;
  });
  if (plain) {
    return std::string(text);
  }
  std::string word = "'";
  for (const char c : text) {
    word += c == '\'' ? std::string("'\\''") : std::string(1, c);
  }
  return word + "'";
}

void attach(Draft &draft, std::string_view file, AttachmentRole role, std::string_view label) {
  if (std::string error; !draft.attach(file, role, label, error)) {
    throw std::runtime_error(error);
  }
}

std::filesystem::path attachment_path(const Draft &draft, std::string_view file) {
  std::string error;
  std::optional<std::filesystem::path> path = draft.path_for(file, error);
  if (!path) {
    throw std::runtime_error(error);
  }
  return *path;
}

// A copy of the file at `source` attached as Context; nothing when there is no such file.
void attach_copy(Draft &draft, const std::filesystem::path &source, std::string_view file, std::string_view label) {
  std::error_code error;
  if (source.empty() || !std::filesystem::is_regular_file(source, error)) {
    return;
  }
  if (!std::filesystem::copy_file(source, attachment_path(draft, file), error)) {
    lucent::warn(kChannel, "cannot copy {} into the report: {}", source.string(), error.message());
    return;
  }
  attach(draft, file, AttachmentRole::Context, label);
}

// The host window behind the guest's active window, where a key the control channel pushed lands.
SDL_Window *game_window(Process &process, std::uint32_t window_id) {
  if (SDL_Window *window = SDL_GetWindowFromID(window_id)) {
    return window;
  }
  const std::shared_ptr<win32guest::user::Window> active =
      process.windows().get(process.windows().role(win32guest::user::WindowRole::Active));
  return active ? active->host() : nullptr;
}

std::string joined(const std::vector<std::string> &lines, std::string_view separator) {
  std::string text;
  for (const std::string &line : lines) {
    text += (text.empty() ? "" : std::string(separator)) + line;
  }
  return text;
}

} // namespace

BugReports::BugReports(const config::RunConfig &config,
                       std::filesystem::path root,
                       win32guest::d3d9::FrameCapture &frames)
    : config_(config), root_(std::move(root)), frames_(frames), request_event_(SDL_RegisterEvents(1)) {
  Draft::prune_abandoned(root_);
  if (request_event_ == 0) {
    lucent::warn(kChannel, "no SDL event number is left; the control channel cannot request reports");
  }
  if (config_.bug_report_key) {
    lucent::info(kChannel,
                 "{} opens a bug report, saved under {}",
                 SDL_GetScancodeName(*config_.bug_report_key),
                 root_.string());
  }
}

bool BugReports::take(Process &process, const SDL_Event &event) {
  if (request_event_ != 0 && event.type == request_event_) {
    answer_requests(process);
    return true;
  }
  if (event.type == SDL_EVENT_KEY_UP && held_.erase(event.key.scancode) != 0) {
    return true;
  }
  if (!config_.bug_report_key || (event.type != SDL_EVENT_KEY_DOWN && event.type != SDL_EVENT_KEY_UP) ||
      event.key.scancode != *config_.bug_report_key) {
    return false;
  }
  if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
    run_form(process, event.key.windowID);
  }
  return true;
}

Outcome BugReports::request(lucent::bug_report::PlayerText text, std::chrono::seconds timeout) {
  if (request_event_ == 0) {
    return {.folder = std::nullopt, .error = "the control channel cannot reach the game's main thread"};
  }
  auto request = std::make_shared<Request>(Request{.text = std::move(text), .outcome = {}});
  std::future<Outcome> outcome = request->outcome.get_future();
  {
    const std::lock_guard lock(mutex_);
    requests_.push_back(request);
  }
  const auto withdraw = [&] {
    const std::lock_guard lock(mutex_);
    const auto queued = std::ranges::find(requests_, request);
    if (queued == requests_.end()) {
      return false;
    }
    requests_.erase(queued);
    return true;
  };
  SDL_Event event{};
  event.type = request_event_;
  if (!SDL_PushEvent(&event) && withdraw()) {
    return {.folder = std::nullopt, .error = std::format("no host event queue: {}", SDL_GetError())};
  }
  if (outcome.wait_for(timeout) != std::future_status::ready && withdraw()) {
    return {.folder = std::nullopt,
            .error = std::format("the game did not take the request within {} s", timeout.count())};
  }
  // Taken: the main thread finishes it.
  return outcome.get();
}

std::shared_ptr<BugReports::Request> BugReports::next_request() {
  const std::lock_guard lock(mutex_);
  if (requests_.empty()) {
    return nullptr;
  }
  std::shared_ptr<Request> request = std::move(requests_.front());
  requests_.pop_front();
  return request;
}

void BugReports::answer_requests(Process &process) {
  while (const std::shared_ptr<Request> request = next_request()) {
    lucent::info(kChannel, "the control channel asks for a report; the game is paused");
    const std::optional<CapturedFrame> frame = frozen_frame(process);
    const win32guest::time::GuestClock::Pause paused(process.clock());
    std::optional<Draft> draft = begin(process, "the control channel", frame);
    request->outcome.set_value(draft ? commit(*draft, request->text)
                                     : Outcome{.folder = std::nullopt, .error = "the report could not be opened"});
  }
}

std::optional<CapturedFrame> BugReports::frozen_frame(Process &process) {
  std::optional<CapturedFrame> frame;
  {
    const win32guest::process::GuestLock::Released released(process.guest_lock());
    frame = frames_.next(kFrameWait);
  }
  if (!frame) {
    lucent::warn(kChannel, "the game presented no frame within {} s; the report has no screenshot", kFrameWait.count());
  }
  return frame;
}

std::optional<Draft>
BugReports::begin(Process &process, std::string_view opened_by, const std::optional<CapturedFrame> &frame) {
  std::string error;
  std::optional<Draft> draft = Draft::open(root_, kApplication, std::chrono::system_clock::now(), error);
  if (!draft) {
    lucent::error(kChannel, "cannot open a report under {}: {}", root_.string(), error);
    return std::nullopt;
  }
  try {
    capture(*draft, process, opened_by, frame);
  } catch (const std::exception &failure) {
    lucent::error(kChannel, "cannot capture the report: {}", failure.what());
    draft->discard();
    return std::nullopt;
  }
  lucent::debug(kChannel, "draft {}", draft->directory().string());
  return draft;
}

void BugReports::capture(Draft &draft,
                         Process &process,
                         std::string_view opened_by,
                         const std::optional<CapturedFrame> &frame) {
  if (frame) {
    const std::string png = image::png_from_bgra(frame->bgra, frame->width, frame->height);
    std::string error;
    if (!lucent::platform::write_file_atomically(attachment_path(draft, kScreenFile), png, error)) {
      throw std::runtime_error(error);
    }
    attach(draft, kScreenFile, AttachmentRole::Screenshot, "the frame the game presented as the report opened");
  }
  attach_copy(draft, config_.log_file, kRunLogFile, "bl2native's log to this moment (LUCENT_LOG_FILE)");
  attach_copy(draft,
              config_.guest_profile / title::kGameLogRelativePath,
              kGameLogFile,
              "the game's own log (UE3 Launch.log) to this moment");

  draft.add_fact("opened by", opened_by);
  draft.add_fact("game", std::format("{} SHA-256 {}", config_.executable.string(), title::kExeSha256));
  if (const std::optional<std::filesystem::path> self = lucent::platform::executable_path()) {
    std::string error;
    const auto digest = lucent::content::sha256_file(*self, error);
    draft.add_fact("bl2native",
                   std::format("{} SHA-256 {}", self->string(), digest ? lucent::content::sha256_hex(*digest) : error));
  }
  const std::chrono::duration<double> uptime = std::chrono::steady_clock::now() - started_;
  draft.add_fact("uptime", std::format("{:.1f} s", uptime.count()));
  draft.add_fact("frames presented", std::to_string(frames_.presented()));
  if (const std::optional<title::LoadedObjects> loaded = title::loaded_objects(process.memory())) {
    draft.add_fact("worlds", loaded->worlds.empty() ? std::string("none loaded") : joined(loaded->worlds, ", "));
    draft.add_fact("objects", std::to_string(loaded->count));
  } else {
    draft.add_fact("worlds", "g_Objects is not set up yet");
  }
  draft.add_fact("hidden window", config_.hidden_windows ? "yes" : "no");
  draft.add_fact("game arguments", config_.guest_arguments.empty() ? std::string("none") : config_.guest_arguments);
  draft.add_fact("guest profile", config_.guest_profile.string());
  for (const auto &[name, value] : config_.environment) {
    draft.add_fact(name, value);
  }

  std::string command;
  for (const auto &[name, value] : config_.environment) {
    command += name + "=" + shell_word(value) + " ";
  }
  for (const std::string &argument : config_.command) {
    command += (argument == config_.command.front() ? "" : " ") + shell_word(argument);
  }
  draft.set_reproduction(lucent::bug_report::Reproduction{
      .summary = "starts the same build of bl2native on the same install with the same configuration",
      .steps = {"build bl2native from the bl2 checkout whose binary has the SHA-256 in the facts",
                "run the command; the guest profile in the facts holds the saves and settings the run used",
                "play to the moment the description and the screenshot show"},
      .command = std::move(command),
  });
}

Outcome BugReports::commit(Draft &draft, const lucent::bug_report::PlayerText &text) {
  Outcome outcome;
  outcome.folder = draft.commit(text, outcome.error);
  if (outcome.folder) {
    lucent::info(kChannel, "saved {}", outcome.folder->string());
  } else {
    lucent::info(kChannel, "the report was refused: {}", outcome.error);
  }
  return outcome;
}

void BugReports::run_form(Process &process, std::uint32_t window_id) {
  lucent::info(kChannel, "the game is paused for a bug report");
  hold_form(process, window_id);
  lucent::info(kChannel, "the game resumes");
  // Requests that arrived after the one the form took.
  answer_requests(process);
}

void BugReports::hold_form(Process &process, std::uint32_t window_id) {
  const std::optional<CapturedFrame> frame = frozen_frame(process);
  // From here the guest is held until the form closes; its counters stand still with it.
  const win32guest::time::GuestClock::Pause paused(process.clock());
  std::optional<Draft> draft = begin(process, "the hotkey", frame);
  if (!draft) {
    return;
  }
  BugReportForm form(root_.string());
  std::optional<FormWindow> window;
  if (!config_.hidden_windows) {
    if (SDL_Window *parent = game_window(process, window_id)) {
      window = FormWindow::open(*parent, frame);
    }
  }
  std::vector<std::string> shown;
  const auto show = [&] {
    std::vector<std::string> lines = form.lines();
    if (window) {
      window->draw(lines);
    }
    if (lines != shown) {
      lucent::debug(kChannel, "form: {}", joined(lines, " | "));
      shown = std::move(lines);
    }
  };
  show();
  for (;;) {
    SDL_Event event;
    if (!SDL_WaitEvent(&event)) {
      lucent::error(kChannel, "the form lost the host's events: {}; the report is discarded", SDL_GetError());
      draft->discard();
      return;
    }
    if (request_event_ != 0 && event.type == request_event_) {
      // The control channel's words for the open form.
      const std::shared_ptr<Request> request = next_request();
      if (!request) {
        continue;
      }
      Outcome outcome = commit(*draft, request->text);
      const bool saved = outcome.folder.has_value();
      if (!saved) {
        form.refuse(outcome.error);
      }
      request->outcome.set_value(std::move(outcome));
      if (saved) {
        break;
      }
      show();
      continue;
    }
    if (event.type == SDL_EVENT_KEY_DOWN) {
      held_.insert(event.key.scancode);
    } else if (event.type == SDL_EVENT_KEY_UP) {
      held_.erase(event.key.scancode);
    }
    if (event.type == SDL_EVENT_WINDOW_EXPOSED) {
      show();
      continue;
    }
    const std::optional<BugReportForm::Outcome> outcome = form.handle(event);
    if (outcome == BugReportForm::Outcome::Discard) {
      draft->discard();
      lucent::info(kChannel, "the report was discarded");
      break;
    }
    if (outcome == BugReportForm::Outcome::Save) {
      const Outcome saved = commit(*draft, form.text());
      if (saved.folder) {
        break;
      }
      form.refuse(saved.error);
    }
    if (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_TEXT_INPUT) {
      show();
    }
  }
}

} // namespace bl2::report
