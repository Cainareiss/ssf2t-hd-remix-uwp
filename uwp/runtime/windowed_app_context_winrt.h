#pragma once
#include <memory>
#include <rex/ui/windowed_app_context.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.UI.Core.h>

namespace rex::ui {
class WinRTWindowedAppContext final : public WindowedAppContext {
 public:
  explicit WinRTWindowedAppContext(winrt::Windows::UI::Core::CoreDispatcher dispatcher)
      : dispatcher_(std::move(dispatcher)), state_(std::make_shared<State>()) { state_->owner = this; }
  ~WinRTWindowedAppContext() override {
    // Invalidate queued dispatcher callbacks; the base drains its own queue.
    state_->owner = nullptr;
  }
  void RunMainMessageLoop() {
    using namespace winrt::Windows::UI::Core;
    while (!HasQuitFromUIThread()) {
      dispatcher_.ProcessEvents(CoreProcessEventsOption::ProcessOneAndAllPending);
      ExecutePendingFunctionsFromUIThread();
    }
  }
 protected:
  void NotifyUILoopOfPendingFunctions() override {
    auto state = state_;
    dispatcher_.RunAsync(winrt::Windows::UI::Core::CoreDispatcherPriority::Normal, [state] {
      if (state->owner) state->owner->ExecutePendingFunctionsFromUIThread();
    });
  }
  void PlatformQuitFromUIThread() override { dispatcher_.StopProcessEvents(); }
 private:
  struct State { WinRTWindowedAppContext* owner = nullptr; };
  winrt::Windows::UI::Core::CoreDispatcher dispatcher_{nullptr};
  std::shared_ptr<State> state_;
};
}  // namespace rex::ui
