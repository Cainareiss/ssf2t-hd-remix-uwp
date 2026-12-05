// Native game host for the original 0.0.1.3 image. No diagnostic or dummy guest.
#include <windows.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Storage.h>
#include <rex/rex_app.h>
#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/logging/api.h>
#include <rex/input/input_system.h>
#include <xinput.h>
#include <rex/system/kernel_state.h>
#include <rex/system/user_module.h>
#include <rex/ui/windowed_app_context.h>
#include <imgui.h>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <cstdlib>
#include "game_files.h"

extern const rex::PPCImageInfo base013_PPCImageConfig;
namespace {
class FilePrompt final : public rex::ui::ImGuiDialog {
 public:
  FilePrompt(rex::ui::ImGuiDrawer* drawer, std::filesystem::path root,
             std::function<void()> ready)
      : ImGuiDialog(drawer), root_(std::move(root)), ready_(std::move(ready)) {
    Check();
  }
 private:
  void Check() {
    auto result = ssf2t::CheckGameFiles(root_);
    valid_ = ssf2t::SelectGuest(result, {false}) == ssf2t::GuestVersion::kBase013;
    detail_ = ssf2t::GameFilesLogText(result);
    REXLOG_INFO("{}", detail_);
  }
  void OnDraw(ImGuiIO& io) override {
    bool held = false;
    for (DWORD index = 0; index < XUSER_MAX_COUNT; ++index) {
      XINPUT_STATE state{};
      if (XInputGetState(index, &state) == ERROR_SUCCESS)
        held |= (state.Gamepad.wButtons & XINPUT_GAMEPAD_A) != 0;
    }
    const bool pressed = held && !previous_a_;
    previous_a_ = held;
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::Begin("SSF2T HD Remix", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::SetWindowFontScale(1.5f);
    ImGui::TextUnformatted("Super Street Fighter II Turbo HD Remix");
    ImGui::Separator();
    ImGui::TextWrapped("Copie los archivos extraidos de su juego base 0.0.1.3 a LocalState/game mediante Xbox Device Portal.");
    ImGui::TextWrapped("Se necesitan default.xex y flog_x360.fpg. Esta compilacion no acepta Title Update.");
    ImGui::Spacing();
    ImGui::TextWrapped("%s", detail_.c_str());
    const bool retry = ImGui::Button("A - Verificar y jugar") || pressed;
    ImGui::End();
    if (retry) {
      Check();
      if (valid_) {
        Close();
        ready_();
      }
    }
  }
  std::filesystem::path root_;
  std::function<void()> ready_;
  std::string detail_;
  bool previous_a_ = true;
  bool valid_ = false;
};

class StreetFighterUwp final : public rex::ReXApp {
 public:
  explicit StreetFighterUwp(rex::ui::WindowedAppContext& context)
      : ReXApp(context, "ssf2t_hd_remix", base013_PPCImageConfig) {}
  static std::unique_ptr<rex::ui::WindowedApp> Create(rex::ui::WindowedAppContext& context) {
    return std::make_unique<StreetFighterUwp>(context);
  }
 protected:
  void OnConfigurePaths(rex::PathConfig& paths) override {
    auto local = std::filesystem::path(
        winrt::Windows::Storage::ApplicationData::Current().LocalFolder().Path().c_str());
    paths.game_data_root = local / "game";
    paths.user_data_root = local / "saves";
    paths.cache_root = local / "cache";
    paths.metadata_root = local / "metadata";
    paths.update_data_root.clear();
    paths.config_path = local / "ssf2t-uwp.toml";
    for (const auto& path : {paths.game_data_root, paths.user_data_root, paths.cache_root, paths.metadata_root})
      std::filesystem::create_directories(path);
    if (!std::filesystem::exists(paths.config_path)) {
      std::ofstream config(paths.config_path);
      config << "gpu_plugin = \"xenos\"\nfullscreen = true\n"
             << "input_keyboard_own_user = false\npresent_letterbox = true\n"
             << "video_mode_width = 1280\nvideo_mode_height = 720\nlicense_mask = 1\n";
      if (!config) throw std::runtime_error("Cannot create local UWP configuration");
    }
  }
  std::optional<rex::PathConfig> OnFinalizePaths(
      const rex::PathConfig& paths, std::function<void(rex::PathConfig)> resume) override {
    auto result = ssf2t::CheckGameFiles(paths.game_data_root);
    REXLOG_INFO("{}", ssf2t::GameFilesLogText(result));
    if (ssf2t::SelectGuest(result, {false}) == ssf2t::GuestVersion::kBase013) return paths;
    new FilePrompt(imgui_drawer(), paths.game_data_root, [this, resume, paths] {
      app_context().CallInUIThreadDeferred([resume, paths] { resume(paths); });
    });
    return std::nullopt;
  }
  void OnPostLoadXexImage() override {
    auto module = runtime()->kernel_state()->GetExecutableModule();
    rex::xex2_opt_execution_info* info = nullptr;
    if (!module || XFAILED(module->GetOptHeader(rex::XEX_HEADER_EXECUTION_INFO, &info)) ||
        !info || ssf2t::FormatXexVersion(info->version_value) != ssf2t::kXexVersion)
      throw std::runtime_error("Loaded XEX does not match compiled base image 0.0.1.3");
    REXLOG_INFO("Native UWP: verified base XEX loaded; preparing guest execution");
  }
  void OnPreLaunchModule() override {
    window()->SetTitle("Super Street Fighter II Turbo HD Remix");
    REXLOG_INFO("Native UWP: launching original base image with Xenos, XInput and XAudio2");
  }
  void OnShutdown() override {
    // ReXApp destroys the window before the runtime; detach drivers first.
    if (runtime() && runtime()->input_system()) runtime()->input_system()->Shutdown();
  }
  void OnClosing(rex::ui::UIEvent&) override {
    // As in the desktop host, a guest blocked in GPU code cannot be joined
    // safely from the UI close callback. Saves already go to LocalState.
    REXLOG_INFO("Native UWP: application window closing");
    rex::FlushLogging();
    std::_Exit(0);
  }
};
}
REX_DEFINE_APP(ssf2t_hd_remix, StreetFighterUwp::Create)
