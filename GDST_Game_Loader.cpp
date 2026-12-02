#define NOMINMAX
#include <windows.h>
#include <tlhelp32.h>
#include <shellapi.h>
#include <string>
#include <iostream>
#include <vector>
#include <cwchar>

static std::wstring errorText(DWORD code) {
    wchar_t* p = nullptr;
    DWORD n = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr, code, 0, reinterpret_cast<LPWSTR>(&p), 0, nullptr);
    std::wstring s = n && p ? std::wstring(p, n) : L"Unknown Windows error";
    if (p) LocalFree(p);
    return s;
}
static std::wstring exeFolder() {
    std::vector<wchar_t> path(32768);
    DWORD n = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (!n || n >= path.size()) return L"";
    std::wstring s(path.data(), n);
    auto pos = s.find_last_of(L"\\/");
    return pos == std::wstring::npos ? L"" : s.substr(0, pos + 1);
}
static DWORD findGD() {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    PROCESSENTRY32W e{}; e.dwSize = sizeof(e);
    DWORD pid = 0;
    if (Process32FirstW(snap, &e)) {
        do {
            if (_wcsicmp(e.szExeFile, L"GeometryDash.exe") == 0) { pid = e.th32ProcessID; break; }
        } while (Process32NextW(snap, &e));
    }
    CloseHandle(snap);
    return pid;
}
static uintptr_t moduleBase(DWORD pid, const wchar_t* name) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    MODULEENTRY32W e{}; e.dwSize = sizeof(e);
    uintptr_t base = 0;
    if (Module32FirstW(snap, &e)) {
        do {
            if (_wcsicmp(e.szModule, name) == 0) { base = reinterpret_cast<uintptr_t>(e.modBaseAddr); break; }
        } while (Module32NextW(snap, &e));
    }
    CloseHandle(snap);
    return base;
}
int wmain() {
    std::wcout << L"GDST Geometry Dash DLL Loader (x64)\n==================================\n";
    std::wstring dll = exeFolder() + L"GDSmartTemplate.dll";
    DWORD attrs = GetFileAttributesW(dll.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_DIRECTORY)) {
        std::wcerr << L"[FAIL] DLL not found beside this EXE: " << dll << L"\n"; return 1;
    }
    DWORD pid = findGD();
    if (!pid) {
        std::wcout << L"Launching Geometry Dash through Steam...\n";
        HINSTANCE result = ShellExecuteW(nullptr, L"open", L"steam://rungameid/322170", nullptr, nullptr, SW_SHOWNORMAL);
        if (reinterpret_cast<INT_PTR>(result) <= 32) {
            std::wcerr << L"[FAIL] Could not open Steam launch URL.\n"; return 1;
        }
        for (int i = 0; i < 120 && !pid; ++i) { Sleep(1000); pid = findGD(); }
    }
    if (!pid) { std::wcerr << L"[FAIL] GeometryDash.exe did not appear within 120 seconds.\n"; return 1; }
    std::wcout << L"Found GeometryDash.exe, PID " << pid << L"\n";
    if (moduleBase(pid, L"GDSmartTemplate.dll")) {
        std::wcout << L"[PASS] GDSmartTemplate.dll is already loaded in the game.\n"; return 0;
    }
    HANDLE proc = OpenProcess(PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION | PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ, FALSE, pid);
    if (!proc) { std::wcerr << L"[FAIL] OpenProcess: " << errorText(GetLastError()) << L"\n"; return 1; }
    HMODULE localKernel = GetModuleHandleW(L"kernel32.dll");
    FARPROC localLoad = localKernel ? GetProcAddress(localKernel, "LoadLibraryW") : nullptr;
    uintptr_t remoteKernel = moduleBase(pid, L"kernel32.dll");
    if (!localKernel || !localLoad || !remoteKernel) {
        std::wcerr << L"[FAIL] Cannot resolve kernel32 LoadLibraryW in target process.\n"; CloseHandle(proc); return 1;
    }
    // kernel32.dll export may be forwarded to kernelbase.dll; resolve the actual owner.
    HMODULE owner = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(localLoad), &owner)) {
        std::wcerr << L"[FAIL] Cannot resolve LoadLibraryW owner module.\n"; CloseHandle(proc); return 1;
    }
    wchar_t ownerPath[MAX_PATH]{};
    GetModuleFileNameW(owner, ownerPath, MAX_PATH);
    std::wstring ownerName(ownerPath);
    ownerName = ownerName.substr(ownerName.find_last_of(L"\\/") + 1);
    uintptr_t remoteOwner = moduleBase(pid, ownerName.c_str());
    if (!remoteOwner) {
        std::wcerr << L"[FAIL] Game has not loaded " << ownerName << L".\n"; CloseHandle(proc); return 1;
    }
    uintptr_t targetLoad = remoteOwner + (reinterpret_cast<uintptr_t>(localLoad) - reinterpret_cast<uintptr_t>(owner));
    SIZE_T bytes = (dll.size() + 1) * sizeof(wchar_t);
    void* remotePath = VirtualAllocEx(proc, nullptr, bytes, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!remotePath) { std::wcerr << L"[FAIL] VirtualAllocEx: " << errorText(GetLastError()) << L"\n"; CloseHandle(proc); return 1; }
    SIZE_T written = 0;
    if (!WriteProcessMemory(proc, remotePath, dll.c_str(), bytes, &written) || written != bytes) {
        std::wcerr << L"[FAIL] WriteProcessMemory: " << errorText(GetLastError()) << L"\n";
        VirtualFreeEx(proc, remotePath, 0, MEM_RELEASE); CloseHandle(proc); return 1;
    }
    HANDLE thread = CreateRemoteThread(proc, nullptr, 0, reinterpret_cast<LPTHREAD_START_ROUTINE>(targetLoad), remotePath, 0, nullptr);
    if (!thread) {
        std::wcerr << L"[FAIL] CreateRemoteThread: " << errorText(GetLastError()) << L"\n";
        VirtualFreeEx(proc, remotePath, 0, MEM_RELEASE); CloseHandle(proc); return 1;
    }
    std::wcout << L"DLL load requested. Waiting for game initialization...\n";
    DWORD wait = WaitForSingleObject(thread, 30000);
    if (wait == WAIT_OBJECT_0) {
        VirtualFreeEx(proc, remotePath, 0, MEM_RELEASE);
    } else {
        std::wcerr << L"[WARN] Load thread did not finish in 30 seconds; leaving remote path allocated for safety.\n";
    }
    CloseHandle(thread);
    Sleep(1000);
    bool loaded = moduleBase(pid, L"GDSmartTemplate.dll") != 0;
    if (loaded) std::wcout << L"[PASS] GDSmartTemplate.dll loaded INSIDE Geometry Dash.\n";
    else std::wcerr << L"[FAIL] DLL was not found in the game's loaded modules.\n";
    std::wcout << L"DLL loading is not a hook-health check. See GDST_Runtime.log for [READY] and the build ID.\n";
    CloseHandle(proc);
    return loaded ? 0 : 1;
}
