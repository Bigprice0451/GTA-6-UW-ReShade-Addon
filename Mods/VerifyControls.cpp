// Hidden D3D12 software window. Checks the installed ReShade runtime and
// add-on handshake without capturing the user's mouse or launching the title.
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <wrl/client.h>
#include <reshade.hpp>
#include <cstdio>
#include <cstring>
#include <stdexcept>
using Microsoft::WRL::ComPtr;
static void require(bool ok, const char *message) {
    if (!ok) throw std::runtime_error(message);
}
int main(int argc, char **argv) {
    try {
        auto hwnd = CreateWindowExW(WS_EX_NOACTIVATE, L"STATIC", L"Cool Fox control test",
            WS_POPUP, 0, 0, 320, 240, nullptr, nullptr, GetModuleHandle(nullptr), nullptr);
        require(hwnd != nullptr, "test window");
        ComPtr<IDXGIFactory4> factory;
        ComPtr<IDXGIAdapter> warp;
        ComPtr<ID3D12Device> device;
        ComPtr<ID3D12CommandQueue> queue;
        ComPtr<IDXGISwapChain1> chain;
        require(SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))), "DXGI factory");
        require(SUCCEEDED(factory->EnumWarpAdapter(IID_PPV_ARGS(&warp))), "WARP adapter");
        require(SUCCEEDED(D3D12CreateDevice(warp.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device))), "D3D12 WARP");
        D3D12_COMMAND_QUEUE_DESC q{};
        require(SUCCEEDED(device->CreateCommandQueue(&q, IID_PPV_ARGS(&queue))), "graphics queue");
        DXGI_SWAP_CHAIN_DESC1 desc{};
        desc.Width = 320; desc.Height = 240; desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.BufferCount = 2; desc.SampleDesc.Count = 1;
        desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD; desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        require(SUCCEEDED(factory->CreateSwapChainForHwnd(queue.Get(), hwnd, &desc, nullptr, nullptr, &chain)), "swap chain");
        require(LoadLibraryW(L"ReShade64.dll") != nullptr, "full ReShade runtime");
        // An explicitly created effect runtime leaves add-on loading to its host.
        require(LoadLibraryW(L"CoolFoxControls.addon64") != nullptr, "control add-on registration");
        reshade::api::effect_runtime *runtime = nullptr;
        require(reshade::create_effect_runtime(reshade::api::device_api::d3d12, device.Get(), queue.Get(),
                                               chain.Get(), "VerifyControls.ini", &runtime), "ReShade initialization");
        const auto switch_menu = [&](bool open) {
            require(runtime->open_overlay(open, reshade::api::input_source::keyboard), "overlay transition");
        };
        const auto expect = [&](uintptr_t mode) {
            require(reinterpret_cast<uintptr_t>(GetPropW(hwnd, L"CoolFox.PcPad.1")) == mode, "incorrect live input mode");
        };
        // Run save and verify in separate processes to exercise real INI serialization.
        if (argc == 3) {
            const bool save = std::strcmp(argv[1], "--save") == 0;
            require(save || std::strcmp(argv[1], "--verify") == 0, "expected --save or --verify");
            require(std::strcmp(argv[2], "0") == 0 || std::strcmp(argv[2], "1") == 0, "expected 0 or 1");
            const bool state = argv[2][0] == '1';
            SetPropW(hwnd, L"CoolFox.AutoInput.1", reinterpret_cast<HANDLE>(1));
            SetPropW(hwnd, L"CoolFox.NativeWide.1", reinterpret_cast<HANDLE>(1));
            SetPropW(hwnd, L"CoolFox.CameraMode.1", reinterpret_cast<HANDLE>(2));
            SetPropW(hwnd, L"CoolFox.WindowModes.1", reinterpret_cast<HANDLE>(1));
            SetPropW(hwnd, L"CoolFox.DisplayModes.1", reinterpret_cast<HANDLE>(4));
            SetPropW(hwnd, L"CoolFox.GraphicsProfiles.1", reinterpret_cast<HANDLE>(1));
            reshade::update_and_present_effect_runtime(runtime);
            if (save) {
                SetPropW(hwnd, L"CoolFox.WindowRequest.1", reinterpret_cast<HANDLE>(uintptr_t(state ? 2 : 1)));
                SetPropW(hwnd, L"CoolFox.FocusRequest.1", reinterpret_cast<HANDLE>(uintptr_t(state ? 2 : 1)));
                SetPropW(hwnd, L"CoolFox.DisplayRequest.1", reinterpret_cast<HANDLE>(uintptr_t(state ? 4 : 1)));
                SetPropW(hwnd, L"CoolFox.LayoutRequest.1", reinterpret_cast<HANDLE>(uintptr_t(state ? 2 : 3)));
                reshade::update_and_present_effect_runtime(runtime);
                if (!state) {
                    SetPropW(hwnd, L"CoolFox.LayoutRequest.1", reinterpret_cast<HANDLE>(1));
                    reshade::update_and_present_effect_runtime(runtime);
                }
                SetPropW(hwnd, L"CoolFox.QualityRequest.1", reinterpret_cast<HANDLE>(uintptr_t(state ? 3 : 1)));
                Sleep(550);
                reshade::update_and_present_effect_runtime(runtime);
                reshade::set_config_value(runtime, "CoolFoxTelemetry", "Pinned", state);
            } else {
                const auto saved = [&](const char *section, const char *key, bool expected) {
                    bool value = !expected;
                    require(reshade::get_config_value(runtime, section, key, value) && value == expected, key);
                };
                saved("CoolFoxDisplay", "Ultrawide", state);
                saved("CoolFoxPcControls", "Enabled", state);

                saved("CoolFoxTelemetry", "Pinned", state);
                saved("CoolFoxDisplay", "ExclusiveFullscreen", state);
                saved("CoolFoxDisplay", "KeepFocused", state);
                int height = 0, quality = 0;
                require(reshade::get_config_value(runtime, "CoolFoxDisplay", "ResolutionHeight", height)
                        && height == (state ? 810 : 1440), "restored resolution");
                require(reshade::get_config_value(runtime, "CoolFoxDisplay", "GraphicsProfile", quality)
                        && quality == (state ? 3 : 1), "restored quality");
                expect(state ? 4 : 0);
                require(GetPropW(hwnd, L"CoolFox.RequestedCamera.1") ==
                        reinterpret_cast<HANDLE>(uintptr_t(state ? 4 : 1)), "restored camera request");
            }
            reshade::destroy_effect_runtime(runtime);
            DestroyWindow(hwnd);
            std::printf("PASS: %s preference set %d.\n", argv[1], state);
            return 0;
        }
        // Start as an ordinary ReShade host. Later attach each provider independently.
        const auto present = [&] { reshade::update_and_present_effect_runtime(runtime); };
        present(); Sleep(550); present();
        require(GetPropW(hwnd,L"CoolFox.FrameUs.1") != nullptr, "generic frame telemetry");
        switch_menu(true); expect(0); switch_menu(false); expect(0);
        SetPropW(hwnd,L"CoolFox.NativeWide.1",reinterpret_cast<HANDLE>(1));
        SetPropW(hwnd,L"CoolFox.CameraMode.1",reinterpret_cast<HANDLE>(2));
        SetPropW(hwnd,L"CoolFox.DisplayRequest.1",reinterpret_cast<HANDLE>(1));
        present();
        require(GetPropW(hwnd,L"CoolFox.RequestedCamera.1") == reinterpret_cast<HANDLE>(1), "camera-only request");
        expect(0);
        RemovePropW(hwnd,L"CoolFox.NativeWide.1");
        RemovePropW(hwnd,L"CoolFox.CameraMode.1");
        reshade::set_config_value(runtime, "CoolFoxPcControls", "Enabled", true);

        SetPropW(hwnd,L"CoolFox.AutoInput.1",reinterpret_cast<HANDLE>(1));
        present(); expect(4);
        switch_menu(true); expect(3); switch_menu(false); expect(4);

        switch_menu(true); expect(3); switch_menu(false); expect(4);
        reshade::set_config_value(runtime, "CoolFoxPcControls", "Enabled", false);
        switch_menu(true); switch_menu(false); expect(0);
        reshade::destroy_effect_runtime(runtime);
        expect(0); DestroyWindow(hwnd);
        std::puts("PASS: generic telemetry, camera-only host, late input-only host, overlay suspension, automatic input mode and teardown.");
        return 0;
    } catch (const std::exception &e) {
        std::fprintf(stderr, "FAIL: %s\n", e.what());
        return 1;
    }
}
