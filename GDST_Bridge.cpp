// Legacy Geometry Dash Smart Template bridge v3 utilities (Windows x64).
// Retained for compatibility and standalone tests. The actual game integration
// and per-object state live in GDST_Editor_Prototype.cpp and native/Core.hpp.
// Legacy bridge callers still supply their own coordinates and stable IDs.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <vector>
#include <algorithm>
#include <limits>
#include <mutex>
#include <string>
#include <unordered_map>

namespace {
struct Rule { std::uint16_t mask; };
std::mutex g_mutex;
std::unordered_map<std::uint32_t, Rule> g_rules;
// Key is a stable per-object ID provided by the editor integration (not a pointer).
std::unordered_map<std::uint64_t, bool> g_neverexist;

int dest(int source, bool flipX, bool flipY, unsigned turns) {
    int x = source % 3, y = source / 3;
    if (flipX) x = 2 - x;
    if (flipY) y = 2 - y;
    for (unsigned i = 0; i < turns % 4; ++i) {
        const int nx = 2 - y;
        y = x;
        x = nx;
    }
    return y * 3 + x;
}
std::uint16_t transform(std::uint16_t mask, bool flipX, bool flipY, unsigned turns) {
    std::uint16_t out = 0;
    for (int i = 0; i < 9; ++i)
        if (mask & (1u << i)) out |= static_cast<std::uint16_t>(1u << dest(i, flipX, flipY, turns));
    return out;
}
// 3x3 neighborhood values: '0' empty; any other nonzero char occupied.
int evaluate(std::uint16_t forbidden, const char* actual9, int fx, int fy, unsigned turns) {
    if (!actual9) return -1;
    for (int i = 0; i < 9; ++i) if (!actual9[i]) return -1;
    forbidden = transform(forbidden, fx != 0, fy != 0, turns);
    for (int i = 0; i < 9; ++i)
        if ((forbidden & (1u << i)) && actual9[i] != '0') return 0;
    return 1;
}
}

extern "C" {
__declspec(dllexport) unsigned __cdecl GDST_BridgeVersion() { return 3; }

// Backward-compatible v1 API.
__declspec(dllexport) int __cdecl GDST_SetNeverPlaceRule(std::uint32_t id, std::uint16_t mask) {
    if (mask & ~0x01FFu) return 0;
    std::lock_guard<std::mutex> lock(g_mutex);
    g_rules[id] = {mask};
    return 1;
}
__declspec(dllexport) int __cdecl GDST_RemoveNeverPlaceRule(std::uint32_t id) {
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_rules.erase(id) ? 1 : 0;
}
__declspec(dllexport) void __cdecl GDST_ClearNeverPlaceRules() {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_rules.clear();
}
__declspec(dllexport) int __cdecl GDST_CanPlace(std::uint32_t id, const char* actual9,
                                                  int fx, int fy, unsigned turns) {
    if (!actual9) return -1;
    std::uint16_t mask = 0;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        auto it = g_rules.find(id);
        if (it != g_rules.end()) mask = it->second.mask;
    }
    return evaluate(mask, actual9, fx, fy, turns);
}

// New v2 API. Only call on objects whose Template Only flag is enabled.
// checkboxChecked: 1 = required (normal Template Only), 0 = neverexist.
// Stable IDs must survive save/load and be unique within the current level/template.
__declspec(dllexport) int __cdecl GDST_SetTemplateOnlyCheckbox(std::uint64_t objectId,
                                                                 int checkboxChecked) {
    if (!objectId || (checkboxChecked != 0 && checkboxChecked != 1)) return 0;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (checkboxChecked) g_neverexist.erase(objectId);
    else g_neverexist[objectId] = true;
    return 1;
}
// 1 = checked/required, 0 = unchecked/neverexist. Unseen objects default to checked.
__declspec(dllexport) int __cdecl GDST_GetTemplateOnlyCheckbox(std::uint64_t objectId) {
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_neverexist.count(objectId) ? 0 : 1;
}
__declspec(dllexport) void __cdecl GDST_ForgetTemplateObject(std::uint64_t objectId) {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_neverexist.erase(objectId);
}
__declspec(dllexport) void __cdecl GDST_ClearTemplateObjects() {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_neverexist.clear();
}
// Produces the 9-bit mask of neverexist markers from stable object IDs.
// Cell value 0 means no marker. Each object ID corresponds to a Template Only block.
__declspec(dllexport) std::uint16_t __cdecl GDST_MakeNeverExistMask(const std::uint64_t* ids9) {
    if (!ids9) return 0;
    std::lock_guard<std::mutex> lock(g_mutex);
    std::uint16_t mask = 0;
    for (int i = 0; i < 9; ++i)
        if (ids9[i] && g_neverexist.count(ids9[i])) mask |= static_cast<std::uint16_t>(1u << i);
    return mask;
}
// Direct evaluation without registering a rule ID.
__declspec(dllexport) int __cdecl GDST_CanPlaceMask(std::uint16_t mask, const char* actual9,
                                                      int fx, int fy, unsigned turns) {
    if (mask & ~0x01FFu) return -1;
    return evaluate(mask, actual9, fx, fy, turns);
}

// Atomic editor integration: validate both required-occupied and forbidden-empty
// cells. Each bit is a row-major cell in a 3x3 grid. These masks may not overlap.
// actual9 MUST point to at least 9 readable bytes; '0' means empty, '1' occupied.
// This API does not assume a Geometry Dash object layout.
__declspec(dllexport) int __cdecl GDST_MatchTemplate3x3(
    std::uint16_t requiredMask, std::uint16_t neverexistMask,
    const char* actual9, int flipX, int flipY, unsigned turns) {
    if (!actual9 || ((requiredMask | neverexistMask) & ~0x01FFu) ||
        (requiredMask & neverexistMask)) return -1;
    const auto req = transform(requiredMask, flipX != 0, flipY != 0, turns);
    const auto forbid = transform(neverexistMask, flipX != 0, flipY != 0, turns);
    for (int i = 0; i < 9; ++i) {
        if (actual9[i] != '0' && actual9[i] != '1') return -1;
        const bool occupied = actual9[i] == '1';
        if ((req & (1u << i)) && !occupied) return 0;
        if ((forbid & (1u << i)) && occupied) return 0;
    }
    return 1;
}

// Determine masks from per-cell stable IDs and the editor's normal required flags.
// requiredFlags9: nine bytes, nonzero means the cell is Template Only.
// A Template Only cell whose checkbox is unchecked becomes neverexist instead.
// Output masks are guaranteed disjoint; returns 0 on bad input.
__declspec(dllexport) int __cdecl GDST_MakeTemplateMasks(
    const std::uint64_t* ids9, const unsigned char* requiredFlags9,
    std::uint16_t* requiredOut, std::uint16_t* neverexistOut) {
    if (!ids9 || !requiredFlags9 || !requiredOut || !neverexistOut) return 0;
    std::uint16_t required = 0, neverexist = 0;
    std::lock_guard<std::mutex> lock(g_mutex);
    for (int i = 0; i < 9; ++i) {
        if (!requiredFlags9[i]) continue;
        if (ids9[i] && g_neverexist.count(ids9[i])) neverexist |= std::uint16_t(1u << i);
        else required |= std::uint16_t(1u << i);
    }
    *requiredOut = required;
    *neverexistOut = neverexist;
    return 1;
}

// Binary serialization for embedding in a future GD editor hook. Caller owns buffer.
// Little-endian format: 8-byte magic "GDSTNEX3", u32 count, sorted u64 IDs.
// Size query: call with buffer=nullptr, capacity=0. Returns required bytes, or 0
// for impossible sizes. Never writes a partial snapshot.
__declspec(dllexport) unsigned __cdecl GDST_ExportState(void* buffer, unsigned capacity) {
    std::vector<std::uint64_t> ids;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        ids.reserve(g_neverexist.size());
        for (const auto& kv : g_neverexist) ids.push_back(kv.first);
    }
    if (ids.size() > ((std::numeric_limits<unsigned>::max)() - 12u) / 8u) return 0;
    std::sort(ids.begin(), ids.end());
    const unsigned needed = 12u + static_cast<unsigned>(ids.size()) * 8u;
    if (!buffer || capacity < needed) return needed;
    auto* dst = static_cast<unsigned char*>(buffer);
    std::memcpy(dst, "GDSTNEX3", 8);
    const auto count = static_cast<std::uint32_t>(ids.size());
    for (int b = 0; b < 4; ++b) dst[8 + b] = static_cast<unsigned char>(count >> (8*b));
    for (std::size_t i = 0; i < ids.size(); ++i)
        for (int b = 0; b < 8; ++b)
            dst[12 + 8*i + b] = static_cast<unsigned char>(ids[i] >> (8*b));
    return needed;
}
__declspec(dllexport) int __cdecl GDST_ImportState(const void* buffer, unsigned size) {
    if (!buffer || size < 12) return 0;
    const auto* src = static_cast<const unsigned char*>(buffer);
    if (std::memcmp(src, "GDSTNEX3", 8) != 0) return 0;
    std::uint32_t count = 0;
    for (int b = 0; b < 4; ++b) count |= std::uint32_t(src[8+b]) << (8*b);
    if (count > ((std::numeric_limits<unsigned>::max)() - 12u) / 8u ||
        size != 12u + count * 8u) return 0;
    std::unordered_map<std::uint64_t, bool> next;
    for (std::uint32_t i = 0; i < count; ++i) {
        std::uint64_t id = 0;
        for (int b = 0; b < 8; ++b) id |= std::uint64_t(src[12 + 8*i + b]) << (8*b);
        if (!id || !next.emplace(id, true).second) return 0;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    g_neverexist.swap(next);
    return 1;
}

// Texture selection is an integration hint, not a Cocos2d texture loader.
// Caller supplies a writable buffer; returns required bytes INCLUDING terminator,
// or 0 for invalid scale. 1=normal, 2=HD, 4=UHD.
__declspec(dllexport) unsigned __cdecl GDST_GetTextureFilename(unsigned scale,
                                                                 char* buffer, unsigned capacity) {
    const char* name = nullptr;
    switch (scale) {
        case 1: name = "resources/NeverExist.png"; break;
        case 2: name = "resources/NeverExist-hd.png"; break;
        case 4: name = "resources/NeverExist-uhd.png"; break;
        default: return 0;
    }
    const unsigned needed = static_cast<unsigned>(std::strlen(name) + 1);
    if (buffer && capacity >= needed) std::memcpy(buffer, name, needed);
    return needed;
}

// Optional sidecar persistence for testing. This is NOT native GD level serialization.
// The integration must supply a per-level path and stable object IDs.
__declspec(dllexport) int __cdecl GDST_SaveTemplateState(const char* path) {
    if (!path || !*path) return 0;
    std::lock_guard<std::mutex> lock(g_mutex);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return 0;
    out << "GDST_NEVEREXIST_V2\n";
    for (const auto& entry : g_neverexist) out << entry.first << '\n';
    out.flush();
    return out.good() ? 1 : 0;
}
__declspec(dllexport) int __cdecl GDST_LoadTemplateState(const char* path) {
    if (!path || !*path) return 0;
    std::ifstream in(path, std::ios::binary);
    if (!in) return 0;
    std::string header;
    if (!std::getline(in, header) || header != "GDST_NEVEREXIST_V2") return 0;
    std::unordered_map<std::uint64_t, bool> loaded;
    std::string line;
    try {
        while (std::getline(in, line)) {
            if (line.empty()) continue;
            std::size_t pos = 0;
            auto id = std::stoull(line, &pos);
            if (pos != line.size() || id == 0) return 0;
            loaded[id] = true;
        }
    } catch (...) { return 0; }
    if (in.bad()) return 0;
    std::lock_guard<std::mutex> lock(g_mutex);
    g_neverexist.swap(loaded);
    return 1;
}
}

#ifdef GDST_SELFTEST
#include <cassert>
#include <iostream>
int main() {
    assert(GDST_BridgeVersion() == 3);
    assert(GDST_SetNeverPlaceRule(42, 1u << 1));
    assert(GDST_CanPlace(42, "010000000", 0, 0, 0) == 0);
    assert(GDST_CanPlace(42, "000001000", 0, 0, 1) == 0);
    assert(GDST_CanPlace(42, "010000000", 0, 0, 1) == 1);
    assert(GDST_CanPlace(42, "000000010", 0, 1, 0) == 0);
    assert(GDST_CanPlace(42, "000000000", 0, 0, 0) == 1);
    assert(GDST_CanPlace(42, nullptr, 0, 0, 0) == -1);
    assert(GDST_SetNeverPlaceRule(1, 0x200) == 0);
    assert(GDST_RemoveNeverPlaceRule(42));
    assert(GDST_CanPlace(42, "010000000", 0, 0, 0) == 1);
    assert(GDST_GetTemplateOnlyCheckbox(123) == 1);
    assert(GDST_SetTemplateOnlyCheckbox(123, 0));
    assert(GDST_GetTemplateOnlyCheckbox(123) == 0);
    const std::uint64_t ids[9] = {0, 123, 0, 0, 0, 0, 0, 0, 0};
    assert(GDST_MakeNeverExistMask(ids) == (1u << 1));
    assert(GDST_CanPlaceMask(GDST_MakeNeverExistMask(ids), "010000000", 0, 0, 0) == 0);
    char name[64]{};
    assert(GDST_GetTextureFilename(4, name, sizeof(name)) == sizeof("resources/NeverExist-uhd.png"));
    assert(std::strcmp(name, "resources/NeverExist-uhd.png") == 0);
    assert(GDST_GetTextureFilename(3, name, sizeof(name)) == 0);
    assert(GDST_SaveTemplateState("GDST_test_state.txt"));
    GDST_ClearTemplateObjects();
    assert(GDST_GetTemplateOnlyCheckbox(123) == 1);
    assert(GDST_LoadTemplateState("GDST_test_state.txt"));
    assert(GDST_GetTemplateOnlyCheckbox(123) == 0);
    const unsigned char flags[9] = {0,1,0,0,1,0,0,0,0};
    std::uint16_t req = 0, forbid = 0;
    assert(GDST_MakeTemplateMasks(ids, flags, &req, &forbid));
    assert(req == (1u << 4) && forbid == (1u << 1));
    assert(GDST_MatchTemplate3x3(req, forbid, "000010000", 0, 0, 0) == 1);
    assert(GDST_MatchTemplate3x3(req, forbid, "010010000", 0, 0, 0) == 0);
    assert(GDST_MatchTemplate3x3(req, forbid, "000000000", 0, 0, 0) == 0);
    assert(GDST_MatchTemplate3x3(req, forbid, "000010000", 0, 0, 1) == 1);
    assert(GDST_MatchTemplate3x3(req, forbid, "000010000", 0, 0, 2) == 1);
    assert(GDST_MatchTemplate3x3(1, 1, "000000000", 0, 0, 0) == -1);
    const auto bytes = GDST_ExportState(nullptr, 0);
    assert(bytes == 20);
    std::vector<unsigned char> snapshot(bytes);
    assert(GDST_ExportState(snapshot.data(), bytes) == bytes);
    GDST_ClearTemplateObjects();
    assert(GDST_ImportState(snapshot.data(), bytes));
    assert(GDST_GetTemplateOnlyCheckbox(123) == 0);
    assert(!GDST_ImportState(snapshot.data(), bytes - 1));
    GDST_ForgetTemplateObject(123);
    assert(GDST_GetTemplateOnlyCheckbox(123) == 1);
    std::remove("GDST_test_state.txt");
    std::cout << "GDST bridge v3 self-tests passed\n";
}
#elif !defined(NE_GEODE)
extern "C" void GDST_StartNativeTextTest();
BOOL WINAPI DllMain(HINSTANCE, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        // Keep CRT/thread-local thread notifications enabled (/MT).
        GDST_StartNativeTextTest();
    }
    return TRUE;
}
#endif
