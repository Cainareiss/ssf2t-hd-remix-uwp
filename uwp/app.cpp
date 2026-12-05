// Xbox Developer Mode bootstrap. File validation is shared with the desktop port.
#include <filesystem>
#include <string>

#include <d3d12.h>
#include <winrt/Windows.ApplicationModel.Activation.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.UI.Xaml.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Input.h>

#include "game_files.h"

using namespace winrt;
using namespace Windows::UI::Xaml;
using namespace Windows::UI::Xaml::Controls;

namespace {
TextBlock Label(hstring const& text, double size) {
    TextBlock label;
    label.Text(text);
    label.FontSize(size);
    label.TextWrapping(TextWrapping::Wrap);
    return label;
}

std::wstring FileStatus(ssf2t::GameCheck const& check) {
    using ssf2t::GameFiles;
    switch (check.state) {
    case GameFiles::kReady:
        return L"Dados reconhecidos. Versão " +
               std::wstring(to_hstring(ssf2t::GuestExecutableVersion(check.guest))) +
               L". A execução das lutas ainda está em desenvolvimento.";
    case GameFiles::kMissing:
        return L"Faltam arquivos do jogo. Confira default.xex e flog_x360.fpg.";
    case GameFiles::kUnsupported:
        return L"O executável não corresponde à edição XBLA 0.0.1.3 ou não pôde ser lido.";
    case GameFiles::kUpdateOnly:
        return L"Title Update reconhecido. Adicione os arquivos do jogo base.";
    case GameFiles::kUpdateUnsupported:
        return L"O arquivo default.xexp não corresponde ao Title Update 0.0.2.3.";
    }
    return L"Não foi possível identificar os arquivos.";
}

std::wstring CheckGraphics() {
    com_ptr<ID3D12Device> device;
    HRESULT hr = D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(device.put()));
    if (SUCCEEDED(hr)) return L"Direct3D 12: dispositivo criado.";
    return L"Direct3D 12: " + std::wstring(hresult_error(hr).message());
}

struct XboxApp : ApplicationT<XboxApp> {
    TextBlock status{nullptr};
    Button checkButton{nullptr};

    void OnLaunched(Windows::ApplicationModel::Activation::LaunchActivatedEventArgs const&) {
        auto window = Window::Current();
        if (window.Content()) { window.Activate(); return; }
        Application::Current().RequiresPointerMode(ApplicationRequiresPointerMode::WhenRequested);
        StackPanel panel;
        panel.Margin({72, 48, 72, 48});
        panel.Spacing(16);
        panel.Children().Append(Label(L"Super Street Fighter II Turbo HD Remix", 38));
        panel.Children().Append(Label(L"Teste do port para Xbox", 26));
        panel.Children().Append(Label(L"Envie os arquivos extraídos da sua cópia pelo Device Portal para LocalState/game.", 22));
        status = Label(L"Verificando...", 22);
        panel.Children().Append(status);
        checkButton = Button{};
        checkButton.Content(box_value(L"Verificar novamente"));
        checkButton.Click([this](auto const&, auto const&) { Scan(); });
        panel.Children().Append(checkButton);
        Windows::UI::Core::SystemNavigationManager::GetForCurrentView().BackRequested(
            [](auto const&, Windows::UI::Core::BackRequestedEventArgs const& args) { args.Handled(true); });
        ScrollViewer scroll;
        scroll.Content(panel);
        window.Content(scroll);
        window.Activate();
        checkButton.Focus(FocusState::Programmatic);
        Scan();
    }

    fire_and_forget Scan() {
        auto lifetime = get_strong();
        if (!checkButton.IsEnabled()) co_return;
        checkButton.IsEnabled(false);
        status.Text(L"Verificando...");
        apartment_context ui;
        std::wstring message;
        try {
            auto root = Windows::Storage::ApplicationData::Current().LocalFolder().Path();
            co_await resume_background();
            auto folder = std::filesystem::path(root.c_str()) / L"game";
            std::filesystem::create_directories(folder);
            message = FileStatus(ssf2t::CheckGameFiles(folder)) + L"\n" + CheckGraphics();
        } catch (hresult_error const& e) {
            message = L"Falha na verificação: " + std::wstring(e.message());
        } catch (std::exception const& e) {
            message = L"Falha na verificação: " + std::wstring(to_hstring(e.what()));
        }
        co_await ui;
        status.Text(message);
        checkButton.IsEnabled(true);
        checkButton.Focus(FocusState::Programmatic);
    }
};
}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    init_apartment(apartment_type::single_threaded);
    Application::Start([](auto&&) { make<XboxApp>(); });
    return 0;
}
