#pragma once

#include "config/run_config.hpp"

#include "win32guest/d3d9/frame_capture.hpp"
#include "win32guest/process/host_event_filter.hpp"
#include "win32guest/process/process.hpp"

#include <SDL3/SDL_scancode.h>
#include <lucent/bug_report.h>

#include <chrono>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>

namespace bl2::report {

// What a report request ends in: the committed report's folder, or why there is none.
struct Outcome {
  std::optional<std::filesystem::path> folder;
  std::string error;
};

// The in-game bug report (plan 0010). The hotkey freezes the game and opens the form over it; the
// control channel's request takes the same path with the player's words given. Either way the guest
// is paused from the moment the request is seen until the report is saved or discarded: this is a
// host event filter, so it runs on the main thread with the guest lock held. Lucent's Draft owns the
// folder under `<user data>/bug-reports`; this owns what is captured into it.
class BugReports final : public win32guest::process::HostEventFilter {
public:
  static constexpr const char *kDirectoryName = "bug-reports";

  // Removes drafts a previous run left. `frames` is the bridge's, which outlives this.
  BugReports(const config::RunConfig &config, std::filesystem::path root, win32guest::d3d9::FrameCapture &frames);

  bool take(win32guest::process::Process &process, const SDL_Event &event) override;

  // From any thread but the main one: a report with `text`, made on the main thread as the hotkey's
  // is; when the form is open, its report is committed with `text`. Waits up to `timeout` for the
  // main thread to take it.
  Outcome request(lucent::bug_report::PlayerText text, std::chrono::seconds timeout);

private:
  struct Request {
    lucent::bug_report::PlayerText text;
    std::promise<Outcome> outcome;
  };

  // A draft filled from this moment and `frame`, or nothing with the reason logged.
  std::optional<lucent::bug_report::Draft> begin(win32guest::process::Process &process,
                                                 std::string_view opened_by,
                                                 const std::optional<win32guest::d3d9::CapturedFrame> &frame);
  void capture(lucent::bug_report::Draft &draft,
               win32guest::process::Process &process,
               std::string_view opened_by,
               const std::optional<win32guest::d3d9::CapturedFrame> &frame);
  // The hotkey's report, then any request that arrived while its form was open.
  void run_form(win32guest::process::Process &process, std::uint32_t window_id);
  // Captures the next frame, then holds the guest and its clock while the form runs, until the
  // report is saved or discarded. The form's window closes before it returns.
  void hold_form(win32guest::process::Process &process, std::uint32_t window_id);
  // Requests the control channel queued, each committed with its own draft.
  void answer_requests(win32guest::process::Process &process);
  std::shared_ptr<Request> next_request();
  static Outcome commit(lucent::bug_report::Draft &draft, const lucent::bug_report::PlayerText &text);
  // The frame the guest presents next, with the guest lock released until it does.
  std::optional<win32guest::d3d9::CapturedFrame> frozen_frame(win32guest::process::Process &process);

  const config::RunConfig &config_;
  std::filesystem::path root_;
  win32guest::d3d9::FrameCapture &frames_;
  std::chrono::steady_clock::time_point started_ = std::chrono::steady_clock::now();
  // The SDL event a request pushes to reach the main thread.
  std::uint32_t request_event_ = 0;
  // Keys pressed while the form had the keyboard and not yet released: their releases are the
  // form's too, so the guest never sees a release without its press.
  std::set<SDL_Scancode> held_;
  std::mutex mutex_;
  std::deque<std::shared_ptr<Request>> requests_;
};

} // namespace bl2::report
