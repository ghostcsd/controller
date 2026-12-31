#pragma once
#include <vector>

enum class Kind { Slider, Mode, Multi, Bool, Key };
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

inline std::vector<Category> g_categories = {
   {"Combat", {
    {"Anti Knockback", {{Kind::Slider, "Sideways kept %", 0, 0, 100},
                        {Kind::Slider, "Upward kept %", 100, 0, 100}}},
    {"Spear Swap", {{Kind::Slider, "Spear slot", 2, 1, 9},
                    {Kind::Key, "Key", 'R'},
                    {Kind::Bool, "Swap back", 1}}},
    {"Trigger Bot", {
        {Kind::Slider, "Delay ticks", 1, 0, 10},
        {Kind::Multi, "Targets", 0, 0, 1,
         {"Players", "Mobs", "Animals"}, 2},
        {Kind::Slider, "Extra reach", 0.0f, 0.0f, 9.0f},
        {Kind::Key, "Toggle key", 'G'}
    }},

{"Kill Aura", {
    {Kind::Slider, "Range", 4.0f, 1.0f, 6.0f},
    {Kind::Bool, "Attack Behind", 1},
    {Kind::Multi, "Targets", 0, 0, 1,
     {"Players", "Mobs", "Animals"}, 2}
}},
 {"Aim Assist", {
        {Kind::Bool, "Hold Right Click", 1},
        {Kind::Slider, "Range", 4.0f, 1.0f, 4.0f},
        {Kind::Slider, "Smoothness", 5.0f, 1.0f, 10.0f},
        // Keep Targets fourth: the code reads settings by position.

        {Kind::Multi, "Targets", 0, 0, 1,
         {"Players", "Mobs", "Animals"}, 2},
        {Kind::Slider, "Max angle", 60, 10, 180}
    }}
}},
    {"Movement", { {"Bunny Hop", {{Kind::Bool, "Speed boost", 1},
                              {Kind::Slider, "Blocks per sec", 8, 6, 100}}} }},
   {"Render", {
    {"Full Bright"},
    {"Slow Swing", {{Kind::Slider, "Times slower", 3, 2, 6}}},
    {"Shaders", {{Kind::Slider, "Warmth", 0.6f, 0, 1}, {Kind::Slider, "Bloom", 0.5f, 0, 1},
                 {Kind::Slider, "Vignette", 0.3f, 0, 1}, {Kind::Slider, "Sharpen", 0.3f, 0, 1}}},
    {"HUD", {{Kind::Bool, "Coordinates", 1}}},
    {"Hole Detector", {
        {Kind::Bool, "Purple Highlights", 1},
        {Kind::Bool, "Detect 1x2 Tunnels", 1},
        {Kind::Bool, "Detect Staircases", 1},
        {Kind::Slider, "Scan Range", 32.0f, 8.0f, 64.0f}
    }}
}},
{"Player", {}},
{"Misc", {
    {"Aurora Sky", {{Kind::Slider, "Brightness", 0.7f, 0, 1}, {Kind::Bool, "Always night", 1}}},
    {"Realistic Rain", {{Kind::Slider, "Intensity", 0.6f, 0, 1}}},
    {"Spotify Lyrics"},
{"ESP", {
    {Kind::Mode, "Show", 0, 0, 2,
     {"Zombies", "Monsters", "All"}},
    {Kind::Bool, "Skeleton ESP", 1},
    {Kind::Bool, "Tracers", 1},
    {Kind::Slider, "Tracer Thickness", 1.5f, 1.0f, 5.0f}
}},
    {"Custom FOV", {
        {Kind::Slider, "FOV", 90, 30, 150}
    }},

    {"Balisong", {
        {Kind::Bool, "Flipping Animation", 1},
        {Kind::Mode, "Netherite", 0, 0, 1,
         {"Gold", "Default"}},
        {Kind::Mode, "Iron", 0, 0, 1,
         {"Ruby", "Default"}}
    }}
}},
};
