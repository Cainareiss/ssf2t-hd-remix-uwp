// Compile/link probe for the actual UWP surface implementation. This is not a
// rendering test and must not be represented as proof that the runtime boots.
#include <rex/ui/surface_win.h>
#include <d3d12.h>
#include <winrt/base.h>

__declspec(dllexport) HRESULT CompileCoreWindowSurface(IDXGIFactory2* factory, ID3D12CommandQueue* queue) {
    auto window = winrt::Windows::UI::Core::CoreWindow::GetForCurrentThread();
    rex::ui::WinRTCoreWindowSurface surface(window);
    uint32_t width = 0, height = 0;
    if (!surface.GetSize(width, height)) return S_FALSE;
    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width = width;
    desc.Height = height;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.Scaling = DXGI_SCALING_STRETCH;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
    winrt::com_ptr<IDXGISwapChain1> chain;
    return surface.CreateSwapChain(factory, queue, desc, chain.put());
}
