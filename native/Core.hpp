#pragma once
// Portable, independently tested rules. No game pointers or Windows APIs here.
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace neverexist {
inline constexpr char kForbidden = '!';
inline constexpr char kMaybe = '?';
inline constexpr std::string_view kBuild = "NeverExist-2.2091-native-5-cloud";
inline constexpr std::string_view kExeSha256 =
    "4eee06d5c2e2213b4ba2b1f6233dd426bbdd0e9b29d7c375e499516b6f8f69d5";

// Values 1/2 retain the working on-disk ReferenceOnly/NeverExist encoding.
// Value 3 is new. Never reuse a bool as a three-state storage field.
enum class Requirement : std::uint8_t { MustExist=1, NeverExist=2, MaybeExist=3 };
inline bool validRequirement(Requirement mode) noexcept {
    return mode==Requirement::MustExist || mode==Requirement::NeverExist || mode==Requirement::MaybeExist;
}
inline Requirement nextRequirement(Requirement mode) noexcept {
    switch(mode) {
    case Requirement::MustExist:return Requirement::NeverExist;
    case Requirement::NeverExist:return Requirement::MaybeExist;
    default:return Requirement::MustExist;
    }
}
inline const char* requirementName(Requirement mode) noexcept {
    switch(mode) {
    case Requirement::NeverExist:return "NeverExist";
    case Requirement::MaybeExist:return "MaybeExist";
    default:return "MustExist";
    }
}
inline const char* markerFrameName(Requirement mode) noexcept {
    return mode==Requirement::MaybeExist ? "MaybeExist.png" : "NeverExist.png";
}
inline bool specialPattern(std::string_view value) noexcept {
    return value.find_first_of("!?")!=std::string_view::npos;
}
struct ObjectState {
    Requirement requirement=Requirement::MustExist;
    // Retained diagnostic meaning: false only for NeverExist. Matching always
    // uses requirement, not this two-state compatibility value.
    bool Exist=true;
    explicit ObjectState(Requirement value=Requirement::MustExist)
        :requirement(value),Exist(value!=Requirement::NeverExist){}
};
class StateStore {
    std::unordered_map<std::uintptr_t,ObjectState> objects_;
public:
    Requirement mode(std::uintptr_t id) const noexcept {
        const auto it=objects_.find(id);
        return it==objects_.end()?Requirement::MustExist:it->second.requirement;
    }
    bool exists(std::uintptr_t id) const noexcept {return mode(id)!=Requirement::NeverExist;}
    void setMode(std::uintptr_t id,Requirement value) {
        if(!id)return;
        if(!validRequirement(value) || value==Requirement::MustExist)objects_.erase(id);
        else objects_.insert_or_assign(id,ObjectState(value));
    }
    void set(std::uintptr_t id,bool value) {setMode(id,value?Requirement::MustExist:Requirement::NeverExist);}
    void forget(std::uintptr_t id){objects_.erase(id);}
    std::size_t size()const{return objects_.size();}
};

// Object property 157 is Reference Only. Vanilla emits 1 and treats any nonzero
// value as true. Values 2 and 3 encode NeverExist and MaybeExist. The native
// loader still sees a reference marker; no extra object-array index is invented.
inline int referenceProperty(std::string_view source) {
    std::size_t pos = (!source.empty() && source.front() == ',') ? 1 : 0;
    int result = 0;
    while (pos < source.size()) {
        const auto keyEnd = source.find(',', pos);
        if (keyEnd == std::string_view::npos) break;
        const auto valueStart = keyEnd + 1;
        const auto valueEnd = source.find_first_of(",;", valueStart);
        const auto end = valueEnd == std::string_view::npos ? source.size() : valueEnd;
        if (source.substr(pos, keyEnd - pos) == "157") {
            const auto value = source.substr(valueStart, end - valueStart);
            result = value == "3" ? 3 : value == "2" ? 2 : value == "1" ? 1 : 0;
        }
        if (end == source.size() || source[end] == ';') break;
        pos = end + 1;
    }
    return result;
}
inline std::string saveRequirement(std::string_view source,Requirement mode) {
    const char encoded=mode==Requirement::MaybeExist?'3':mode==Requirement::NeverExist?'2':'1';
    std::string out;
    out.reserve(source.size() + 8);
    std::size_t pos = (!source.empty() && source.front() == ',') ? 1 : 0;
    std::size_t copied = 0;
    bool found = false;
    while (pos < source.size()) {
        const auto keyEnd = source.find(',', pos);
        if (keyEnd == std::string_view::npos) break;
        const auto valueStart = keyEnd + 1;
        const auto valueEnd = source.find_first_of(",;", valueStart);
        const auto end = valueEnd == std::string_view::npos ? source.size() : valueEnd;
        if (source.substr(pos, keyEnd - pos) == "157") {
            out.append(source.substr(copied, valueStart - copied));
            out += encoded;
            copied = end;
            found = true;
        }
        if (end == source.size() || source[end] == ';') break;
        pos = end + 1;
    }
    out.append(source.substr(copied));
    if (!found) {
        const bool semicolon = !out.empty() && out.back() == ';';
        if (semicolon) out.pop_back();
        if (!out.empty() && out.back() != ',') out += ',';
        out += "157,";out += encoded;
        if (semicolon) out += ';';
    }
    return out;
}

inline std::string saveNeverExist(std::string_view source) {
    return saveRequirement(source,Requirement::NeverExist);
}
inline Requirement requirementFromProperty(int value) noexcept {
    return value==3?Requirement::MaybeExist:value==2?Requirement::NeverExist:Requirement::MustExist;
}
inline bool ordinaryShape(char value) {
    return value == '0' || value == '1' ||
           (value >= '2' && value <= '9') || (value >= 'A' && value <= 'L');
}
inline bool validPattern(std::string_view value, bool allowForbidden) {
    if (value.size() != 9) return false;
    for (char c : value)
        if (!ordinaryShape(c) && !(allowForbidden && (c == kForbidden || c == kMaybe))) return false;
    // The game's pattern has CENTER at index 0, not index 4.
    return value.front() != kForbidden && value.front() != kMaybe;
}
// The complete mask is one conjunctive requirement. Never accept merely
// because one forbidden cell is empty. This checks the unsimplified query.
inline bool satisfiesAllCells(std::uint16_t forbidden, std::uint16_t required,
                              std::string_view actual) noexcept {
    if (!validPattern(actual, false) || ((forbidden | required) & ~0x1ffu) ||
        (forbidden & required)) return false;
    std::uint16_t occupied = 0;
    for (unsigned i = 0; i < 9; ++i)
        if (actual[i] != '0') occupied |= static_cast<std::uint16_t>(1u << i);
    return (occupied & forbidden) == 0 && (occupied & required) == required;
}

struct ConstraintPlan {
    std::string contextualRule;
    std::uint16_t forbidden = 0;
    std::uint16_t required = 0;
    std::uint16_t maybe = 0;
    int specificity = 0;
};
inline std::optional<ConstraintPlan> prepareConstraints(std::string_view rule,
                                                       std::string_view actual) {
    if (!validPattern(rule, true) || !validPattern(actual, false) ||
        !specialPattern(rule)) return std::nullopt;
    ConstraintPlan result;
    result.contextualRule.assign(rule);
    for (std::size_t i = 0; i < 9; ++i) {
        const auto bit = static_cast<std::uint16_t>(1u << i);
        if(rule[i]==kMaybe) {
            result.maybe|=bit;
            // Only an explicit MaybeExist cell ignores raw occupancy/shape.
            result.contextualRule[i]=actual[i];
        } else if(rule[i]==kForbidden || rule[i]=='0') {
            // An unmarked/empty native cell is NOT a wildcard. Both it and an
            // explicit NeverExist marker require absence before simplification.
            if(actual[i]!='0')return std::nullopt;
            result.forbidden|=bit;
            result.contextualRule[i]='0';
        } else {
            if(actual[i]=='0')return std::nullopt;
            result.required|=bit;
        }
    }
    result.specificity = std::popcount(result.forbidden) + std::popcount(result.required);
    return result;
}
// Transform is supplied by the adapter. Production calls the game's own
// connected/occupancy functions; tests use controlled pure transformations.
template<class Transform>
int matchStage(const ConstraintPlan& rule, std::string_view actual,
               bool exactOnly, Transform transform) {
    if (!satisfiesAllCells(rule.forbidden, rule.required, actual)) return -1;
    if (rule.contextualRule == actual) return 0;
    if (exactOnly) return -1;
    for (int stage = 1; stage <= 3; ++stage) {
        const auto a = transform(rule.contextualRule, stage);
        const auto b = transform(actual, stage);
        if (a && b && a->size() == 9 && b->size() == 9 && *a == *b) return stage;
    }
    return -1;
}

// Source: FUN_1403bc2d0 skips some redundant half-slope preview cells.
// These are array indices, NOT grid coordinates; center is always first.
inline std::array<unsigned,9> previewOrder(std::string_view pattern,unsigned& count) {
    std::array<unsigned,9> out{};count=0;
    if(!validPattern(pattern,true))return out;
    out[count++]=0;
    for(unsigned i=1;i<9;++i) {
        bool skip=false;
        switch(pattern[i]) {
        case '7':case 'B':skip=i==1||i==2||i==6||i==8;break;
        case '9':case 'D':skip=i==1||i==2||i==5||i==7;break;
        case 'F':case 'H':skip=i==3||i==4||i==7||i==8;break;
        case 'J':case 'L':skip=i==3||i==4||i==5||i==6;break;
        default:break;
        }
        if(!skip)out[count++]=i;
    }
    return out;
}

struct ImageSize { std::uint32_t width = 0, height = 0; };
struct Rect { float x = 0, y = 0, width = 0, height = 0; };
struct AtlasRegion { int variant = -1; Rect points; ImageSize pixels; };
inline std::optional<AtlasRegion> atlasRegion(float widthPoints, float heightPoints,
    float scale, const std::array<ImageSize, 3>& images,
    Requirement mode=Requirement::NeverExist) {
    if (!std::isfinite(widthPoints) || !std::isfinite(heightPoints) ||
        !std::isfinite(scale) || scale <= 0 || scale > 8 ||
        widthPoints <= 0 || heightPoints <= 0) return std::nullopt;
    const float widthPixels = widthPoints * scale;
    const float heightPixels = heightPoints * scale;
    if (widthPixels > 32768 || heightPixels > 32768) return std::nullopt;
    constexpr std::array<unsigned, 3> sides{32, 62, 122};
    int selected = -1;
    for (int i = 0; i < 3; ++i) {
        const auto& s = images[static_cast<std::size_t>(i)];
        if (!s.width || !s.height) continue;
        if (std::fabs(widthPixels - static_cast<float>(s.width)) <= 0.75f &&
            std::fabs(heightPixels - static_cast<float>(s.height)) <= 0.75f) {
            if (selected != -1) return std::nullopt; // ambiguous assets, no guessing
            selected = i;
        }
    }
    if (selected < 0) return std::nullopt;
    auto side = sides[static_cast<std::size_t>(selected)];
    const auto size = images[static_cast<std::size_t>(selected)];
    // Also support the actual resized UHD sheet uploaded in this conversation.
    // Its pixels are 71x71, not the separate 122x122 source images.
    if(selected==2 && size.width==2048 && size.height==1117)side=71;
    if(mode!=Requirement::NeverExist && mode!=Requirement::MaybeExist)return std::nullopt;
    if (size.width < side || size.height < side) return std::nullopt;
    Rect rectangle;
    rectangle.width = rectangle.height = static_cast<float>(side) / scale;
    if (selected == 2) rectangle.x = static_cast<float>(size.width - side) / scale;
    else rectangle.y = static_cast<float>(size.height - side) / scale;
    if(mode==Requirement::MaybeExist) {
        if(selected==2)rectangle.y=static_cast<float>(side)/scale;
        else rectangle.x=static_cast<float>(side)/scale;
    }
    if(rectangle.x*scale+static_cast<float>(side)>static_cast<float>(size.width) ||
       rectangle.y*scale+static_cast<float>(side)>static_cast<float>(size.height))return std::nullopt;
    return AtlasRegion{selected, rectangle, size};
}
inline bool sameRect(const Rect& a, const Rect& b, float epsilon = 0.01f) {
    return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.width) &&
           std::isfinite(a.height) && std::isfinite(b.x) && std::isfinite(b.y) &&
           std::isfinite(b.width) && std::isfinite(b.height) &&
           std::fabs(a.x-b.x) <= epsilon && std::fabs(a.y-b.y) <= epsilon &&
           std::fabs(a.width-b.width) <= epsilon && std::fabs(a.height-b.height) <= epsilon;
}
} // namespace neverexist
