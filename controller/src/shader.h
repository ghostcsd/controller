#pragma once
#include <imgui.h>
namespace shader {
    struct Camera { float yaw, pitch, fov; bool inWorld; };
    inline Camera camera{};
    void Apply(const ImDrawList*, const ImDrawCmd*); // ImGui draw callback
}
