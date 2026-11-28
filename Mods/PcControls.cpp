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

#include "PromptClick.hpp"
#include "MenuNavigation.hpp"
#include "RendererMenu.hpp"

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

static void publish_menu_settings(effect_runtime *runtime);

static void set_display(effect_runtime *runtime, int mode) {
    if (mode < 1 || mode > max_display_mode(window(runtime))) return;
    reshade::set_config_value(runtime, "CoolFoxDisplay", "ResolutionHeight", sizes[mode].height);
    reshade::set_config_value(runtime, "CoolFoxDisplay", "Ultrawide", mode != 1);
    apply_display(runtime);
    publish_menu_settings(runtime);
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
// F1 reads one coherent selection. Applied hardware state (including the
// cursor temporarily released in either overlay) stays in the telemetry.
static void publish_menu_settings(effect_runtime *runtime) {
    const HWND hwnd = window(runtime);
    const auto *nav=runtime->get_private_data<player_ui::Navigation>();
    uintptr_t choices = nav && nav->owns_f1 ? uintptr_t(1) << 20 : 0;
    if (GetPropW(hwnd, L"CoolFox.NativeWide.1") && GetPropW(hwnd, L"CoolFox.CameraMode.1"))
        choices |= uintptr_t(display_mode(runtime));
    if (GetPropW(hwnd, L"CoolFox.GraphicsProfiles.1"))
        choices |= uintptr_t(quality_setting(runtime)) << 4;
    if (GetPropW(hwnd, L"CoolFox.WindowModes.1")) {
        bool exclusive = false, focus = false;
        reshade::get_config_value(runtime, "CoolFoxDisplay", "ExclusiveFullscreen", exclusive);
        reshade::get_config_value(runtime, "CoolFoxDisplay", "KeepFocused", focus);
        choices |= uintptr_t(1 + exclusive) << 8;
        choices |= uintptr_t(1 + focus) << 12;
    }
    if (GetPropW(hwnd, capability))
        choices |= uintptr_t(1 + read_option(runtime, "Enabled")) << 16;
    if (choices != reinterpret_cast<uintptr_t>(GetPropW(hwnd, L"Gta6Uw.SharedSettings.1"))) {
        if (choices) SetPropW(hwnd, L"Gta6Uw.SharedSettings.1", reinterpret_cast<HANDLE>(choices));
        else RemovePropW(hwnd, L"Gta6Uw.SharedSettings.1");
    }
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
    publish_menu_settings(runtime);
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
    publish_menu_settings(runtime);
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
    if (auto *nav=runtime->get_private_data<player_ui::Navigation>()) {
        nav->overlay_open=open;
        if (!open) {
            nav->focus_panel=false; nav->close(runtime);
            if(auto *catalog=runtime->get_private_data<renderer_menu::Catalog>()) catalog->listening=-1;
        }
    }
    if (open) renderer_menu::refresh();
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
    auto *nav=runtime->create_private_data<player_ui::Navigation>();
    nav->load(runtime);
    if (auto api=renderer_menu::api()) nav->owns_f1=api(5,0,0,0,nullptr,0)==1;
    runtime->create_private_data<renderer_menu::Catalog>();
    auto *telemetry=runtime->create_private_data<Telemetry>();
    reshade::get_config_value(runtime,"CoolFoxTelemetry","Pinned",telemetry->pinned);
    apply(runtime);
}

static void destroy(effect_runtime *runtime) {
    RemovePropW(window(runtime), L"Gta6Uw.SharedSettings.1");
    RemovePropW(window(runtime), L"Gta6Uw.OverlayRequest.1");
    RemovePropW(window(runtime),L"CoolFox.FocusWanted.1");
    if (GetPropW(window(runtime),L"CoolFox.WindowModes.1"))
        PostMessageW(window(runtime),RegisterWindowMessageW(L"CoolFox.FocusControl.1"),0,0);
    RemovePropW(window(runtime),L"CoolFox.SentQuality.1");
    RemovePropW(window(runtime),L"CoolFox.PcKeysEnabled.1");
    if (auto *nav=runtime->get_private_data<player_ui::Navigation>()) nav->save_order(runtime);
    runtime->destroy_private_data<player_ui::Navigation>();
    runtime->destroy_private_data<renderer_menu::Catalog>();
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
    auto *catalog = runtime->get_private_data<renderer_menu::Catalog>();
    auto *nav = runtime->get_private_data<player_ui::Navigation>();
    if (!catalog || !nav) { ImGui::PopStyleVar(); return; }
    nav->guard_docking();
    catalog->update();
    for (auto &row:catalog->rows) nav->history.observe(row.id,row.selected);
    bool exclusive=false, focus=false;
    reshade::get_config_value(runtime,"CoolFoxDisplay","ExclusiveFullscreen",exclusive);
    reshade::get_config_value(runtime,"CoolFoxDisplay","KeepFocused",focus);
    // IDs above the catalog range are the add-on's native setting groups.
    enum : unsigned { scene=70000, quality, window_mode, focus_mode, pc, pin };
    auto *meter=runtime->get_private_data<Telemetry>();
    const std::array<int,6> values{display_mode(runtime),quality_setting(runtime),int(exclusive),int(focus),int(read_option(runtime,"Enabled")),int(meter && meter->pinned)};
    for(unsigned i=0;i<values.size();++i) nav->history.observe(scene+i,values[i]);
    auto apply_choice=[&](unsigned id,int value) {
        switch(id) {
        case scene: set_display(runtime,value); break;
        case quality: choose_quality(runtime,value); break;
        case window_mode: case focus_mode:
            reshade::set_config_value(runtime,"CoolFoxDisplay",id==window_mode?"ExclusiveFullscreen":"KeepFocused",value!=0);
            apply_window(runtime,true); publish_menu_settings(runtime); break;
        case pc:
            reshade::set_config_value(runtime,section,"Enabled",value!=0); apply(runtime); break;
        case pin:
            if (!meter) return false;
            meter->pinned=value!=0;
            reshade::set_config_value(runtime,"CoolFoxTelemetry","Pinned",meter->pinned); break;
        default: return catalog->send(id,unsigned(value));
        }
        return true;
    };
    auto set_native=[&](unsigned id,int value) {
        if (apply_choice(id,value)) nav->history.record(id,values[id-scene],value);
    };
    auto reset_native=[&](unsigned id) {
        ImGui::PushID(int(id));
        if(auto reset=nav->history.reset(id,values[id-scene])) set_native(id,*reset);
        ImGui::PopID();
    };
    const float panel_width=ImGui::GetContentRegionAvail().x;
    nav->picker(runtime,renderer_menu::api()!=nullptr);
    if (panel_width>=em*54) ImGui::SameLine(0,em);
    ImGui::SetNextItemWidth((std::min)(ImGui::GetContentRegionAvail().x*0.75f,em*22));
    ImGui::InputTextWithHint("##find","Find a setting...",nav->search,sizeof(nav->search));
    const bool searching=nav->search[0]!=0;
    if(searching) { ImGui::SameLine(); if(ImGui::SmallButton("Clear")) nav->search[0]=0; }
    if(!nav->history.edits.empty()) {
        auto edit=nav->history.edits.back();
        int current=-1;
        if (edit.id>=scene && edit.id<=pin) current=values[edit.id-scene];
        else for(auto &row:catalog->rows) if(row.id==edit.id) current=row.selected;
        const bool shortcut=ImGui::IsWindowFocused() && !ImGui::IsAnyItemActive() && !ImGui::GetIO().WantTextInput &&
            ImGui::IsKeyChordPressed(ImGuiMod_Ctrl|ImGuiKey_Z);
        ImGui::BeginDisabled(catalog->pending==int(edit.id));
        if ((ImGui::SmallButton("Undo last setting") || shortcut) && catalog->pending!=int(edit.id)) {
            if(current!=edit.after) nav->notice="This setting changed elsewhere. Its current value was kept.";
            if(current!=edit.after || apply_choice(edit.id,edit.before)) nav->history.edits.pop_back();
        }
        ImGui::EndDisabled();
    }
    if(!nav->notice.empty()) ImGui::TextWrapped("%s",nav->notice.c_str());
    if(nav->search[0]) {
        struct Link { const char *name; int section; };
        static const Link links[]={{"Camera, HUD and ultrawide resolution",player_ui::Display},
            {"Borderless or exclusive fullscreen",player_ui::Display},{"Keep game focused",player_ui::Display},
            {"Series S, Series X and PS5 Pro graphics presets",player_ui::Graphics},
            {"Keyboard and mouse controls, key bindings and prompts",player_ui::Controls},
            {"Frame time, cache and compact telemetry",player_ui::TelemetryTab}};
        bool any=false;
        for (auto link:links) if(player_ui::matches(link.name,nav->search)) {
            any=true;
            if (ImGui::Selectable(link.name)) { nav->select(link.section); nav->search[0]=0; break; }
        }
        if(nav->search[0]) {
            if (!catalog->draw(nullptr,*nav,runtime) && !any) ImGui::TextDisabled("No matching settings");
            ImGui::PopStyleVar(); return;
        }
    }
    nav->tabs(runtime,renderer_menu::api()!=nullptr);
    if (nav->active==player_ui::Display) {
        ImGui::SeparatorText("Camera and HUD");
        {
            static const char *labels[] = {"3440 x 1440", "2560 x 1080", "1920 x 810"};
            const int selected = display_mode(runtime);
            for (int mode = 2; mode <= 4; ++mode) {
                bool checked = selected == mode;
                ImGui::BeginDisabled(!camera || mode > max_display_mode(hwnd));
                if (ImGui::Checkbox(labels[mode - 2], &checked))
                    set_native(scene, checked ? mode : (mode == 2 ? 1 : 2));
                ImGui::EndDisabled();
            }
            if(camera) reset_native(scene);
            if (camera) {
                if (max_display_mode(hwnd) < 4) ImGui::TextDisabled("Lower resolutions require the updated VIctory adapter.");
                if (const auto *t = runtime->get_private_data<Telemetry>(); t && t->sceneWidth > 0) {
                    ImGui::TextWrapped("Scene  %d x %d     Output  %u x %u", t->sceneWidth, t->sceneHeight, t->width, t->height);
                if (t->render[0]>0) ImGui::TextDisabled("Upscaler input  %d x %d",t->render[0],t->render[1]);
                    if (t->sceneWidth != sizes[selected].width || t->sceneHeight != sizes[selected].height)
                        ImGui::TextWrapped("Waiting for the renderer to apply the selected plane size.");
                }
            } else ImGui::TextWrapped("A compatible Series X camera provider enables this setting.");
        }
        ImGui::SeparatorText("Window");
        {
            const bool supported = GetPropW(hwnd,L"CoolFox.WindowModes.1") != nullptr;
            ImGui::BeginDisabled(!supported);
            const bool select_borderless = ImGui::RadioButton("Borderless fullscreen",!exclusive);
            const bool select_exclusive = ImGui::RadioButton("Exclusive fullscreen",exclusive);
            if (select_borderless || select_exclusive) {
                set_native(window_mode,int(select_exclusive));
            }
            reset_native(window_mode);
            if (ImGui::Checkbox("Keep game focused",&focus)) {
                set_native(focus_mode,int(focus));
            }
            reset_native(focus_mode);
            ImGui::EndDisabled();
            if (!supported) ImGui::TextDisabled("Install the current window-mode adapter for this host.");
            else {
                const auto applied = reinterpret_cast<uintptr_t>(GetPropW(hwnd,L"CoolFox.WindowApplied.1"));
                ImGui::TextWrapped(applied == 3 ? "DXGI declined the switch. Reselect the mode after returning to the game." :
                    applied == 2 ? "DXGI exclusive fullscreen is active." : "Borderless fullscreen is active.");
                if (focus) ImGui::TextDisabled("The cursor releases in ReShade and when you switch apps.");
            }
        }
    }
    if (nav->active==player_ui::Graphics) {
        ImGui::SeparatorText("Console settings");
        static const char *names[]={"Series S", "Series X", "PS5 Pro settings"};
        const bool supported=GetPropW(hwnd,L"CoolFox.GraphicsProfiles.1")!=nullptr;
        int selection=quality_setting(runtime)-1;
        ImGui::BeginDisabled(!supported);
        if (ImGui::BeginCombo("Live preset",selection>=0?names[selection]:"Title defaults")) {
            for(int i=0;i<3;++i) if (ImGui::Selectable(names[i],selection==i)) set_native(quality,i+1);
            ImGui::EndCombo();
        }
        ImGui::EndDisabled();
        if(supported) reset_native(quality);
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
        catalog->draw("Graphics",*nav,runtime);
    }
    if (nav->active==player_ui::Performance) {
        catalog->draw("Performance",*nav,runtime);
    }
    if (nav->active==player_ui::Controls) {
        bool enabled = read_option(runtime, "Enabled");
        const uintptr_t context = reinterpret_cast<uintptr_t>(GetPropW(hwnd, L"CoolFox.ActiveContext.1"));
        ImGui::BeginDisabled(!input);
        if (ImGui::Checkbox("Enable PC controls and prompts", &enabled)) {
            set_native(pc,int(enabled));
        }
        ImGui::EndDisabled();
        if(input) reset_native(pc);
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
                    const auto api=renderer_menu::api();
                    const bool upstream=api && api(7,0,0,0,nullptr,0)==1;
                    if (context == 4 || context == 5) {
                        binding("Throttle / brake", context == 4 ? "Shift / Ctrl" : "W or Shift / S or Ctrl"); binding("Steer", "A / D");
                        binding("Aim / fire", "RMB / LMB");
                    } else if (context == 3) {
                        binding("Throttle / brake", "W / S"); binding("Steer", "A / D");
                        binding("Handbrake / duck", upstream ? "Shift / R" : "Space / X"); binding("Horn / lights", "E / H");
                        binding("Aim / fire", "RMB / LMB");
                    } else if (context == 2) {
                        binding("Move", "W A S D"); binding("Sprint / jump", upstream ? "Ctrl / Shift" : "Shift / Space");
                        binding("Aim / fire", "RMB / LMB"); binding("Reload / crouch", upstream ? "Space / R" : "R / Ctrl");
                        binding("Cover / weapon wheel", upstream ? "Q / hold Tab" : "Q / hold Tab or middle-click");
                        binding("Select highlighted weapon", "Move mouse, left-click");
                    }
                    if (context > 1) {
                        binding("Look / look behind", upstream ? "Mouse / middle-click or C" : "Mouse / C"); binding("Enter or exit", "F");
                        binding("Change view", "V");
                    } else binding("Player selector: X / Y", "Space / F");
                    binding("Accept / back", "Enter / Backspace"); binding("Pause", "Esc");
                    binding("Navigate / binocular zoom", "Arrows / mouse wheel");
                    binding("Click a prompt", "LMB in menus, Alt + LMB in play");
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
        if (auto api=renderer_menu::api(); api && api(7,0,0,0,nullptr,0)==1) ImGui::SeparatorText("Mouse sensitivity and additional bindings");
        catalog->draw("Controls",*nav,runtime);
    }
    if (nav->active==player_ui::TelemetryTab) {
        diagnostics(runtime);
        if (meter) {
            bool pinned=meter->pinned;
            if (ImGui::Checkbox("Show compact telemetry in game",&pinned)) set_native(pin,int(pinned));
            reset_native(pin);
        }
        catalog->draw("Telemetry",*nav,runtime);
    }
    if (nav->active==player_ui::Advanced) {
        catalog->draw("Advanced",*nav,runtime);
    }
    if (nav->active==player_ui::Session) {
        if (ImGui::Button("Refresh save list")) renderer_menu::refresh();
        catalog->draw("Session",*nav,runtime);
    }
    ImGui::PopStyleVar();
}

static void presented(effect_runtime *runtime) {
    const auto hwnd = window(runtime);
    // Click recognition needs the currently displayed frame. Settings requests
    // use persistent mailboxes and can wait until the next service tick.
    prompt_click::resolve(runtime,hwnd);
    auto *telemetry=runtime->get_private_data<Telemetry>();
    if (!telemetry) return;
    const auto previous_sample=telemetry->refreshed;
    sample(runtime,*telemetry);
    const bool sampled=previous_sample!=telemetry->refreshed;
    const bool service=sampled || telemetry->previous>=telemetry->next_service;
    const bool f1=runtime->is_key_pressed(VK_F1);
    if (f1 || service) {
        auto *nav=runtime->get_private_data<player_ui::Navigation>();
        if (nav && nav->owns_f1) {
            const auto request=reinterpret_cast<uintptr_t>(RemovePropW(hwnd,L"Gta6Uw.OverlayRequest.1"));
            if (request || (f1 && (nav->overlay_open || GetForegroundWindow()==hwnd))) {
                // ReShade processes its configured shortcut before this callback.
                char binding[64]{};
                size_t size=sizeof(binding);
                reshade::get_config_value(runtime,"INPUT","KeyOverlay",binding,&size);
                if (std::strtoul(binding,nullptr,10)==VK_F1) {
                    nav->focus_panel=nav->overlay_open;
                } else {
                    const bool open=request ? request==1 : !nav->overlay_open;
                    if (nav->overlay_open!=open && runtime->open_overlay(open,reshade::api::input_source::keyboard)) {
                        if (nav->overlay_open!=open) overlay_event(runtime,open,reshade::api::input_source::keyboard);
                        nav->focus_panel=open;
                    }
                }
            }
        }
    }
    if (!service) return;
    telemetry->next_service=telemetry->previous+std::chrono::milliseconds(50);
    const bool has_input = GetPropW(hwnd, capability) != nullptr;
    const bool has_camera = GetPropW(hwnd,L"CoolFox.NativeWide.1") && GetPropW(hwnd,L"CoolFox.CameraMode.1");
    const unsigned providers = (unsigned(max_display_mode(hwnd)) << 3) | unsigned(has_input) |
        (unsigned(has_camera) << 1) | (unsigned(GetPropW(hwnd,L"CoolFox.NativePrompts.1")!=nullptr)<<2);
    if (providers != telemetry->connected) {
        telemetry->connected = providers;
        apply(runtime);
    }
    // Diagnostic requests use the same saved settings and apply path as the panel.
    if (GetPropW(hwnd,L"CoolFox.WindowModes.1")) {
        const auto mode = reinterpret_cast<uintptr_t>(RemovePropW(hwnd,L"CoolFox.WindowRequest.1"));
        const auto focus = reinterpret_cast<uintptr_t>(RemovePropW(hwnd,L"CoolFox.FocusRequest.1"));
        if (mode == 1 || mode == 2) reshade::set_config_value(runtime,"CoolFoxDisplay","ExclusiveFullscreen",mode == 2);
        if (focus == 1 || focus == 2) reshade::set_config_value(runtime,"CoolFoxDisplay","KeepFocused",focus == 2);
        if (mode || focus) publish_menu_settings(runtime);
        if (mode || focus || (sampled && GetPropW(hwnd,L"CoolFox.FocusWanted.1"))) apply_window(runtime,GetPropW(hwnd,menu_open) != nullptr);
    }
    if (sampled && has_camera && telemetry->mode != display_mode(runtime))
        apply_display(runtime);
    if (sampled && GetPropW(hwnd,L"CoolFox.GraphicsProfiles.1")) {
        static const UINT message=RegisterWindowMessageW(L"CoolFox.GraphicsProfile.1");
        if(message && GetPropW(hwnd,L"CoolFox.SentQuality.1")) PostMessageW(hwnd,message,0,0);
        const int profile=quality_setting(runtime);
        const auto sent=reinterpret_cast<uintptr_t>(GetPropW(hwnd,L"CoolFox.SentQuality.1"));
        const auto status=reinterpret_cast<uintptr_t>(GetPropW(hwnd,L"CoolFox.QualityStatus.1"));
        if (profile && (sent!=static_cast<uintptr_t>(profile) || status==1)) request_quality(runtime,profile);

    }

    if (GetPropW(hwnd,L"CoolFox.GraphicsProfiles.1")) {
        const auto request=reinterpret_cast<uintptr_t>(RemovePropW(hwnd,L"CoolFox.QualityRequest.1"));
        if(request>=1 && request<=3) choose_quality(runtime,static_cast<int>(request));
    }
    if (sampled) publish_menu_settings(runtime);
    if (telemetry->sync_prompt && telemetry->shader) {
        telemetry->sync_prompt = false;
        apply(runtime);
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
