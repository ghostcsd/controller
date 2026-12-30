#pragma once
#include <vector>

enum class Kind { Slider, Mode, Multi, Bool };
struct Setting {
    Kind kind; const char* name;
    float value = 0, min = 0, max = 1;        // Mode: value = index. Bool: 0 or 1.
    std::vector<const char*> options = {};
    unsigned mask = 0;                         // Multi: one bit per option.
    float anim = 0;
};
struct Module {
    const char* name; std::vector<Setting> settings = {};
    bool enabled = false, expanded = false;
    float onAnim = 0, openAnim = 0, hoverAnim = 0, height = 0;
};
struct Category { const char* name; std::vector<Module> modules; };

// Combat entries are PLACEHOLDERS (UI only). Replace with your own list.
inline std::vector<Category> g_categories = {
    {"Combat", {
        {"Kill Aura", {{Kind::Slider, "Range", 3, 1, 3},
                       {Kind::Mode, "Priority", 0, 0, 1, {"Distance", "Health", "Angle"}},
                       {Kind::Multi, "Targets", 0, 0, 1, {"Players", "Mobs", "Animals"}, 1}}},
        {"Trigger Bot", {{Kind::Slider, "Delay ticks", 1, 0, 10}, {Kind::Bool, "Weapon only", 1}}},
        {"Auto Crit"},
    }},
    {"Movement", {}}, {"Render", {}}, {"Player", {}}, {"Misc", {}},
};
