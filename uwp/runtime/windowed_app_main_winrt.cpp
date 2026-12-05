// IFrameworkView entry point. Links to the real REX_DEFINE_APP game factory.
// Intentionally not included in the standalone XAML diagnostic package.
#include <windows.h>
#include <rex/cvar.h>
#include <rex/logging/api.h>
#include <rex/logging.h>
#include <rex/platform/uwp_kernel.h>
#include <winrt/Windows.Storage.h>
#include <rex/ui/windowed_app.h>
#include "windowed_app_context_winrt.h"
#include <winrt/Windows.ApplicationModel.Core.h>
#include <winrt/Windows.ApplicationModel.Activation.h>
#include <winrt/Windows.UI.Core.h>

using namespace winrt;
using namespace Windows::ApplicationModel::Core;
using namespace Windows::UI::Core;
namespace {
struct GameView : implements<GameView, IFrameworkView> {
  CoreWindow window{nullptr};
  std::unique_ptr<rex::ui::WinRTWindowedAppContext> context;
  CoreApplicationView::Activated_revoker activated;
  CoreWindow::Closed_revoker closed;
  void Initialize(CoreApplicationView const& view) {
    activated = view.Activated(auto_revoke, [this](auto const&, auto const&) {
      if (window) window.Activate();
    });
  }
  void SetWindow(CoreWindow const& value) {
    window = value;
    context = std::make_unique<rex::ui::WinRTWindowedAppContext>(window.Dispatcher());
    closed = window.Closed(auto_revoke, [this](auto const&, auto const&) {
      context->QuitFromUIThread();
    });
  }
  void Load(hstring const&) {}
  void Run() {
    char name[] = "ssf2t-uwp";
    char* argv[] = {name, nullptr};
    rex::cvar::Init(1, argv);
    rex::cvar::SetFlagByName("fullscreen", "true");
    const auto log_path = to_string(Windows::Storage::ApplicationData::Current().LocalFolder().Path()) + "/ssf2t-runtime.log";
    rex::cvar::SetFlagByName("log_file", log_path);
    rex::InitLoggingEarly();
    // The early logger only writes to OutputDebugString. Open the local file
    // before checking device-specific kernel exports so a startup rejection
    // can be diagnosed through Device Portal even before ReXApp initializes.
    rex::InitLogging(log_path.c_str());
    REXLOG_INFO("Native UWP: checking platform support");
    try {
      // Availability is device-specific; reject an incompatible OS explicitly.
      rex::platform::uwp::Kernel();
    } catch (const std::exception& error) {
      REXLOG_ERROR("{}", error.what());
      rex::FlushLogging();
      throw;
    }
    auto app = rex::ui::GetWindowedAppCreator()(*context);
    app->SetParsedArguments({});
    try {
      if (app->OnInitialize()) context->RunMainMessageLoop();
    } catch (...) {
      app->InvokeOnDestroy();
      throw;
    }
    app->InvokeOnDestroy();
  }
  void Uninitialize() {
    closed.revoke(); activated.revoke();
    context.reset(); window = nullptr;
  }
};
struct GameViewSource : implements<GameViewSource, IFrameworkViewSource> {
  IFrameworkView CreateView() { return make<GameView>(); }
};
}
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
  init_apartment(apartment_type::multi_threaded);
  CoreApplication::Run(make<GameViewSource>());
  return 0;
}
