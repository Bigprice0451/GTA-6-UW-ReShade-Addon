#pragma once
#include <chrono>
#include <cmath>
#include <cstdio>

// One sampler per swap chain. The frame path takes a timestamp and accumulates
// two numbers. Window state, title readback and effect queries run twice a second.
struct __declspec(uuid("D2A64C35-4146-422F-81D9-41AEBB2FA917")) Telemetry {
    using Clock = std::chrono::steady_clock;
    Clock::time_point previous{}, refreshed{}, next_service{};
    double total = 0, peak = 0;
    unsigned frames = 0;
    float mean = 0, worst = 0, aspect = 0;
    char compact_metrics[96]{};
    float history[40]{};
    int count = 0, next = 0, mode = 0, pad = 0;
    uint32_t width = 0, height = 0;
    int render[2]{}, hud[2]{}, sceneWidth = 0, sceneHeight = 0;
    bool pinned = true, provider = false, wide = true, effects = false;
    bool pc = false, prompts = false, shader = false, titleRead = false;
    const char *health = "Waiting for first sample";
    unsigned faults = 0;
    unsigned connected = 0;
    bool sync_prompt = true;
};
// Older launchers only supply the slot and use a three-launch cycle.
static int cache_cycle_number(const wchar_t *name, int missing) {
    wchar_t value[3]{};
    const DWORD count = GetEnvironmentVariableW(name, value, 3);
    if (!count) return missing;
    if (count >= 3) return -1;
    int number = 0;
    for (DWORD i = 0; i < count; ++i) {
        if (value[i] < L'0' || value[i] > L'9') return -1;
        number = number * 10 + (value[i] - L'0');
    }
    return number;
}
static void cache_cycle_line() {
    static const int length = cache_cycle_number(L"GTA6_CACHE_CYCLE_LENGTH", 3);
    static const int launch = cache_cycle_number(L"GTA6_CACHE_CYCLE_LAUNCH", -1);
    if (length < 1 || launch < 0 || launch > length) return;
    if (!launch) { ImGui::Text("Cache 0/%d  |  First launch is free", length); return; }
    if (launch == length) ImGui::Text("Cache %d/%d  |  Reset next launch", launch, length);
    else ImGui::Text("Cache %d/%d  |  Reset in %d launches", launch, length, length + 1 - launch);
}
static bool title_value(HMODULE image, size_t offset, void *out, size_t size) {
    SIZE_T read = 0;
    return image && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const char *>(image) + offset,
        out, size, &read) && read == size;
}
static void sample(effect_runtime *runtime, Telemetry &t) {
    const auto now = Telemetry::Clock::now();
    if (t.previous.time_since_epoch().count()) {
        double ms = std::chrono::duration<double,std::milli>(now-t.previous).count();
        t.total += ms;
        t.peak = (std::max)(t.peak, ms);
        ++t.frames;
    }
    t.previous = now;
    if (now-t.refreshed < std::chrono::milliseconds(500)) return;
    t.refreshed = now;
    if (t.frames && t.total > 0) {
        t.mean = static_cast<float>(t.total/t.frames);
        t.worst = static_cast<float>(t.peak);
        t.history[t.next] = t.mean;
        t.next = (t.next + 1) % 40;
        t.count = (std::min)(40, t.count+1);
    }
    t.total=0; t.peak=0; t.frames=0;
    const auto hwnd=window(runtime);
    t.mode=static_cast<int>(reinterpret_cast<uintptr_t>(GetPropW(hwnd,L"CoolFox.CameraMode.1")));
    t.pad=static_cast<int>(reinterpret_cast<uintptr_t>(GetPropW(hwnd,input_mode)));
    t.provider=GetPropW(hwnd,capability)!=nullptr;
    t.wide=wide_enabled(runtime);
    t.pc=read_option(runtime,"Enabled");
    t.effects=runtime->get_effects_state();
    const auto fx=runtime->find_technique("CoolFoxPcPrompts.fx","CoolFoxPcPrompts");
    t.shader=fx.handle!=0;
    const bool native=GetPropW(hwnd,L"CoolFox.NativePrompts.1")!=nullptr;
    t.prompts=native ? (t.pc && GetPropW(hwnd,L"CoolFox.PromptMovie.1")) :
        t.shader && runtime->get_technique_state(fx) && t.effects;
    if(native && t.prompts && !GetPropW(hwnd,L"CoolFox.PcPrompts.1"))
        SetPropW(hwnd,L"CoolFox.PcPrompts.1",reinterpret_cast<HANDLE>(1));
    runtime->get_screenshot_width_and_height(&t.width,&t.height);
    if (t.pinned && t.mean>0) {
        std::snprintf(t.compact_metrics,sizeof(t.compact_metrics),"%.0f FPS   %.1f ms   %u x %u",
            1000/t.mean,t.mean,t.width,t.height);
    }
    // Other bridge implementations can expose the same controls with their own
    // mapping mechanism. Raw title readback is optional and version-specific.
    const auto image=GetModuleHandleW(L"victory-image-b99f876b74d4a77f.dll");
    t.titleRead=t.mode && title_value(image,0x6c32270,&t.aspect,sizeof(t.aspect)) &&
        title_value(image,0x92d7924,t.hud,sizeof(t.hud)) &&
        std::isfinite(t.aspect) && t.aspect>0 && t.hud[0]>0 && t.hud[1]>0;
    if (!t.titleRead || !title_value(image,0x99fecf8,t.render,sizeof(t.render)))
        t.render[0] = t.render[1] = 0;
    const int desired = display_mode(runtime);
    t.sceneWidth = static_cast<int>(reinterpret_cast<uintptr_t>(GetPropW(hwnd,L"CoolFox.SceneW.1")));
    t.sceneHeight = static_cast<int>(reinterpret_cast<uintptr_t>(GetPropW(hwnd,L"CoolFox.SceneH.1")));
    RECT client{};
    const float wideAspect = GetClientRect(hwnd, &client) && client.bottom > 0 ?
        static_cast<float>(client.right) / client.bottom : 3440.0f/1440;
    const bool mismatch=t.titleRead && std::abs(t.aspect-(t.wide?wideAspect:16.0f/9))>0.001f;
    t.faults=0;
    if (!t.provider) t.faults |= 1;
    if (!t.mode) t.faults |= 2;
    if (t.mode && t.mode!=desired) t.faults |= 4;
    // New adapters present at the native panel size while scaling only the scene.
    const bool panelHud = GetPropW(hwnd,L"CoolFox.PanelHud.1") != nullptr;
    const DisplaySize expectedOutput = panelHud ? sizes[2] : sizes[desired];
    if (t.mode && t.wide && (t.width!=static_cast<unsigned>(expectedOutput.width) ||
        t.height!=static_cast<unsigned>(expectedOutput.height))) t.faults |= 8;
    if (mismatch || (t.titleRead && t.hud[0]*9 != t.hud[1]*16)) t.faults |= 16;
    if (t.provider && t.pc && !t.prompts) t.faults |= 32;
    const int expectedPad=4;
    if (t.provider && t.pad!=3 && t.pad!=(t.pc ? expectedPad : 0)) t.faults |= 64;
    t.health=(!t.provider && !t.mode) ? "Telemetry only | camera and input unavailable" :
        !t.provider ? "Camera available | input unavailable" :
        !t.mode ? "Input available | camera unavailable" :
        (t.faults&4) ? "Camera change pending" :
        (t.faults&8) ? "Output size differs from profile" :
        (t.faults&16) ? "Camera or HUD differs from profile" :
        (t.faults&32) ? (native?"Waiting for title button icons":!t.shader?"Prompt shader missing":!t.effects?"ReShade effects disabled":"Prompt shader disabled") :
        (t.faults&64) ? "Input layout differs from request" :
        t.titleRead ? "Camera, HUD and controls ready" : "Bridge ready | native readback unavailable";
    if (hwnd) {
        // The out-of-process status tool reads only these sampled, scaled integers.
        SetPropW(hwnd,L"CoolFox.FrameUs.1",reinterpret_cast<HANDLE>(static_cast<uintptr_t>(t.mean*1000)));
        SetPropW(hwnd,L"CoolFox.PeakUs.1",reinterpret_cast<HANDLE>(static_cast<uintptr_t>(t.worst*1000)));
        SetPropW(hwnd,L"CoolFox.Health.1",reinterpret_cast<HANDLE>(static_cast<uintptr_t>(1+t.faults)));
    }
}
static void diagnostics(effect_runtime *runtime) {
    auto *t=runtime->get_private_data<Telemetry>();
    if (!t || !ImGui::CollapsingHeader("Live diagnostics",ImGuiTreeNodeFlags_DefaultOpen)) return;
    ImGui::TextColored(t->faults ? ImVec4(1,.78f,.4f,1) : ImVec4(.47f,.89f,.78f,1),"%s",t->health);
    cache_cycle_line();
    if (t->mean>0) {
        ImGui::Text("%.1f FPS    %.1f ms average    %.1f ms slowest",1000/t->mean,t->mean,t->worst);
        ImGui::PlotLines("##framehistory",t->history,t->count,t->count==40?t->next:0,nullptr,0,FLT_MAX,ImVec2(-1,ImGui::GetFontSize()*2.4f));
    }
    ImGui::Text("Output  %u x %u    |    Camera request  %s",t->width,t->height,t->wide?"Ultrawide":"Standard");
    if (t->render[0] > 0 && t->render[1] > 0)
        ImGui::Text("Internal render  %d x %d",t->render[0],t->render[1]);
    if(t->titleRead) ImGui::Text("Title camera  %.4f    |    HUD  %d x %d",t->aspect,t->hud[0],t->hud[1]);
    else ImGui::TextDisabled("Native camera and HUD readback unavailable");
    ImGui::Text("Host camera  %s    |    Input  %s",t->mode>=2?"Ultrawide":t->mode==1?"Standard":"Unavailable",
        !t->provider?"Unavailable":t->pad==3?"Paused for overlay":t->pad==4?context_name(reinterpret_cast<uintptr_t>(GetPropW(window(runtime),L"CoolFox.ActiveContext.1"))):"Stock");
    if(GetPropW(window(runtime),L"CoolFox.NativePrompts.1")) ImGui::Text("Title prompts  %s",t->prompts?"Active":t->pc?"Waiting":"Off");
    else ImGui::Text("Prompt shader  %s",!t->shader?"Missing":t->prompts?"Active":!t->effects?"Global effects off":"Off");
}
static void compact_telemetry(effect_runtime *runtime) {
    if (auto *nav=runtime->get_private_data<player_ui::Navigation>()) {
        if (nav->docking_guard) nav->release_docking();
        if (nav->focus_panel && nav->overlay_open) {
            ImGui::SetWindowFocus(panel_title);
            nav->focus_panel=false;
        }
    }
    auto *t=runtime->get_private_data<Telemetry>();
    if (!t || !t->pinned || t->mean<=0) return;
    const float gap=ImGui::GetFontSize();
    ImGui::SetNextWindowPos(ImVec2(gap,ImGui::GetIO().DisplaySize.y-gap),ImGuiCond_Always,ImVec2(0,1));
    ImGui::SetNextWindowBgAlpha(.88f);
    const auto flags=ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoInputs|
        ImGuiWindowFlags_NoDocking|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoFocusOnAppearing;
    if(ImGui::Begin("##VictoryWideTelemetry",nullptr,flags)) {
        ImGui::TextUnformatted(t->compact_metrics);
        cache_cycle_line();
        ImGui::TextColored(t->faults?ImVec4(1,.78f,.4f,1):ImVec4(.47f,.89f,.78f,1),"%s",t->health);
    }
    ImGui::End();
}
