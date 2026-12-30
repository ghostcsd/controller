#pragma once
namespace menu {
    void LoadFonts();
    // open = target state. Returns true while anything is still visible.
    bool Draw(bool open);
}
