#define NOMINMAX
#include <windows.h>
#include "menu.h"
#include "modules.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
ImFont* g_body = nullptr; ImFont* g_title = nullptr;
float g_open = 0, g_time = 0, g_alpha = 1;
struct Column { ImVec2 drag{0, 0}; float content = 0, height = 0; } g_cols[5];

// Frame-rate independent easing toward a target.
void Approach(float& v, float target, float speed = 14.f) {
    v += (target - v) * (1.f - std::exp(-speed * ImGui::GetIO().DeltaTime));
    if (std::fabs(target - v) < 0.002f) v = target;
}
ImU32 Col(int r, int g, int b, float a = 1) { return IM_COL32(r, g, b, int(255 * a * g_alpha)); }
ImU32 Accent(float a = 1) { return Col(196, 112, 255, a); }
float Lerp(float a, float b, float t) { return a + (b - a) * t; }
float EaseOut(float t) { t = std::clamp(t, 0.f, 1.f); return 1 - std::pow(1 - t, 3.f); }
void Text(ImDrawList* d, ImFont* f, float size, float x, float y, ImU32 c, const char* s) {
    d->AddText(f, size, ImVec2(x, y), c, s);
}

void Glow(ImDrawList* d, ImVec2 p, const char* s, float size, float on) {
    if (on > 0.01f) {
        float pulse = 0.8f + 0.2f * std::sin(float(ImGui::GetTime()) * 3);
        for (int r = 1; r <= 3; ++r)
            for (int k = 0; k < 8; ++k)
                d->AddText(g_body, size, {p.x + r * std::cos(k * 0.785f), p.y + r * std::sin(k * 0.785f)}, Accent(0.07f * on * pulse), s);
    }
    d->AddText(g_body, size, p, Col(int(Lerp(135, 238, on)), int(Lerp(132, 190, on)), int(Lerp(145, 255, on))), s);
}

void Icon(ImDrawList* d, int i, ImVec2 c) {
    ImU32 k = Accent();
    auto line = [&](float a, float b, float x, float y) { d->AddLine({c.x + a, c.y + b}, {c.x + x, c.y + y}, k, 2); };
    if (i == 0) { line(-7, -7, 7, 7); line(7, -7, -7, 7); line(-7, 2, -2, 7); line(7, 2, 2, 7); }
    else if (i == 1) { d->AddCircle({c.x - 5, c.y + 3}, 4, k, 0, 2); d->AddCircle({c.x + 5, c.y + 3}, 4, k, 0, 2); line(-5, 3, 0, -5); line(0, -5, 5, 3); }
    else if (i == 2) { d->AddNgon(c, 8, k, 6, 2); line(0, 0, 0, 8); line(0, 0, -7, -4); line(0, 0, 7, -4); }
    else if (i == 3) { d->AddCircleFilled({c.x, c.y - 4}, 4, k); d->AddRectFilled({c.x - 7, c.y + 2}, {c.x + 7, c.y + 8}, k, 5); }
    else { d->AddCircle(c, 5, k, 0, 3); for (int n = 0; n < 8; ++n) { float a = n * 0.785f; line(6 * std::cos(a), 6 * std::sin(a), 9 * std::cos(a), 9 * std::sin(a)); } }
}

Setting* g_binding = nullptr; // the keybind waiting for a key press

const char* KeyName(int key) {
    static char name[32];
    if (key == VK_MBUTTON) return "Middle mouse";
    if (key == VK_XBUTTON1) return "Mouse 4";
    if (key == VK_XBUTTON2) return "Mouse 5";
    UINT scan = MapVirtualKeyA(key, MAPVK_VK_TO_VSC);
    LONG extended = (key >= VK_PRIOR && key <= VK_DELETE) ? 1 << 24 : 0; // arrows and friends
    return GetKeyNameTextA(LONG(scan << 16) | extended, name, sizeof name) ? name : "?";
}

// Draws one setting at (x, y) and returns the height it used.
float Draw(Setting& s, float x, float y, float w, float a) {
    ImDrawList* d = ImGui::GetWindowDrawList();
    ImGui::PushID(s.name);
    float used = 36;
    auto hit = [&](const char* id, float px, float py, float pw, float ph) {
        ImGui::SetCursorScreenPos({px, py});
        return ImGui::InvisibleButton(id, {pw, ph});
    };
    if (s.kind == Kind::Key) {
        if (hit("k", x, y, w, 22)) g_binding = &s;
        else if (g_binding == &s) {
            if (GetAsyncKeyState(VK_ESCAPE) & 0x8000) g_binding = nullptr;
            else for (int key = 4; key < 255; ++key) {
                // Skip the generic modifiers and the keys that close or unload the menu.
                if ((key >= VK_SHIFT && key <= VK_MENU) || key == VK_RSHIFT || key == VK_END) continue;
                if (GetAsyncKeyState(key) & 0x8000) { s.value = float(key); g_binding = nullptr; break; }
            }
        }
        bool waiting = g_binding == &s;
        const char* shown = waiting ? "Press a key..." : KeyName(int(s.value));
        Text(d, g_body, 14, x, y + 2, Col(160, 155, 172, a), s.name);
        Text(d, g_body, 14, x + w - g_body->CalcTextSizeA(14, FLT_MAX, 0, shown).x, y + 2,
             waiting ? Accent(a) : Col(255, 255, 255, a), shown);
        used = 26;
    } else if (s.kind == Kind::Bool) {
        if (hit("b", x, y, w, 20)) s.value = s.value > 0 ? 0.f : 1.f;
        Approach(s.anim, s.value);
        ImU32 c = Col(int(Lerp(230, 100, s.anim)), int(Lerp(80, 225, s.anim)), 110, a);
        d->AddRectFilled({x, y + 2}, {x + 16, y + 18}, Col(28, 26, 34, a), 4);
        // The cross folds into a tick.
        auto pt = [&](float ax, float ay, float bx, float by) { return ImVec2(x + Lerp(ax, bx, s.anim), y + 2 + Lerp(ay, by, s.anim)); };
        d->AddLine(pt(4, 4, 3, 8), pt(12, 12, 7, 12), c, 2);
        d->AddLine(pt(4, 12, 7, 12), pt(12, 4, 13, 4), c, 2);
        Text(d, g_body, 14, x + 24, y + 2, Col(215, 210, 225, a), s.name);
        used = 24;
    } else if (s.kind == Kind::Slider) {
        hit("s", x, y, w, 30);
        if (ImGui::IsItemActive())
            s.value = std::round(Lerp(s.min, s.max, std::clamp((ImGui::GetIO().MousePos.x - x) / w, 0.f, 1.f)) * 10) / 10;
        Approach(s.anim, (s.value - s.min) / (s.max - s.min), 20);
        char buf[16]; std::snprintf(buf, sizeof buf, "%g", s.value);
        Text(d, g_body, 14, x, y, Col(160, 155, 172, a), s.name);
        Text(d, g_body, 14, x + w - g_body->CalcTextSizeA(14, FLT_MAX, 0, buf).x, y, Col(255, 255, 255, a), buf);
        d->AddRectFilled({x, y + 21}, {x + w, y + 26}, Col(38, 34, 46, a), 3);
        d->AddRectFilled({x, y + 21}, {x + w * s.anim, y + 26}, Accent(a), 3);
        d->AddCircleFilled({x + w * s.anim, y + 23.5f}, ImGui::IsItemActive() ? 7.f : 5.f, Col(255, 255, 255, a));
    } else {
        Text(d, g_body, 14, x, y, Col(160, 155, 172, a), s.name);
        float px = x + 6, py = y + 22;
        for (int i = 0; i < int(s.options.size()); ++i) {
            float tw = g_body->CalcTextSizeA(14, FLT_MAX, 0, s.options[i]).x;
            if (px + tw > x + w - 6 && px > x + 6) { px = x + 6; py += 20; }
            ImGui::PushID(i);
            if (hit("o", px, py, tw, 18)) {
                if (s.kind == Kind::Mode) s.value = float(i);
                else s.mask ^= 1u << i;
            }
            bool on = s.kind == Kind::Mode ? int(s.value) == i : (s.mask >> i) & 1;
            Text(d, g_body, 14, px, py, on ? Accent(a) : Col(ImGui::IsItemHovered() ? 225 : 135, 132, 150, a), s.options[i]);
            ImGui::PopID();
            px += tw + 10;
        }
        used = py + 26 - y;
    }
    ImGui::PopID();
    return used;
}

void Row(Module& m, float w) {
    ImGui::PushID(m.name);
    ImDrawList* d = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    float h = 36 + m.height * EaseOut(m.openAnim);
    ImGui::InvisibleButton("row", {w, 36}, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    if (ImGui::IsItemClicked(0)) m.enabled = !m.enabled;
    if (ImGui::IsItemClicked(1) && !m.settings.empty()) m.expanded = !m.expanded;
    Approach(m.hoverAnim, ImGui::IsItemHovered() ? 1.f : 0.f);
    Approach(m.onAnim, m.enabled ? 1.f : 0.f, 10);
    Approach(m.openAnim, m.expanded ? 1.f : 0.f, 12);
    int bg = int(Lerp(14, 26, m.hoverAnim));
    d->AddRectFilled(p, {p.x + w, p.y + h}, Col(bg, bg - 2, bg + 5), 9);
    float tw = g_body->CalcTextSizeA(17, FLT_MAX, 0, m.name).x;
    Glow(d, {p.x + (w - tw) / 2, p.y + 9}, m.name, 17, m.onAnim);
    if (!m.settings.empty())
        d->AddCircleFilled({p.x + w - 12, p.y + 18}, 2.5f + m.hoverAnim,
            Col(int(Lerp(235, 100, m.openAnim)), int(Lerp(80, 230, m.openAnim)), 110));
    if (m.openAnim > 0.01f) {
        ImGui::PushClipRect({p.x, p.y + 36}, {p.x + w, p.y + h}, true);
        float y = p.y + 40;
        for (auto& s : m.settings) y += Draw(s, p.x + 10, y, w - 20, m.openAnim);
        m.height = y - p.y - 34;
        ImGui::PopClipRect();
    }
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy({w, h});
    ImGui::PopID();
}
} // namespace

void menu::LoadFonts() {
    ImGuiIO& io = ImGui::GetIO();
    g_body = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\segoeui.ttf", 19);
    g_title = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\seguisb.ttf", 28);
    if (!g_body) g_body = io.Fonts->AddFontDefault();
    if (!g_title) g_title = g_body;
}

bool menu::Draw(bool open) {
    if (open && g_open == 0) g_time = 0;
    Approach(g_open, open ? 1.f : 0.f, 12);
    if (g_open <= 0) return false;
    g_time += ImGui::GetIO().DeltaTime;
    ImVec2 screen = ImGui::GetIO().DisplaySize;
    g_alpha = EaseOut(g_open);
    ImGui::GetBackgroundDrawList()->AddRectFilled({0, 0}, screen, Col(0, 0, 0, 0.55f));
    const float gap = 10;
    float w = std::min(190.f, (screen.x - gap * 6) / 5);
    float left = (screen.x - w * 5 - gap * 4) / 2;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0, 6});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, {1, 1});
    for (int i = 0; i < 5; ++i) {
        Column& c = g_cols[i];
        Category& cat = g_categories[i];
        float in = EaseOut((g_time - i * 0.07f) / 0.45f);
        g_alpha = EaseOut(g_open) * in;
        Approach(c.height, std::min(c.content + 60, screen.y - 70), 16);
        ImVec2 pos{left + i * (w + gap) + c.drag.x, 30 - (1 - in) * 60 + c.drag.y};
        ImGui::PushID(i);
        char id[8]; std::snprintf(id, sizeof id, "##c%d", i);
        ImGui::SetNextWindowPos(pos);
        ImGui::SetNextWindowSize({w, std::max(screen.y - 40, 100.f)});
        ImGui::Begin(id, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoMove);
        ImDrawList* d = ImGui::GetWindowDrawList();
        ImVec2 end{pos.x + w, pos.y + std::max(c.height, 52.f)};
        d->AddRectFilled(pos, end, Col(0, 0, 0, 0.96f), 12);
        d->AddRect(pos, end, Accent(0.22f), 12);
        ImGui::InvisibleButton("head", {w, 44});
        if (ImGui::IsItemActive()) { c.drag.x += ImGui::GetIO().MouseDelta.x; c.drag.y += ImGui::GetIO().MouseDelta.y; }
        float tw = g_body->CalcTextSizeA(19, FLT_MAX, 0, cat.name).x;
        float x = pos.x + (w - tw - 26) / 2;
        Icon(d, i, {x + 8, pos.y + 22});
        Text(d, g_body, 19, x + 26, pos.y + 11, Col(235, 232, 242), cat.name);
        float half = w * 0.35f * in;
        d->AddRectFilledMultiColor({pos.x + w / 2 - half, pos.y + 42}, {pos.x + w / 2, pos.y + 43}, Accent(0), Accent(), Accent(), Accent(0));
        d->AddRectFilledMultiColor({pos.x + w / 2, pos.y + 42}, {pos.x + w / 2 + half, pos.y + 43}, Accent(), Accent(0), Accent(0), Accent());
        ImGui::SetCursorScreenPos({pos.x + 6, pos.y + 52});
        ImGui::BeginChild("list", {w - 12, std::max(screen.y - 100, 40.f)}, ImGuiChildFlags_None,
            ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar);
        float top = ImGui::GetCursorPosY();
        for (auto& m : cat.modules) Row(m, w - 12);
        if (cat.modules.empty()) {
            ImVec2 p = ImGui::GetCursorScreenPos();
            Text(ImGui::GetWindowDrawList(), g_body, 14, p.x + 8, p.y + 6, Col(95, 92, 108), "No modules yet");
            ImGui::Dummy({w - 12, 32});
        }
        c.content = ImGui::GetCursorPosY() - top;
        ImGui::EndChild();
        ImGui::End();
        ImGui::PopID();
    }
    ImGui::PopStyleVar(3);
    g_alpha = EaseOut(g_open);
    float nw = g_title->CalcTextSizeA(22, FLT_MAX, 0, "Controller").x;
    Text(ImGui::GetForegroundDrawList(), g_title, 22, (screen.x - nw) / 2, 2 - (1 - g_alpha) * 24, Col(225, 200, 255), "Controller");
    Text(ImGui::GetForegroundDrawList(), g_body, 14, 12, screen.y - 24, Col(130, 125, 145),
        "Left click: toggle   Right click: settings   Right Shift: close   End: unload");
    return true;
}
