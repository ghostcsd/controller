// Loads the embedded controller DLL into the running Minecraft window's process.
#include <windows.h>
#include <cstdio>
#include <cwchar>

static BOOL CALLBACK Find(HWND h, LPARAM out) {
    wchar_t cls[32]{}, title[64]{};
    GetClassNameW(h, cls, 32); GetWindowTextW(h, title, 64);
    if (wcscmp(cls, L"GLFW30") || wcsncmp(title, L"Minecraft", 9)) return TRUE;
    GetWindowThreadProcessId(h, (DWORD*)out);
    return FALSE;
}

static int Run() {
    DWORD pid = 0;
    EnumWindows(Find, (LPARAM)&pid);
    if (!pid) { puts("Start Minecraft first."); return 1; }
    // Unpack the embedded DLL to the temp folder.
    HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(1), MAKEINTRESOURCEW(10)); // 10 = RCDATA
    if (!res) { puts("Embedded DLL missing."); return 1; }
    void* data = LockResource(LoadResource(nullptr, res));
    DWORD bytes = SizeofResource(nullptr, res), written = 0;
    wchar_t temp[MAX_PATH], path[MAX_PATH];
    GetTempPathW(MAX_PATH, temp);
    swprintf_s(path, L"%scontroller-%lu.dll", temp, pid);
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) { puts("Could not write the DLL. Is Controller already loaded?"); return 1; }
    BOOL ok = WriteFile(f, data, bytes, &written, nullptr);
    CloseHandle(f);
    if (!ok || written != bytes) { puts("Could not write the DLL."); return 1; }
    HANDLE p = OpenProcess(PROCESS_ALL_ACCESS, FALSE, pid);
    if (!p) { puts("Could not open the process."); return 1; }
    SIZE_T size = (wcslen(path) + 1) * sizeof(wchar_t);
    void* mem = VirtualAllocEx(p, nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!mem || !WriteProcessMemory(p, mem, path, size, nullptr)) { puts("Write failed."); return 1; }
    auto load = (LPTHREAD_START_ROUTINE)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW");
    HANDLE t = CreateRemoteThread(p, nullptr, 0, load, mem, 0, nullptr);
    if (!t) { puts("Injection failed."); return 1; }
    WaitForSingleObject(t, INFINITE);
    VirtualFreeEx(p, mem, 0, MEM_RELEASE);
    CloseHandle(t); CloseHandle(p);
    puts("Loaded. Press Right Shift in game.");
    return 0;
}

int wmain() {
    int code = Run();
    Sleep(2500);
    return code;
}
