#pragma once
// Small bounded reader for the two XML PLIST frame entries. No PNG/PLIST writes.
// A missing entry uses the documented corner layout. A malformed entry never
// silently supplies coordinates from an unrelated sprite or texture atlas.
#include "Core.hpp"
#include <charconv>
#include <cctype>
#include <limits>

namespace neverexist {
enum class FrameEntryStatus { Missing, Valid, Invalid, Binary };
struct FrameEntry { FrameEntryStatus status=FrameEntryStatus::Missing; Rect pixels{}; };
inline std::size_t skipSpace(std::string_view s,std::size_t at) noexcept {
    while(at<s.size() && std::isspace(static_cast<unsigned char>(s[at])))++at;
    return at;
}
inline std::optional<std::string_view> plistScalar(std::string_view dict,std::string_view key) {
    const auto token=std::string("<key>")+std::string(key)+"</key>";
    const auto k=dict.find(token);
    if(k==std::string_view::npos)return std::nullopt;
    const auto start=skipSpace(dict,k+token.size());
    if(dict.substr(start,8)!="<string>")return std::nullopt;
    const auto end=dict.find("</string>",start+8);
    if(end==std::string_view::npos)return std::nullopt;
    return dict.substr(start+8,end-start-8);
}
inline bool parseRect(std::string_view text,Rect& result) noexcept {
    // Exactly {{x,y},{width,height}}, allowing surrounding whitespace.
    std::size_t at=0;
    const auto punctuation=[&](char c)->bool {
        at=skipSpace(text,at);
        if(at>=text.size() || text[at]!=c)return false;
        ++at;return true;
    };
    const auto number=[&](float& out)->bool {
        at=skipSpace(text,at);
        if(at>=text.size())return false;
        unsigned value=0;
        const auto parsed=std::from_chars(text.data()+at,text.data()+text.size(),value);
        if(parsed.ec!=std::errc{} || parsed.ptr==text.data()+at || value>32768)return false;
        at=static_cast<std::size_t>(parsed.ptr-text.data());out=static_cast<float>(value);return true;
    };
    Rect r{};
    if(!punctuation('{') || !punctuation('{') || !number(r.x) || !punctuation(',') ||
       !number(r.y) || !punctuation('}') || !punctuation(',') || !punctuation('{') ||
       !number(r.width) || !punctuation(',') || !number(r.height) || !punctuation('}') ||
       !punctuation('}') || skipSpace(text,at)!=text.size())return false;
    result=r;return true;
}
inline FrameEntry plistMarkerFrame(std::string_view xml,std::string_view frame,ImageSize image) {
    if(xml.substr(0,6)=="bplist")return {FrameEntryStatus::Binary,{}};
    if(xml.size()>8u*1024u*1024u)return {FrameEntryStatus::Invalid,{}};
    const auto token=std::string("<key>")+std::string(frame)+"</key>";
    const auto key=xml.find(token);
    if(key==std::string_view::npos)return {};
    if(xml.find(token,key+token.size())!=std::string_view::npos)return {FrameEntryStatus::Invalid,{}};
    const auto begin=skipSpace(xml,key+token.size());
    if(xml.substr(begin,6)!="<dict>")return {FrameEntryStatus::Invalid,{}};
    const auto end=xml.find("</dict>",begin+6);
    if(end==std::string_view::npos)return {FrameEntryStatus::Invalid,{}};
    const auto dict=xml.substr(begin+6,end-begin-6);
    if(dict.find("<dict>")!=std::string_view::npos)return {FrameEntryStatus::Invalid,{}};
    for(const auto rotation:{"textureRotated","rotated"}) {
        const auto rt=std::string("<key>")+rotation+"</key>";
        const auto k=dict.find(rt);
        if(k!=std::string_view::npos) {
            const auto p=skipSpace(dict,k+rt.size());
            // Only unrotated standalone square regions have been specified.
            if(dict.substr(p,8)!="<false/>")return {FrameEntryStatus::Invalid,{}};
        }
    }
    auto text=plistScalar(dict,"textureRect");
    if(!text)text=plistScalar(dict,"frame");
    Rect r{};
    if(!text || !parseRect(*text,r) || r.width<1 || r.height<1 || r.width!=r.height ||
       r.x+r.width>static_cast<float>(image.width) || r.y+r.height>static_cast<float>(image.height))
        return {FrameEntryStatus::Invalid,{}};
    return {FrameEntryStatus::Valid,r};
}
} // namespace neverexist
