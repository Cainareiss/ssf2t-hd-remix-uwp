// Native CoreWindow backend for the ReXGlue Window interface.
#include <atomic>
#include <cmath>
#include <memory>
#include <rex/ui/window.h>
#include <rex/ui/surface_win.h>
#include <winrt/Windows.Graphics.Display.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.UI.ViewManagement.h>

namespace rex::ui {
using namespace winrt::Windows::UI::Core;
using winrt::Windows::Graphics::Display::DisplayInformation;
class WindowWinRT final : public Window {
 public:
  WindowWinRT(WindowedAppContext& context, std::string_view title, uint32_t w, uint32_t h)
      : Window(context, title, w, h), paint_(std::make_shared<PaintState>()) { paint_->owner = this; }
  ~WindowWinRT() override {
    EnterDestructor();
    paint_->owner = nullptr;
    Revoke();
  }
 protected:
  bool OpenImpl() override {
    window_ = CoreWindow::GetForCurrentThread();
    if (!window_) return false;
    display_ = DisplayInformation::GetForCurrentView();
    size_ = window_.SizeChanged(winrt::auto_revoke, [this](auto const&, auto const&) { Resize(); });
    dpi_ = display_.DpiChanged(winrt::auto_revoke, [this](auto const&, auto const&) {
      WindowDestructionReceiver guard(this);
      UISetupEvent event(this);
      OnDpiChanged(event, guard);
      if (!guard.IsWindowDestroyedOrClosed()) Resize();
    });
    focus_ = window_.Activated(winrt::auto_revoke, [this](auto const&, WindowActivatedEventArgs const& args) {
      WindowDestructionReceiver guard(this);
      OnFocusUpdate(args.WindowActivationState() != CoreWindowActivationState::Deactivated, guard);
    });
    visible_ = window_.VisibilityChanged(winrt::auto_revoke, [this](auto const&, VisibilityChangedEventArgs const& args) {
      WindowDestructionReceiver guard(this);
      if (args.Visible()) OnRestored(guard); else OnMinimized(guard);
    });
    closed_ = window_.Closed(winrt::auto_revoke, [this](auto const&, auto const&) { RequestCloseImpl(); });
    down_ = window_.KeyDown(winrt::auto_revoke, [this](auto const&, KeyEventArgs const& args) { Key(args, true); });
    up_ = window_.KeyUp(winrt::auto_revoke, [this](auto const&, KeyEventArgs const& args) { Key(args, false); });
    back_ = SystemNavigationManager::GetForCurrentView().BackRequested(winrt::auto_revoke,
        [](auto const&, BackRequestedEventArgs const& args) { args.Handled(true); });
    ApplyNewFullscreen();
    ApplyNewCursorVisibility(CursorVisibility::kVisible);
    window_.Activate();
    Resize();
    WindowDestructionReceiver guard(this);
    OnFocusUpdate(true, guard);
    return true;
  }
  uint32_t GetLatestDpiImpl() const override {
    return display_ ? static_cast<uint32_t>(std::round(96.0 * display_.RawPixelsPerViewPixel())) : 96;
  }
  void RequestCloseImpl() override {
    WindowDestructionReceiver guard(this);
    OnBeforeClose(guard);
    if (guard.IsWindowDestroyed()) return;
    Revoke();
    OnAfterClose();
  }
  void ApplyNewFullscreen() override {
    auto view = winrt::Windows::UI::ViewManagement::ApplicationView::GetForCurrentView();
    if (IsFullscreen()) view.TryEnterFullScreenMode(); else view.ExitFullScreenMode();
    OnDesiredFullscreenUpdate(view.IsFullScreenMode());
  }
  void ApplyNewCursorVisibility(CursorVisibility) override {
    if (!window_) return;
    window_.PointerCursor(GetCursorVisibility() == CursorVisibility::kVisible
        ? CoreCursor(CoreCursorType::Arrow, 0) : nullptr);
  }
  std::unique_ptr<Surface> CreateSurfaceImpl(Surface::TypeFlags allowed) override {
    if (window_ && (allowed & Surface::kTypeFlag_WinRTCoreWindow))
      return std::make_unique<WinRTCoreWindowSurface>(window_);
    return nullptr;
  }
  void RequestPaintImpl() override {
    auto state = paint_;
    if (state->pending.exchange(true)) return;
    if (!app_context().CallInUIThreadDeferred([state] {
      state->pending.store(false);
      if (state->owner) state->owner->OnPaint();
    })) state->pending.store(false);
  }
 private:
  struct PaintState { WindowWinRT* owner = nullptr; std::atomic<bool> pending{false}; };
  void Resize() {
    WinRTCoreWindowSurface surface(window_);
    uint32_t width = 0, height = 0;
    surface.GetSize(width, height);
    WindowDestructionReceiver guard(this);
    OnActualSizeUpdate(width, height, guard);
  }
  void Key(KeyEventArgs const& args, bool down) {
    const auto state = args.KeyStatus();
    auto held = [this](winrt::Windows::System::VirtualKey key) {
      return (window_.GetKeyState(key) & CoreVirtualKeyStates::Down) != CoreVirtualKeyStates::None;
    };
    using VK = winrt::Windows::System::VirtualKey;
    KeyEvent event(this, static_cast<VirtualKey>(args.VirtualKey()), state.RepeatCount,
                   state.WasKeyDown, held(VK::Shift), held(VK::Control), held(VK::Menu),
                   held(VK::LeftWindows) || held(VK::RightWindows));
    WindowDestructionReceiver guard(this);
    if (down) OnKeyDown(event, guard); else OnKeyUp(event, guard);
    args.Handled(event.is_handled());
  }
  void Revoke() {
    size_.revoke(); dpi_.revoke(); focus_.revoke(); visible_.revoke(); closed_.revoke();
    down_.revoke(); up_.revoke(); back_.revoke();
    window_ = nullptr; display_ = nullptr;
  }
  std::shared_ptr<PaintState> paint_;
  CoreWindow window_{nullptr};
  DisplayInformation display_{nullptr};
  CoreWindow::SizeChanged_revoker size_;
  DisplayInformation::DpiChanged_revoker dpi_;
  CoreWindow::Activated_revoker focus_;
  CoreWindow::VisibilityChanged_revoker visible_;
  CoreWindow::Closed_revoker closed_;
  CoreWindow::KeyDown_revoker down_;
  CoreWindow::KeyUp_revoker up_;
  SystemNavigationManager::BackRequested_revoker back_;
};

std::unique_ptr<Window> Window::Create(WindowedAppContext& context, std::string_view title,
                                     uint32_t width, uint32_t height) {
  return std::make_unique<WindowWinRT>(context, title, width, height);
}
}  // namespace rex::ui
