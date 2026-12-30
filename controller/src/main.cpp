#include <windows.h>
#include <GL/gl.h>
#include <MinHook.h>
#include <imgui.h>
#include <imgui_impl_win32.h>
#include <imgui_impl_opengl3.h>
#include <atomic>
#include "menu.h"
#include "game.h"
#include "shader.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

namespace {
using SwapFn = BOOL(WINAPI*)(HDC);
SwapFn g_swap = nullptr;
HMODULE g_self; HWND g_hwnd; WNDPROC g_wndProc; HANDLE g_done;
std::atomic<int> g_inHook{0};
bool g_init = false, g_menu = false, g_wasMenu = false, g_eject = false, g_dead = false;
int g_prevCursor = 0;

LRESULT CALLBACK WndProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    if (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN) {
        bool first = !(l & (1 << 30));
        if (w == VK_SHIFT && ((l >> 16) & 0xFF) == 0x36) { if (first) g_menu = !g_menu; return 0; }
        if (w == VK_END && first) { g_eject = true; g_menu = false; return 0; }
    }
    if (g_menu) {
        ImGui_ImplWin32_WndProcHandler(h, msg, w, l);
        switch (msg) { // Key and button releases still reach the game, so nothing sticks.
        case WM_INPUT: return DefWindowProcW(h, msg, w, l);
        case WM_KEYDOWN: case WM_SYSKEYDOWN: case WM_CHAR: case WM_MOUSEMOVE: case WM_MOUSEWHEEL:
        case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_MBUTTONDOWN: case WM_XBUTTONDOWN:
        case WM_LBUTTONDBLCLK: case WM_RBUTTONDBLCLK: return 0;
        }
    }
    return CallWindowProcW(g_wndProc, h, msg, w, l);
}

// Minecraft locks the cursor through GLFW, so release and restore it through GLFW too.
void SyncCursor() {
    if (g_menu == g_wasMenu) return;
    g_wasMenu = g_menu;
    HMODULE glfw = GetModuleHandleW(L"glfw.dll");
    if (!glfw) return;
    auto current = (void*(*)())GetProcAddress(glfw, "glfwGetCurrentContext");
    auto get = (int(*)(void*, int))GetProcAddress(glfw, "glfwGetInputMode");
    auto set = (void(*)(void*, int, int))GetProcAddress(glfw, "glfwSetInputMode");
    void* win = current();
    constexpr int CURSOR = 0x33001, NORMAL = 0x34001;
    if (g_menu) { g_prevCursor = get(win, CURSOR); set(win, CURSOR, NORMAL); }
    else set(win, CURSOR, g_prevCursor);
}

void Render(HDC dc) {
    if (!g_init) {
        g_hwnd = WindowFromDC(dc);
        if (!g_hwnd) return;
        ImGui::CreateContext();
        ImGui::GetIO().IniFilename = nullptr;
        ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
        menu::LoadFonts();
        ImGui_ImplWin32_InitForOpenGL(g_hwnd);
        ImGui_ImplOpenGL3_Init("#version 150");
        g_wndProc = (WNDPROC)SetWindowLongPtrW(g_hwnd, GWLP_WNDPROC, (LONG_PTR)WndProc);
        g_init = true;
    }
    SyncCursor();
    // Blaze3D can leave state bound that corrupts ImGui's font upload or target.
    using Bind = void(APIENTRY*)(GLenum, GLuint);
    static auto bindBuffer = (Bind)wglGetProcAddress("glBindBuffer");
    static auto bindFbo = (Bind)wglGetProcAddress("glBindFramebuffer");
    bindFbo(0x8D40, 0);
    bindBuffer(0x88EC, 0);
    glPixelStorei(0x0CF3, 0); glPixelStorei(0x0CF4, 0);

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    // Queued first, so ESP, lyrics and the menu are drawn on top of the filtered picture.
    ImGui::GetBackgroundDrawList()->AddCallback(shader::Apply, nullptr);
    ImGui::GetBackgroundDrawList()->AddCallback(ImDrawCallback_ResetRenderState, nullptr);
    ImGui::GetIO().MouseDrawCursor = g_menu;
    game::Frame();
    menu::Draw(g_menu);
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

    if (g_eject) {
        game::Shutdown();
        SetWindowLongPtrW(g_hwnd, GWLP_WNDPROC, (LONG_PTR)g_wndProc);
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
        g_dead = true;
        SetEvent(g_done);
    }
}

BOOL WINAPI HookSwap(HDC dc) {
    ++g_inHook;
    if (!g_dead) Render(dc);
    BOOL r = g_swap(dc);
    --g_inHook;
    return r;
}

DWORD WINAPI Start(LPVOID) {
    g_done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    void* target = (void*)GetProcAddress(GetModuleHandleW(L"opengl32.dll"), "wglSwapBuffers");
    if (MH_Initialize() == MH_OK && MH_CreateHook(target, (void*)HookSwap, (void**)&g_swap) == MH_OK
        && MH_EnableHook(target) == MH_OK) {
        WaitForSingleObject(g_done, INFINITE);
        MH_DisableHook(target);
        do Sleep(100); while (g_inHook > 0);
    }
    MH_Uninitialize();
    CloseHandle(g_done);
    FreeLibraryAndExitThread(g_self, 0);
}
} // namespace

BOOL WINAPI DllMain(HMODULE mod, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = mod;
        DisableThreadLibraryCalls(mod);
        if (HANDLE t = CreateThread(nullptr, 0, Start, nullptr, 0, nullptr)) CloseHandle(t);
    }
    return TRUE;
}
