#pragma once
#include <array>
#include <cctype>
#include <map>
#include <optional>
#include <string>

namespace player_ui {
inline bool matches(const std::string &text,const char *needle) {
    return std::search(text.begin(),text.end(),needle,needle+std::strlen(needle),[](unsigned char a,unsigned char b) {return std::tolower(a)==std::tolower(b);})!=text.end();
}
enum Section { Display, Graphics, Performance, Controls, TelemetryTab, Advanced, Session, SectionCount };
inline constexpr std::array<const char *,SectionCount> titles{
    "Display","Graphics","Performance","Controls","Telemetry","Advanced","Session"
};
inline constexpr std::array<int,SectionCount> defaults{Display,Graphics,Performance,Controls,TelemetryTab,Advanced,Session};
inline bool available(int id, bool renderer) {
    return renderer || (id != Performance && id != Advanced && id != Session);
}

struct Edit { unsigned id; int before, after; };
struct History {
    std::map<unsigned,int> entry;
    std::vector<Edit> edits;
    void observe(unsigned id,int current) { if (current>=0) entry.try_emplace(id,current); }
    void record(unsigned id,int before,int after) {
        if (before < 0 || before == after) return;
        observe(id,before);
        if (edits.size() == 32) edits.erase(edits.begin());
        edits.push_back({id,before,after});
    }
    std::optional<int> reset(unsigned id,int current) {
        observe(id,current);
        auto it=entry.find(id);
        if (it==entry.end() || it->second==current) return {};
        if (ImGui::SmallButton("Reset")) return it->second;
        ImGui::SetItemTooltip("Restore this setting to its value when the overlay opened.");
        return {};
    }
};

struct __declspec(uuid("12630C9E-9B35-4001-9198-AFE44C36F13A")) Navigation {
    std::array<int,SectionCount> order=defaults;
    int active=Display;
    int previous_active=-1;
    bool order_dirty=false, picker_was_open=false;
    char search[96]{};
    bool focus_tab=true;
    bool owns_f1=false, overlay_open=false, focus_panel=false;
    History history;
    int panel_frame=-1;
    bool docking_guard=false, previous_docking=false;
    void guard_docking() {
        if (!ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows) && !ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)) return;
        panel_frame=ImGui::GetFrameCount();
        if (!docking_guard) {
            previous_docking=ImGui::GetIO().ConfigDockingWithShift;
            ImGui::GetIO().ConfigDockingWithShift=true;
            docking_guard=true;
        }
    }
    void release_docking() {
        if (docking_guard && panel_frame!=ImGui::GetFrameCount()) {
            ImGui::GetIO().ConfigDockingWithShift=previous_docking;
            docking_guard=false;
        }
    }
    std::string notice;

    void load(effect_runtime *runtime) {
        // Numeric section IDs stay stable if the user-facing names change.
        char saved[SectionCount+2]{};
        size_t count=sizeof(saved);
        if (reshade::get_config_value(runtime,"Gta6UwMenu","Order",saved,&count) && std::strlen(saved)==SectionCount) {
            unsigned seen=0;
            for (int i=0;i<SectionCount;++i) { int id=saved[i]-'0'; if (id>=0 && id<SectionCount) seen|=1u<<id; }
            if (seen==(1u<<SectionCount)-1) for(int i=0;i<SectionCount;++i) order[i]=saved[i]-'0';
        }
        reshade::get_config_value(runtime,"Gta6UwMenu","Section",active);
        if (active<0 || active>=SectionCount) active=Display;
        previous_active=active;
    }
    void save_order(effect_runtime *runtime) {
        if (order_dirty) {
            char value[SectionCount+1]{};
            for(int i=0;i<SectionCount;++i) value[i]=static_cast<char>('0'+order[i]);
            reshade::set_config_value(runtime,"Gta6UwMenu","Order",static_cast<const char *>(value)); order_dirty=false;
        }
    }
    void close(effect_runtime *runtime) {
        save_order(runtime);
        history={}; search[0]='\0'; notice.clear(); picker_was_open=false;
    }
    void select(int id) { active=id; focus_tab=true; }
    void picker(effect_runtime *runtime,bool renderer) {
        if (!available(active,renderer)) select(Display);
        const float label=ImGui::CalcTextSize("Section").x+2*ImGui::GetStyle().ItemInnerSpacing.x;
        ImGui::SetNextItemWidth((std::max)(1.0f,(std::min)(ImGui::GetContentRegionAvail().x-label,ImGui::GetFontSize()*22)));
        bool open=ImGui::BeginCombo("Section",titles[active]);
        if (open) {
            ImGui::TextDisabled("Drag to reorder sections");
            int from=-1,to=-1;
            for(int i=0;i<SectionCount;++i) {
                int id=order[i];
                if (!available(id,renderer)) continue;
                ImGui::PushID(id);
                if (ImGui::Selectable(titles[id],id==active)) select(id);
                if (ImGui::BeginDragDropSource()) {
                    ImGui::SetDragDropPayload("GTA6_SECTION",&id,sizeof(id));
                    ImGui::TextUnformatted(titles[id]); ImGui::EndDragDropSource();
                }
                if (ImGui::BeginDragDropTarget()) {
                    if (auto p=ImGui::AcceptDragDropPayload("GTA6_SECTION")) {
                        int dragged=*static_cast<const int *>(p->Data);
                        auto it=std::find(order.begin(),order.end(),dragged);
                        if (it!=order.end()) {from=int(it-order.begin());to=i;}
                    }
                    ImGui::EndDragDropTarget();
                }
                ImGui::PopID();
            }
            if (from>=0 && from!=to) {
                if(from<to) std::rotate(order.begin()+from,order.begin()+from+1,order.begin()+to+1);
                else std::rotate(order.begin()+to,order.begin()+from,order.begin()+from+1);
                order_dirty=true;
            }
            ImGui::Separator();
            if (ImGui::SmallButton("Restore default order")) {order=defaults; order_dirty=true;}
            ImGui::EndCombo();
        }
        if (!open && picker_was_open) save_order(runtime);
        picker_was_open=open;
    }
    void tabs(effect_runtime *runtime,bool renderer) {
        if (ImGui::BeginTabBar("Gta6SettingsTabs",ImGuiTabBarFlags_FittingPolicyScroll)) {
            const int wanted=active;
            const bool force=focus_tab;
            focus_tab=false;
            for (int id:order) {
                if (!available(id,renderer)) continue;
                if (ImGui::BeginTabItem(titles[id],nullptr,force && id==wanted?ImGuiTabItemFlags_SetSelected:0)) {
                    if (!force) active=id;
                    ImGui::EndTabItem();
                }
            }
            ImGui::EndTabBar();
        }
        if (active!=previous_active) {
            reshade::set_config_value(runtime,"Gta6UwMenu","Section",active);
            previous_active=active;
        }
    }
};
}
