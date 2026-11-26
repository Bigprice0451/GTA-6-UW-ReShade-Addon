// ReShade 6.8 add-on. Keep the config and provider IDs stable across host forks.
#include <imgui.h>
#include <reshade.hpp>
#include <algorithm>
#include <cstring>
#include <vector>

using reshade::api::effect_runtime;
using reshade::addon_event;
static constexpr char panel_title[] = "GTA 6 UW ReShade Mod Addon";
static constexpr auto section = "CoolFoxPcControls";
static constexpr auto capability = L"CoolFox.AutoInput.1";
static constexpr auto input_mode = L"CoolFox.PcPad.1";
static constexpr auto menu_open = L"CoolFox.ReShadeOpen.1";

static HWND window(effect_runtime *runtime) { return static_cast<HWND>(runtime->get_hwnd()); }

static bool wide_enabled(effect_runtime *runtime) {
    bool enabled = true;
    reshade::get_config_value(runtime, "CoolFoxDisplay", "Ultrawide", enabled);
    return enabled;
}

// Modes 1 and 2 are supported by the original camera bridge. Later hosts
// advertise their highest mode so an older fork can still load the same INI.
struct DisplaySize { int width, height; };
static constexpr DisplaySize sizes[] = {{0,0}, {3440,1440}, {3440,1440}, {2560,1080}, {1920,810}};
static int max_display_mode(HWND hwnd) {
    const auto maximum = reinterpret_cast<uintptr_t>(GetPropW(hwnd, L"CoolFox.DisplayModes.1"));
    return maximum >= 4 ? 4 : maximum == 3 ? 3 : 2;
}
static int display_mode(effect_runtime *runtime) {
    if (!wide_enabled(runtime)) return 1;
    int height = 1440;
    reshade::get_config_value(runtime, "CoolFoxDisplay", "ResolutionHeight", height);
    const int mode = height == 810 ? 4 : height == 1080 ? 3 : 2;
    return mode <= max_display_mode(window(runtime)) ? mode : 2;
}

static void apply_display(effect_runtime *runtime) {
    const HWND hwnd = window(runtime);
    if (!GetPropW(hwnd, L"CoolFox.NativeWide.1")) return;
    const uintptr_t mode = display_mode(runtime);
    const auto applied = reinterpret_cast<uintptr_t>(GetPropW(hwnd, L"CoolFox.CameraMode.1"));
    if (!applied) return;
    const auto requested = reinterpret_cast<uintptr_t>(GetPropW(hwnd, L"CoolFox.RequestedCamera.1"));
    if (applied == mode && requested == mode) return;
    static const UINT message = RegisterWindowMessageW(L"CoolFox.CameraAspect.1");
    if (message && PostMessageW(hwnd, message, mode, 0))
        SetPropW(hwnd, L"CoolFox.RequestedCamera.1", reinterpret_cast<HANDLE>(mode));
    else
        reshade::log::message(reshade::log::level::error, "Could not apply the native camera aspect.");
}

static void set_display(effect_runtime *runtime, int mode) {
    if (mode < 1 || mode > max_display_mode(window(runtime))) return;
    reshade::set_config_value(runtime, "CoolFoxDisplay", "ResolutionHeight", sizes[mode].height);
    reshade::set_config_value(runtime, "CoolFoxDisplay", "Ultrawide", mode != 1);
    apply_display(runtime);
}

static bool read_option(effect_runtime *runtime, const char *key) {
    bool value = std::strcmp(key, "Enabled") == 0;
    reshade::get_config_value(runtime, section, key, value);
    return value;
}

// Raw input registration belongs to the process. Use an existing foreground
// registration if available and preserve any other component's input routing.
static bool mouse_available(HWND hwnd) {
    UINT count = 0;
    if (GetRegisteredRawInputDevices(nullptr, &count, sizeof(RAWINPUTDEVICE)) == UINT(-1)) return false;
    std::vector<RAWINPUTDEVICE> devices(count);
    if (count && GetRegisteredRawInputDevices(devices.data(), &count, sizeof(RAWINPUTDEVICE)) == UINT(-1))
        return false;
    for (const auto &device : devices) {
        if (device.usUsagePage == 1 && device.usUsage == 2)
            return !(device.dwFlags & RIDEV_EXCLUDE) && (!device.hwndTarget || device.hwndTarget == hwnd);
    }
    RAWINPUTDEVICE mouse{1, 2, 0, nullptr};
    return RegisterRawInputDevices(&mouse, 1, sizeof(mouse)) != FALSE;
}

// New installations use Series S. Saved user selections take priority.
static int quality_setting(effect_runtime *runtime) {
    int profile=1;
    reshade::get_config_value(runtime,"CoolFoxDisplay","GraphicsProfile",profile);
    return profile>=1 && profile<=3 ? profile : 1;
}
static void request_quality(effect_runtime *runtime, int profile) {
    const HWND hwnd=window(runtime);
    static const UINT message=RegisterWindowMessageW(L"CoolFox.GraphicsProfile.1");
    if (GetPropW(hwnd,L"CoolFox.GraphicsProfiles.1") && message && profile>=1 && profile<=3 &&
        PostMessageW(hwnd,message,profile,0))
        SetPropW(hwnd,L"CoolFox.SentQuality.1",reinterpret_cast<HANDLE>(static_cast<uintptr_t>(profile)));
}
static void choose_quality(effect_runtime *runtime,int profile) {
    reshade::set_config_value(runtime,"CoolFoxDisplay","GraphicsProfile",profile);
    request_quality(runtime,profile);
}
static void apply_window(effect_runtime *runtime, bool overlay) {
    HWND hwnd = window(runtime);
    if (!GetPropW(hwnd,L"CoolFox.WindowModes.1")) return;
    bool exclusive = false, focus = false;
    reshade::get_config_value(runtime,"CoolFoxDisplay","ExclusiveFullscreen",exclusive);
    reshade::get_config_value(runtime,"CoolFoxDisplay","KeepFocused",focus);
    SetPropW(hwnd,L"CoolFox.WindowWanted.1",reinterpret_cast<HANDLE>(uintptr_t(exclusive ? 2 : 1)));
    if (focus && !overlay) SetPropW(hwnd,L"CoolFox.FocusWanted.1",reinterpret_cast<HANDLE>(1));
    else RemovePropW(hwnd,L"CoolFox.FocusWanted.1");
    static const UINT message = RegisterWindowMessageW(L"CoolFox.FocusControl.1");
    if (message) PostMessageW(hwnd,message,0,0);
}
static void apply(effect_runtime *runtime) {
    apply_display(runtime);
    apply_window(runtime,GetPropW(window(runtime),menu_open) != nullptr);
    const auto hwnd = window(runtime);
    const bool has_input = GetPropW(hwnd, capability) != nullptr;
    const bool enabled = has_input && read_option(runtime, "Enabled");
    const auto prompts = runtime->find_technique("CoolFoxPcPrompts.fx", "CoolFoxPcPrompts");
    const bool native=GetPropW(hwnd,L"CoolFox.NativePrompts.1")!=nullptr;
    if (enabled) SetPropW(hwnd,L"CoolFox.PcKeysEnabled.1",reinterpret_cast<HANDLE>(1));
    else RemovePropW(hwnd,L"CoolFox.PcKeysEnabled.1");
    const bool use_shader=enabled && !native;
    if (prompts.handle && runtime->get_technique_state(prompts) != use_shader)
        runtime->set_technique_state(prompts, use_shader);
    if ((enabled && native && GetPropW(hwnd,L"CoolFox.PromptMovie.1")) || (prompts.handle && runtime->get_technique_state(prompts)))
        SetPropW(hwnd, L"CoolFox.PcPrompts.1", reinterpret_cast<HANDLE>(1));
    else RemovePropW(hwnd, L"CoolFox.PcPrompts.1");
    if (!has_input) {
        RemovePropW(hwnd, input_mode);
        RemovePropW(hwnd, menu_open);
        return;
    }
    if (!enabled && !GetPropW(hwnd, menu_open)) {
        RemovePropW(hwnd, input_mode);
        return;
    }
    const uintptr_t mode = GetPropW(hwnd, menu_open) ? 3 : 4;
    if (enabled && !mouse_available(hwnd))
        reshade::log::message(reshade::log::level::warning, "Cool Fox: relative mouse input unavailable on this window.");
    SetPropW(hwnd, input_mode, reinterpret_cast<HANDLE>(mode));
    static const UINT reader = RegisterWindowMessageW(L"CoolFox.InputReader.1");
    if (reader && enabled) PostMessageW(hwnd, reader, 0, 0);
}

static bool overlay_event(effect_runtime *runtime, bool open, reshade::api::input_source) {
    if (!GetPropW(window(runtime), capability)) return false;
    if (open) SetPropW(window(runtime), menu_open, reinterpret_cast<HANDLE>(1));
    else RemovePropW(window(runtime), menu_open);
    apply(runtime);
    return false;
}

static const char *context_name(uintptr_t context) {
    switch (context) {
    case 1: return "Menus";
    case 2: return "On foot";
    case 3: return "Driving";
    case 4: return "Boat";
    case 5: return "Shared vehicle controls";
    default: return "Waiting for the title";
    }
}

#include "Telemetry.hpp"

static void effects_reloaded(effect_runtime *runtime) {
    // ReShade may finish initializing a technique after the reload callback.
    // Reconcile the saved input preference once it is discoverable by the sampler.
    if (auto *t = runtime->get_private_data<Telemetry>()) t->sync_prompt = true;
    apply(runtime);
}

static void initialize(effect_runtime *runtime) {
    auto *telemetry=runtime->create_private_data<Telemetry>();
    reshade::get_config_value(runtime,"CoolFoxTelemetry","Pinned",telemetry->pinned);
    apply(runtime);
}

static void destroy(effect_runtime *runtime) {
    RemovePropW(window(runtime),L"CoolFox.FocusWanted.1");
    if (GetPropW(window(runtime),L"CoolFox.WindowModes.1"))
        PostMessageW(window(runtime),RegisterWindowMessageW(L"CoolFox.FocusControl.1"),0,0);
    RemovePropW(window(runtime),L"CoolFox.SentQuality.1");
    RemovePropW(window(runtime),L"CoolFox.PcKeysEnabled.1");
    runtime->destroy_private_data<Telemetry>();
    RemovePropW(window(runtime), L"CoolFox.FrameUs.1");
    RemovePropW(window(runtime), L"CoolFox.PeakUs.1");
    RemovePropW(window(runtime), L"CoolFox.Health.1");
    RemovePropW(window(runtime), input_mode);
    RemovePropW(window(runtime), menu_open);
    RemovePropW(window(runtime), L"CoolFox.PcPrompts.1");
}

static void binding(const char *action, const char *keys) {
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(action);
    ImGui::TableNextColumn();
    ImGui::TextColored(ImGui::GetStyle().Colors[ImGuiCol_CheckMark], "%s", keys);
}

static void draw(effect_runtime *runtime) {
    const HWND hwnd = window(runtime);
    const float em = ImGui::GetFontSize();
    const bool camera = GetPropW(hwnd, L"CoolFox.NativeWide.1") && GetPropW(hwnd, L"CoolFox.CameraMode.1");
    const bool input = GetPropW(hwnd, capability) != nullptr;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(em * 0.6f, em * 0.48f));
    if (const auto *t = runtime->get_private_data<Telemetry>(); t && t->faults) {
        ImGui::TextWrapped("%s", t->health);
        if (ImGui::TreeNode("Show all issues")) {
            static const char *issues[] = {
                "This host has no PC input provider.", "This host has no native camera provider.",
                "Waiting for the host to apply the camera change.", "The output differs from the selected resolution.",
                "The title camera or HUD differs from the requested profile.",
                "Waiting for the active prompt provider.", "The applied input layout differs from the request."
            };
            for (unsigned i = 0; i < sizeof(issues) / sizeof(issues[0]); ++i)
                if (t->faults & (1u << i)) ImGui::TextWrapped("- %s", issues[i]);
            ImGui::TreePop();
        }
    }
    if (ImGui::CollapsingHeader("Camera and HUD", ImGuiTreeNodeFlags_DefaultOpen)) {
        static const char *labels[] = {"3440 x 1440", "2560 x 1080", "1920 x 810"};
        const int selected = display_mode(runtime);
        for (int mode = 2; mode <= 4; ++mode) {
            bool checked = selected == mode;
            ImGui::BeginDisabled(!camera || mode > max_display_mode(hwnd));
            if (ImGui::Checkbox(labels[mode - 2], &checked))
                set_display(runtime, checked ? mode : (mode == 2 ? 1 : 2));
            ImGui::EndDisabled();
        }
        if (camera) {
            if (max_display_mode(hwnd) < 4) ImGui::TextDisabled("Lower resolutions require the updated VIctory adapter.");
            if (const auto *t = runtime->get_private_data<Telemetry>(); t && t->sceneWidth > 0) {
                ImGui::Text("Scene plane  %d x %d    |    Output  %u x %u", t->sceneWidth, t->sceneHeight, t->width, t->height);
                if (t->sceneWidth != sizes[selected].width || t->sceneHeight != sizes[selected].height)
                    ImGui::TextWrapped("Waiting for the renderer to apply the selected plane size.");
            }
        } else ImGui::TextWrapped("A compatible Series X camera provider enables this setting.");
    }
    if (ImGui::CollapsingHeader("Window",ImGuiTreeNodeFlags_DefaultOpen)) {
        const bool supported = GetPropW(hwnd,L"CoolFox.WindowModes.1") != nullptr;
        bool exclusive = false, focus = false;
        reshade::get_config_value(runtime,"CoolFoxDisplay","ExclusiveFullscreen",exclusive);
        reshade::get_config_value(runtime,"CoolFoxDisplay","KeepFocused",focus);
        ImGui::BeginDisabled(!supported);
        const bool select_borderless = ImGui::RadioButton("Borderless fullscreen",!exclusive);
        const bool select_exclusive = ImGui::RadioButton("Exclusive fullscreen",exclusive);
        if (select_borderless || select_exclusive) {
            reshade::set_config_value(runtime,"CoolFoxDisplay","ExclusiveFullscreen",select_exclusive);
            apply_window(runtime,true);
        }
        if (ImGui::Checkbox("Keep game focused",&focus)) {
            reshade::set_config_value(runtime,"CoolFoxDisplay","KeepFocused",focus);
            apply_window(runtime,true);
        }
        ImGui::EndDisabled();
        if (!supported) ImGui::TextDisabled("Install the current window-mode adapter for this host.");
        else {
            const auto applied = reinterpret_cast<uintptr_t>(GetPropW(hwnd,L"CoolFox.WindowApplied.1"));
            ImGui::TextWrapped(applied == 3 ? "DXGI declined the switch. Reselect the mode after returning to the game." :
                applied == 2 ? "DXGI exclusive fullscreen is active." : "Borderless fullscreen is active.");
            if (focus) ImGui::TextDisabled("The cursor releases in ReShade and when you switch apps.");
        }
    }
    if (ImGui::CollapsingHeader("Graphics quality",ImGuiTreeNodeFlags_DefaultOpen)) {
        static const char *names[]={"Series S", "Series X", "PS5 Pro settings"};
        const bool supported=GetPropW(hwnd,L"CoolFox.GraphicsProfiles.1")!=nullptr;
        int selection=quality_setting(runtime)-1;
        ImGui::BeginDisabled(!supported);
        if (ImGui::BeginCombo("Live preset",selection>=0?names[selection]:"Title defaults")) {
            for(int i=0;i<3;++i) if (ImGui::Selectable(names[i],selection==i)) choose_quality(runtime,i+1);
            ImGui::EndCombo();
        }
        ImGui::EndDisabled();
        const auto applied=reinterpret_cast<uintptr_t>(GetPropW(hwnd,L"CoolFox.AppliedQuality.1"));
        const auto status=reinterpret_cast<uintptr_t>(GetPropW(hwnd,L"CoolFox.QualityStatus.1"));
        if (!supported) ImGui::TextWrapped("This host needs the live graphics adapter.");
        else if(status==3) ImGui::TextWrapped("Renderer readback differs from the request.");
        else if(applied && applied<=3) {
            ImGui::Text("Applied: %s",names[applied-1]);
            if(applied==3) {
                const auto rt=reinterpret_cast<uintptr_t>(GetPropW(hwnd,L"CoolFox.RtStatus.1"));
                ImGui::TextWrapped(rt==4?"RT builder pipelines compiled.":rt==3?"RT shadows unavailable: the host could not translate every builder stage.":"RT shadows requested; waiting for the host builder.");
            }
        } else if(selection>=0) ImGui::TextUnformatted("Waiting for title settings.");
    }
    if (ImGui::CollapsingHeader("Keyboard and mouse", ImGuiTreeNodeFlags_DefaultOpen)) {
        bool enabled = read_option(runtime, "Enabled");
        const uintptr_t context = reinterpret_cast<uintptr_t>(GetPropW(hwnd, L"CoolFox.ActiveContext.1"));
        ImGui::BeginDisabled(!input);
        if (ImGui::Checkbox("Enable PC controls and prompts", &enabled)) {
            reshade::set_config_value(runtime, section, "Enabled", enabled);
            apply(runtime);
        }
        ImGui::EndDisabled();
        if (!input) ImGui::TextWrapped("Install the current automatic-input adapter for this fork.");
        if (input && enabled) {
            ImGui::Spacing();
            ImGui::Text("Active controls: %s", context_name(context));
            if (ImGui::TreeNode("Key bindings")) {
                ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(em*0.6f, em*0.24f));
                if (ImGui::BeginTable("bindings", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
                    ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthStretch, 1.2f);
                    ImGui::TableSetupColumn("Key", ImGuiTableColumnFlags_WidthStretch, 1.0f);
                    ImGui::TableHeadersRow();
                    if (context == 4 || context == 5) {
                        binding("Throttle / brake", context == 4 ? "Shift / Ctrl" : "W or Shift / S or Ctrl"); binding("Steer", "A / D");
                        binding("Aim / fire", "RMB / LMB");
                    } else if (context == 3) {
                        binding("Throttle / brake", "W / S"); binding("Steer", "A / D");
                        binding("Handbrake / duck", "Space / X"); binding("Horn / lights", "E / H");
                        binding("Aim / fire", "RMB / LMB");
                    } else if (context == 2) {
                        binding("Move", "W A S D"); binding("Sprint / jump", "Shift / Space");
                        binding("Aim / fire", "RMB / LMB"); binding("Reload / crouch", "R / Ctrl");
                        binding("Cover / weapon wheel", "Q / Tab");
                    }
                    if (context > 1) {
                        binding("Look / look behind", "Mouse / C"); binding("Enter or exit", "F");
                        binding("Change view", "V");
                    } else binding("Player selector: X / Y", "Space / F");
                    binding("Accept / back", "Enter / Backspace"); binding("Pause", "Esc");
                    binding("Navigate", "Arrow keys");
                    ImGui::EndTable();
                }
                ImGui::PopStyleVar();
                ImGui::TreePop();
            }
            ImGui::Spacing();
            if (GetPropW(hwnd,L"CoolFox.NativePrompts.1"))
                ImGui::TextWrapped(GetPropW(hwnd,L"CoolFox.PromptMovie.1")?"Title button icons follow the active controls.":"Waiting for the title to draw its first button icon.");
            else ImGui::TextWrapped("Legacy prompt support: English player selection.");
        }
    }
    diagnostics(runtime);
    ImGui::PopStyleVar();
}

static void presented(effect_runtime *runtime) {
    auto hwnd = window(runtime);
    const bool has_input = GetPropW(hwnd, capability) != nullptr;
    const bool has_camera = GetPropW(hwnd, L"CoolFox.NativeWide.1") && GetPropW(hwnd, L"CoolFox.CameraMode.1");
    if (auto *telemetry=runtime->get_private_data<Telemetry>()) {
        // Forks can initialize their window providers after ReShade creates its swap chain.
        const unsigned providers = (unsigned(max_display_mode(hwnd)) << 3) | unsigned(has_input) | (unsigned(has_camera) << 1) | (unsigned(GetPropW(hwnd,L"CoolFox.NativePrompts.1")!=nullptr)<<2);
        if (providers != telemetry->connected) {
            telemetry->connected = providers;
            apply(runtime);
        }
        const auto previous_sample=telemetry->refreshed;
        sample(runtime,*telemetry);
        // Diagnostic requests use the same saved settings and apply path as the panel.
        if (previous_sample != telemetry->refreshed && GetPropW(hwnd,L"CoolFox.WindowModes.1")) {
            const auto mode = reinterpret_cast<uintptr_t>(RemovePropW(hwnd,L"CoolFox.WindowRequest.1"));
            const auto focus = reinterpret_cast<uintptr_t>(RemovePropW(hwnd,L"CoolFox.FocusRequest.1"));
            if (mode == 1 || mode == 2) reshade::set_config_value(runtime,"CoolFoxDisplay","ExclusiveFullscreen",mode == 2);
            if (focus == 1 || focus == 2) reshade::set_config_value(runtime,"CoolFoxDisplay","KeepFocused",focus == 2);
            if (mode || focus || GetPropW(hwnd,L"CoolFox.FocusWanted.1")) apply_window(runtime,GetPropW(hwnd,menu_open) != nullptr);
        }
        if (previous_sample != telemetry->refreshed && has_camera && telemetry->mode != display_mode(runtime))
            apply_display(runtime);
        if (previous_sample!=telemetry->refreshed && GetPropW(hwnd,L"CoolFox.GraphicsProfiles.1")) {
            static const UINT message=RegisterWindowMessageW(L"CoolFox.GraphicsProfile.1");
            if(message && GetPropW(hwnd,L"CoolFox.SentQuality.1")) PostMessageW(hwnd,message,0,0);
            const int profile=quality_setting(runtime);
            const auto sent=reinterpret_cast<uintptr_t>(GetPropW(hwnd,L"CoolFox.SentQuality.1"));
            const auto status=reinterpret_cast<uintptr_t>(GetPropW(hwnd,L"CoolFox.QualityStatus.1"));
            if (profile && (sent!=static_cast<uintptr_t>(profile) || status==1)) request_quality(runtime,profile);
            const auto request=reinterpret_cast<uintptr_t>(RemovePropW(hwnd,L"CoolFox.QualityRequest.1"));
            if(request>=1 && request<=3) choose_quality(runtime,static_cast<int>(request));
        }

        if (telemetry->sync_prompt && telemetry->shader) {
            telemetry->sync_prompt = false;
            apply(runtime);
        }
    }
    if (has_camera) {
        const auto request = reinterpret_cast<uintptr_t>(RemovePropW(hwnd, L"CoolFox.DisplayRequest.1"));
        if (request >= 1 && request <= static_cast<uintptr_t>(max_display_mode(hwnd)))
            set_display(runtime, static_cast<int>(request));
    }
    if (!has_input) return;
    // Legacy external foot/driver requests both enable automatic controls.
    const auto request = reinterpret_cast<uintptr_t>(RemovePropW(hwnd, L"CoolFox.LayoutRequest.1"));
    if (request >= 1 && request <= 3) {
        reshade::set_config_value(runtime, section, "Enabled", request != 1);
        apply(runtime);
    }
}

extern "C" __declspec(dllexport) const char *NAME = panel_title;
extern "C" __declspec(dllexport) const char *DESCRIPTION = "Live telemetry and capability-based camera and input controls for VIctory hosts.";
BOOL APIENTRY DllMain(HMODULE module, DWORD why, LPVOID) {
    if (why == DLL_PROCESS_ATTACH) {
        if (!reshade::register_addon(module)) return FALSE;
        reshade::register_event<addon_event::init_effect_runtime>(initialize);
        reshade::register_event<addon_event::reshade_reloaded_effects>(effects_reloaded);
        reshade::register_event<addon_event::destroy_effect_runtime>(destroy);
        reshade::register_event<addon_event::reshade_open_overlay>(overlay_event);
        reshade::register_event<addon_event::reshade_present>(presented);
        reshade::register_event<addon_event::reshade_overlay>(compact_telemetry);
        reshade::register_overlay(panel_title, draw);
    } else if (why == DLL_PROCESS_DETACH) {
        reshade::unregister_addon(module);
    }
    return TRUE;
}
