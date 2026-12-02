#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include "Core.hpp"

namespace neverexist::native {
inline std::uintptr_t gameBase = 0;
inline constexpr std::uint32_t kImageSize = 0xc9d000;
inline constexpr std::uint32_t kTimestamp = 0x6ad2d987;
inline constexpr std::uint32_t kSmartVtable = 0x81f3f0;
inline constexpr std::uint32_t kPopupVtable = 0x804428;
inline constexpr std::size_t kIdOffset = 0x40c;
inline constexpr std::size_t kReferenceOffset = 0x550;
inline constexpr std::size_t kFrameNameOffset = 0x578;
// Secondary interface subobjects. Verified in SmartGameObject construction
// (FUN_140288930), and native CCSprite::setColor callers (14004a570).
// An IAT entry for an inherited virtual method is NOT a complete-object thunk.
inline constexpr std::size_t kRGBAOffset = 0x140;
inline constexpr std::size_t kTextureProtocolOffset = 0x158;
inline constexpr std::size_t kSingleOffset = 0x2b0;
inline constexpr std::size_t kSelectionOffset = 0x2b8;
inline constexpr std::size_t kPopupReferenceOffset = 0x2a0;

struct Point { float x, y; };
struct Size { float width, height; };
struct Color { unsigned char r, g, b; };
// Release-mode MSVC basic_string<char> layout observed in the supplied binary.
// NEVER pass std::string from this DLL across the game's ABI boundary.
struct GameString {
    union { char small[16]; char* heap; } storage{};
    std::uint64_t size = 0;
    std::uint64_t capacity = 15;
};
static_assert(sizeof(GameString) == 32);
static_assert(offsetof(GameString, size) == 16);
static_assert(offsetof(GameString, capacity) == 24);
static_assert(sizeof(Point) == 8 && sizeof(Size) == 8 && sizeof(Rect) == 16);
static_assert(std::is_trivially_copyable_v<GameString>);

// SEH exists only in this POD-only helper, avoiding MSVC C2712 under /EHsc.
inline bool safeCopy(void* destination, const void* source, std::size_t count) noexcept {
    if (!destination || !source) return false;
#if defined(_MSC_VER) && !defined(NE_HOST_SYNTAX)
    __try { std::memcpy(destination, source, count); return true; }
    __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
#else
    std::memcpy(destination, source, count); return true;
#endif
}
template<class T>
inline bool read(const void* address, T& result) noexcept {
    static_assert(std::is_trivially_copyable_v<T>);
    return safeCopy(&result, address, sizeof(T));
}
inline const void* at(const void* object, std::size_t offset) noexcept {
    return reinterpret_cast<const void*>(reinterpret_cast<std::uintptr_t>(object) + offset);
}
inline void* at(void* object, std::size_t offset) noexcept {
    return reinterpret_cast<void*>(reinterpret_cast<std::uintptr_t>(object) + offset);
}
template<class T>
inline T field(const void* object, std::size_t offset, T fallback = {}) noexcept {
    T result{};
    return object && read(at(object, offset), result) ? result : fallback;
}
inline bool executable(const void* address) noexcept {
    MEMORY_BASIC_INFORMATION region{};
    if (!address || VirtualQuery(address, &region, sizeof(region)) != sizeof(region) ||
        region.State != MEM_COMMIT || (region.Protect & (PAGE_GUARD | PAGE_NOACCESS))) return false;
    const auto protection = region.Protect & 0xffu;
    return protection == PAGE_EXECUTE || protection == PAGE_EXECUTE_READ ||
           protection == PAGE_EXECUTE_READWRITE || protection == PAGE_EXECUTE_WRITECOPY;
}
template<class Function>
inline Function function(std::uint32_t rva) noexcept {
    return reinterpret_cast<Function>(gameBase + rva);
}
template<class Function>
inline Function imported(std::uint32_t rva) noexcept {
    std::uintptr_t address = 0;
    if (!read(reinterpret_cast<void*>(gameBase + rva), address) ||
        !executable(reinterpret_cast<void*>(address))) return nullptr;
    return reinterpret_cast<Function>(address);
}
template<class Function>
inline Function virtualFunction(void* object, unsigned byteOffset) noexcept {
    const auto table = field<std::uintptr_t>(object, 0);
    std::uintptr_t address = 0;
    if (!table || !read(reinterpret_cast<void*>(table + byteOffset), address) ||
        !executable(reinterpret_cast<void*>(address))) return nullptr;
    return reinterpret_cast<Function>(address);
}
inline bool isSmartObject(void* object) noexcept {
    if (field<std::uintptr_t>(object, 0) != gameBase + kSmartVtable) return false;
    const int id = field<int>(object, kIdOffset);
    return id >= 0xb4f && id <= 0xb51;
}
inline bool isPopup(void* popup) noexcept {
    return field<std::uintptr_t>(popup, 0) == gameBase + kPopupVtable;
}
inline bool referenceOnly(void* object) noexcept {
    return isSmartObject(object) && field<unsigned char>(object, kReferenceOffset) != 0;
}
inline std::optional<std::string> stringValue(const GameString* source,
                                             std::size_t limit = 16u * 1024u * 1024u) {
    GameString value;
    if (!read(source, value) || value.size > limit || value.size > value.capacity ||
        (value.capacity < 16 && value.size > 15)) return std::nullopt;
    std::string text(static_cast<std::size_t>(value.size), '\0');
    if (text.empty()) return text;
    if (value.capacity < 16) std::memcpy(text.data(), value.storage.small, text.size());
    else if (!safeCopy(text.data(), value.storage.heap, text.size())) return std::nullopt;
    return text;
}

// Matching/indexing input is always nine bytes. Read it without allocating a
// std::string before entering a hook's exception boundary.
inline std::optional<std::array<char, 9>> patternBytes(const GameString* source) noexcept {
    GameString value{};
    if (!read(source, value) || value.size != 9 || value.capacity < value.size)
        return std::nullopt;
    std::array<char, 9> result{};
    const void* bytes = value.capacity < 16 ? static_cast<const void*>(value.storage.small)
                                           : static_cast<const void*>(value.storage.heap);
    if (!safeCopy(result.data(), bytes, result.size())) return std::nullopt;
    return result;
}

using StringConstruct = void (__fastcall*)(GameString*, const char*, std::uint64_t);
using StringAssign = GameString* (__fastcall*)(GameString*, const char*, std::uint64_t);
using StringDestroy = void (__fastcall*)(GameString*);
using Simplify = GameString* (__fastcall*)(GameString*, GameString*);
using Shared = void* (__cdecl*)();
using FrameByName = void* (__fastcall*)(void*, const char*);
using GetObject = void* (__fastcall*)(void*);
using SetObject = void (__fastcall*)(void*, void*);
using CreateTextureSprite = void* (__cdecl*)(void*, const Rect*);
using CreateFullTextureSprite = void* (__cdecl*)(void*);
using GetRect = const Rect* (__fastcall*)(void*);
using GetSize = const Size* (__fastcall*)(const void*);
using GetScale = float (__fastcall*)(void*);
using Count = unsigned (__fastcall*)(const void*);
using Index = void* (__fastcall*)(void*, unsigned);
using ArrayAdd = void (__fastcall*)(void*, void*);
using Lifetime = void (__fastcall*)(void*);
using Visible = void (__fastcall*)(void*, bool);
using GetColor = const Color* (__fastcall*)(void*);
using SetColor = void (__fastcall*)(void*, const Color*);
using GetOpacity = unsigned char (__fastcall*)(void*);
using SetOpacity = void (__fastcall*)(void*, unsigned char);
using LookupDictionary = void* (__fastcall*)(void*, const GameString*);
using GetCString = const char* (__fastcall*)(const void*);
using Toggle = void (__fastcall*)(void*, bool);
using LabelCreate = void* (__cdecl*)(const char*, const char*);
using SetPoint = void (__fastcall*)(void*, const Point*);
using SetScale = void (__fastcall*)(void*, float);
using AddChildZ = void (__fastcall*)(void*, void*, int);
using Weighted = void* (__fastcall*)(void*, GameString*);

struct Api {
    StringConstruct construct = nullptr;
    StringAssign assign = nullptr;
    StringDestroy destroy = nullptr;
    Simplify connected = nullptr, occupancy = nullptr;
    Shared frameCache = nullptr, director = nullptr, arrayCreate = nullptr;
    FrameByName frameByName = nullptr;
    GetObject frameTexture = nullptr, spriteTexture = nullptr, spriteBatch = nullptr,
        batchTexture = nullptr, displayFrame = nullptr, dictionaryKeys = nullptr;
    SetObject setFrame = nullptr;
    CreateTextureSprite createTextureSprite = nullptr;
    CreateFullTextureSprite createFullTextureSprite = nullptr;
    GetRect textureRect = nullptr;
    GetSize contentSize = nullptr;
    GetScale contentScale = nullptr;
    Count arrayCount = nullptr;
    Index arrayAt = nullptr;
    ArrayAdd arrayAdd = nullptr;
    Lifetime retain = nullptr, release = nullptr;
    Visible visible = nullptr;
    GetColor getColor = nullptr;
    SetColor setColor = nullptr;
    GetOpacity getOpacity = nullptr;
    SetOpacity setOpacity = nullptr;
    LookupDictionary dictionaryGet = nullptr;
    GetCString cString = nullptr;
    Toggle toggle = nullptr;
    Weighted weighted = nullptr;
    LabelCreate labelCreate=nullptr;
    SetPoint nodePosition=nullptr,nodeAnchor=nullptr;
    SetScale nodeScale=nullptr;
    AddChildZ nodeAddZ=nullptr;

    bool bind() noexcept {
        construct = function<StringConstruct>(0x3d230);
        assign = function<StringAssign>(0x405a0);
        destroy = function<StringDestroy>(0x3d310);
        connected = function<Simplify>(0x3b7540);
        occupancy = function<Simplify>(0x3b7ce0);
        toggle = function<Toggle>(0x49320);
        weighted = function<Weighted>(0x3b8e90);
        // These are IAT slots in the HASH-VERIFIED executable. Their exact
        // decorated symbols and signatures are recorded in abi_contracts.json.
        frameCache = imported<Shared>(0x6cf9b8);
        frameByName = imported<FrameByName>(0x6cf9b0);
        frameTexture = imported<GetObject>(0x6ceaf8);
        spriteTexture = imported<GetObject>(0x6cfa88);
        spriteBatch = imported<GetObject>(0x6cfb80);
        batchTexture = imported<GetObject>(0x6cf878);
        displayFrame = imported<GetObject>(0x6cfbc0);
        setFrame = imported<SetObject>(0x6cfbb0);
        createTextureSprite = imported<CreateTextureSprite>(0x6cf9d0);
        createFullTextureSprite = imported<CreateFullTextureSprite>(0x6ced40);
        textureRect = imported<GetRect>(0x6cfd80);
        contentSize = imported<GetSize>(0x6d0240); // reference return, NOT a value return
        director = imported<Shared>(0x6cffe8);
        contentScale = imported<GetScale>(0x6ceab0);
        arrayCreate = imported<Shared>(0x6d0118);
        arrayCount = imported<Count>(0x6d0120);
        arrayAt = imported<Index>(0x6d0128);
        arrayAdd = imported<ArrayAdd>(0x6d0130);
        retain = imported<Lifetime>(0x6d00d0);
        release = imported<Lifetime>(0x6d00c8);
        visible = imported<Visible>(0x6d0250);
        getColor = imported<GetColor>(0x6cfc10);
        setColor = imported<SetColor>(0x6cfb38);
        getOpacity = imported<GetOpacity>(0x6cfbf0);
        setOpacity = imported<SetOpacity>(0x6cfb50);
        dictionaryKeys = imported<GetObject>(0x6d0090);
        dictionaryGet = imported<LookupDictionary>(0x6d0098);
        cString = imported<GetCString>(0x6d0078);
        labelCreate=imported<LabelCreate>(0x6cffc8);
        nodePosition=imported<SetPoint>(0x6d01b8);
        nodeAnchor=imported<SetPoint>(0x6d0220);
        nodeScale=imported<SetScale>(0x6d01a0);
        nodeAddZ=imported<AddChildZ>(0x6d02c8);
        return labelCreate && nodePosition && nodeAnchor && nodeScale && nodeAddZ && frameCache && frameByName && frameTexture && spriteTexture && spriteBatch &&
            batchTexture && displayFrame && setFrame && createTextureSprite &&
            createFullTextureSprite && textureRect && contentSize && director && contentScale &&
            arrayCreate && arrayCount && arrayAt && arrayAdd && retain && release && visible &&
            getColor && setColor && getOpacity && setOpacity && dictionaryKeys && dictionaryGet && cString;
    }
};
inline Api api;

// All sprite API calls pass through these receiver-aware adapters. Native C++
// inheritance uses secondary vtables; a function signature alone is insufficient.
inline void* textureOf(void* sprite) { return api.spriteTexture(at(sprite,kTextureProtocolOffset)); }
inline const Color* colorOf(void* sprite) { return api.getColor(at(sprite,kRGBAOffset)); }
inline unsigned char opacityOf(void* sprite) { return api.getOpacity(at(sprite,kRGBAOffset)); }
inline void colorOf(void* sprite,const Color& color) { api.setColor(at(sprite,kRGBAOffset),&color); }
inline void opacityOf(void* sprite,unsigned char opacity) { api.setOpacity(at(sprite,kRGBAOffset),opacity); }


// Construction, mutation and destruction all use the GAME's allocator. The
// checkbox builder, native simplifiers and native weighted lookup consume their
// by-value string argument. releaseToGame() explicitly transfers that ownership.
class NativeString {
    GameString value_{};
    bool owned_ = true;
public:
    NativeString() = default;
    explicit NativeString(std::string_view text) {
        api.construct(&value_, text.data(), static_cast<std::uint64_t>(text.size()));
    }
    NativeString(const NativeString&) = delete;
    NativeString& operator=(const NativeString&) = delete;
    ~NativeString() { if (owned_) api.destroy(&value_); }
    GameString* get() noexcept { return &value_; }
    GameString* releaseToGame() noexcept { owned_ = false; return &value_; }
    std::optional<std::string> text() const { return stringValue(&value_); }
};
inline void assignString(GameString* destination, std::string_view value) {
    api.assign(destination, value.data(), static_cast<std::uint64_t>(value.size()));
}
inline std::optional<std::string> transform(std::string_view pattern, int stage) {
    if (pattern.size() != 9) return std::nullopt;
    std::string current(pattern);
    const auto run = [&](Simplify proc) -> bool {
        NativeString input(current), output;
        proc(output.get(), input.releaseToGame());
        const auto changed = output.text();
        if (!changed) return false;
        // In this game, an EMPTY result means "unchanged", not an empty pattern.
        if (!changed->empty()) {
            if (!validPattern(*changed, false)) return false;
            current = *changed;
        }
        return true;
    };
    if ((stage == 1 || stage == 3) && !run(api.connected)) return std::nullopt;
    if ((stage == 2 || stage == 3) && !run(api.occupancy)) return std::nullopt;
    return current;
}
} // namespace neverexist::native
