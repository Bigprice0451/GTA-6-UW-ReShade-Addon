#pragma once
#include <sstream>
#include <string>

// Optional ABI exported by the managed host. Labels, choices and whether a
// setting is live come from F1's catalog; older forks keep the native tabs.
namespace renderer_menu {
using Query = int (__cdecl *)(int, int, unsigned, unsigned, char *, size_t);
inline Query api() {
    static const auto query = reinterpret_cast<Query>(GetProcAddress(GetModuleHandleW(nullptr), "Gta6UwMenuV1"));
    return query;
}
inline void refresh() { if (auto q = api()) q(3, 0, 0, 0, nullptr, 0); }

struct Help {const char *original,*label,*tip;};
inline constexpr Help help[] = {
    {"MFG UNLOCKER (MOD, RTX 20/30)","MFG Unlocker (RTX 20/30)","Optional compatibility mod for older cards. The RTX 4090 supports NVIDIA frame generation directly."},
    {"DLSS","DLSS render scale","Changes the resolution rendered before upscaling. The renderer lists which modes it can change during play."},
    {"FRAME GENERATION","Frame generation","Changes the number of displayed frames per rendered frame when the backend is ready."},
    {"FRAME GEN TYPE","Frame generation provider","Chooses the upscaling library to initialize at launch."},
    {"FRAME RATE CAP","Frame rate limit","Controls the renderer pacing clock. 60 FPS targets 16.7 ms per frame."},
    {"DLSS MODEL","DLSS model preset","Applies the selected NVIDIA model on the next DLSS evaluation."},
    {"LIGHT ESTIMATE","Indirect lighting strength","Adjusts estimated light from nearby surfaces."},
    {"REFLECTION ESTIMATE","Estimated reflections","Uses nearby light for reflection rays that miss geometry."},
    {"FOG CAP","Volumetric lighting limit","Limits the estimated light scattered by fog."},
    {"WATER LIGHT","Water lighting","Controls the tiled light pass for water."},
    {"HEAT HAZE AND DECAL DEFRAG","Heat haze and decal processing","Enables or skips these two GPU passes."},
    {"EARLY DEPTH TEST","Early depth testing","Changes how the renderer compiles pixel shaders."},
    {"FPS AT THE TOP","Show FPS","Displays the frame rate in the top corner."},
    {"STATS PANEL (F3)","Renderer statistics (F3)","Shows the renderer's own frame and GPU statistics."},
    {"JOIN PARTS","Submissions per batch","Controls how many compatible submissions the renderer groups together."},
    {"TEXTURE NO WAIT","Texture uploads without waiting","Controls how the renderer handles a busy streamed texture."},
};
inline const Help *help_for(const std::string &label) {
    for (const auto &item:help) if(label==item.original) return &item;
    return nullptr;
}
struct Row {
    unsigned id;
    std::string group, label, shown;
    std::vector<std::string> choices;
    int selected = -1;
    bool live = false;
    char binding_kind=0;
    const Help *guide=nullptr;
};
struct __declspec(uuid("0B58D4CB-A75F-44C0-848B-9FA4CAFC752C")) Catalog {
    int revision = -1;
    bool requested = false;
    int pending=-1, listening=-1;
    std::vector<Row> rows;
    std::string note, error;
    int confirm = -1, confirm_revision = -1;

    void update() {
        const auto q = api();
        if (!requested && q) { refresh(); requested = true; }
        if (!q || q(0,0,0,0,nullptr,0) == revision) return;
        const int bytes = q(4,0,0,0,nullptr,0);
        if (bytes <= 0) return;
        std::vector<char> buffer(size_t(bytes) + 1);
        const int version = q(1,0,0,0,buffer.data(),buffer.size());
        if (version < 0) return; // Catalog grew between queries; retry next draw.
        rows.clear();
        note.clear();
        std::istringstream lines(buffer.data());
        std::string line;
        while (std::getline(lines,line)) {
            std::istringstream cells(line);
            std::vector<std::string> parts;
            std::string cell;
            while (std::getline(cells,cell,'\t')) parts.push_back(cell);
            if (parts.size() >= 2 && parts[0] == "N") { note = parts[1]; continue; }
            if (parts.size() < 4) continue;
            Row row{};
            row.id = unsigned(std::strtoul(parts[1].c_str(),nullptr,10));
            row.group = parts[2]; row.label = parts[3]; row.guide=help_for(row.label);
            if (parts[0] == "S" && parts.size() >= 8) {
                row.selected = std::atoi(parts[4].c_str());
                row.live = parts[5] == "1"; row.shown = parts[6];
                row.choices.assign(parts.begin()+7,parts.end());
            } else if ((parts[0]=="K" || parts[0]=="T") && parts.size()>=5) {
                row.binding_kind=parts[0][0]; row.shown=parts[4];
            } else if (parts[0] != "A") continue;
            rows.push_back(std::move(row));
        }
        revision = version;
        pending = -1;
        if (confirm_revision != revision) confirm = -1;
    }
    bool send(unsigned id, unsigned value) {
        if (api()(2,revision,id,value,nullptr,0)) { error.clear(); pending=int(id); return true; }
        error = "The settings changed. Select your choice again."; refresh(); return false;
    }
    bool draw(const char *group,player_ui::Navigation &nav,effect_runtime *runtime) {
        if (!api()) return false;
        bool matched=false;
        update();
        const float em=ImGui::GetFontSize();
        const bool wide=ImGui::GetContentRegionAvail().x>=em*38;
        const bool table=wide && ImGui::BeginTable("##rendererSettings",2,
            ImGuiTableFlags_RowBg|ImGuiTableFlags_SizingStretchProp|ImGuiTableFlags_PadOuterX);
        if(table) {
            ImGui::TableSetupColumn("Setting",ImGuiTableColumnFlags_WidthStretch,0.42f);
            ImGui::TableSetupColumn("Selection",ImGuiTableColumnFlags_WidthStretch,0.58f);
        }
        for (const auto &row : rows) {
            if (group && row.group != group) continue;
            if (!group && !(player_ui::matches(row.label,nav.search) || player_ui::matches(row.group,nav.search) || (row.guide && player_ui::matches(row.guide->label,nav.search)))) continue;
            matched=true;
            if(table) { ImGui::TableNextRow(); ImGui::TableSetColumnIndex(0); }
            ImGui::PushID(static_cast<int>(row.id));
            if (row.binding_kind) {
                ImGui::TextWrapped("%s",row.label.c_str());
                if(table) ImGui::TableSetColumnIndex(1);
                if (row.binding_kind=='T') {
                    if (ImGui::SmallButton("-")) send(row.id,1);
                    ImGui::SameLine(); ImGui::TextUnformatted(row.shown.c_str()); ImGui::SameLine();
                    if (ImGui::SmallButton("+")) send(row.id,2);
                } else {
                    bool awaiting=listening==int(row.id);
                    if(ImGui::Button(awaiting?"Press a key...":row.shown.c_str())) listening=awaiting?-1:int(row.id);
                    ImGui::SetItemTooltip("Assign an additional key or side mouse button. Esc cancels.");
                    if(row.shown!="None") {
                        ImGui::SameLine();
                        if(ImGui::SmallButton("Clear")) { send(row.id,0); listening=-1; }
                    }
                    if(awaiting && listening==int(row.id)) {
                        unsigned key=runtime->last_key_pressed();
                        if(!key || !runtime->is_key_pressed(key)) key=0;
                        if(runtime->is_mouse_button_pressed(3)) key=5;
                        if(runtime->is_mouse_button_pressed(4)) key=6;
                        if(key) { if(key!=VK_ESCAPE) send(row.id,key); listening=-1; }
                    }
                }
            } else if (row.choices.empty()) {
                if (ImGui::Button(row.label.c_str())) {
                    if (row.id == 129 || row.id == 132) send(row.id,0);
                    else { confirm = int(row.id); confirm_revision = revision; }
                }
                if (confirm == int(row.id)) {
                    ImGui::SameLine();
                    if (ImGui::Button("Confirm")) { send(row.id,0); confirm = -1; }
                    ImGui::SameLine();
                    if (ImGui::Button("Cancel")) confirm = -1;
                }
            } else {
                ImGui::AlignTextToFramePadding();
                ImGui::TextWrapped("%s",row.guide?row.guide->label:row.label.c_str());
                if(row.guide) ImGui::SetItemTooltip("%s",row.guide->tip);
                if(table) ImGui::TableSetColumnIndex(1);
                nav.history.observe(row.id,row.selected);
                auto choose = [&](int index) {
                    if (send(row.id,unsigned(index))) nav.history.record(row.id,row.selected,index);
                };
                ImGui::SetNextItemWidth((std::min)(ImGui::GetContentRegionAvail().x*0.68f, ImGui::GetFontSize()*15));
                bool binary=row.choices.size()==2 && ((row.choices[0]=="ON" && row.choices[1]=="OFF") || (row.choices[0]=="OFF" && row.choices[1]=="ON"));
                if(binary && row.selected>=0) {
                    bool on=row.shown=="ON";
                    if (ImGui::Checkbox(on?"On###value":"Off###value",&on)) choose(row.choices[0]==(on?"ON":"OFF")?0:1);
                } else if (ImGui::BeginCombo("##choice",row.shown.c_str())) {
                    for (size_t i=0; i<row.choices.size(); ++i) {
                        if (ImGui::Selectable(row.choices[i].c_str(),int(i)==row.selected))
                            choose(int(i));
                    }
                    ImGui::EndCombo();
                }
                ImGui::SameLine();
                ImGui::TextDisabled("%s",row.live ? "Live" : "Next launch");
                if(auto reset=nav.history.reset(row.id,row.selected)) choose(*reset);
            }
            ImGui::PopID();
        }
        if(table) ImGui::EndTable();
        if (!error.empty()) ImGui::TextWrapped("%s",error.c_str());
        if (!note.empty() && group) ImGui::TextDisabled("%s",note.c_str());
        return matched;
    }
};
}
