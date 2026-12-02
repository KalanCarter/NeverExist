#pragma once
// Native level-string transport. Only standard object properties go on the wire.
// No game pointers, executables, network access or Cocos calls in this module.
#include <array>
#include <charconv>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace neverexist::cloud {
inline constexpr std::size_t kMaxBytes=64u*1024u*1024u;
inline constexpr std::size_t kMaxRecords=1000000;
inline constexpr std::string_view kMagic="NECLOUD1|";
enum class Status { Unchanged, Encoded, Decoded, Rejected };
struct Result {
    Status status=Status::Unchanged;
    std::string text;
    std::string detail;
    std::size_t neverCount=0,maybeCount=0,headers=0;
    int neverGroup=0,maybeGroup=0;
};
struct Mapping { int neverGroup=0,maybeGroup=0; bool operator==(const Mapping&) const =default; };
inline unsigned crc32(std::string_view s) {
    std::uint32_t crc=0xffffffffu;
    for(unsigned char c:s){crc^=c;for(int b=0;b<8;++b)crc=(crc>>1)^(0xedb88320u& (0u-(crc&1u)));}
    return ~crc;
}
inline std::string hex8(unsigned n) {
    std::string s(8,'0');constexpr char h[]="0123456789ABCDEF";
    for(int i=7;i>=0;--i){s[static_cast<std::size_t>(i)]=h[n&15u];n>>=4;}return s;
}
inline std::string base64(std::string_view s) {
    constexpr char a[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    std::string out;out.reserve((s.size()+2)/3*4);
    for(std::size_t i=0;i<s.size();i+=3){
        const unsigned n=(static_cast<unsigned char>(s[i])<<16)|
            (i+1<s.size()?static_cast<unsigned char>(s[i+1])<<8:0)|
            (i+2<s.size()?static_cast<unsigned char>(s[i+2]):0);
        out+=a[(n>>18)&63];out+=a[(n>>12)&63];
        out+=i+1<s.size()?a[(n>>6)&63]:'=';out+=i+2<s.size()?a[n&63]:'=';
    }return out;
}
inline std::optional<std::string> unbase64(std::string_view s) {
    if(s.size()>512 || s.size()%4==1)return std::nullopt;
    std::string out;unsigned buffer=0;int bits=0;bool padding=false;
    for(char c:s){
        if(c=='='){padding=true;continue;}if(padding)return std::nullopt;
        int v=c>='A'&&c<='Z'?c-'A':c>='a'&&c<='z'?c-'a'+26:
              c>='0'&&c<='9'?c-'0'+52:c=='+'||c=='-'?62:c=='/'||c=='_'?63:-1;
        if(v<0)return std::nullopt;
        buffer=(buffer<<6)|static_cast<unsigned>(v);bits+=6;
        if(bits>=8){bits-=8;out.push_back(static_cast<char>((buffer>>bits)&255));}
    }
    return out;
}
inline std::optional<int> integer(std::string_view s) {
    if(s.empty() || s.size()>10)return std::nullopt;
    int v=0;const auto r=std::from_chars(s.data(),s.data()+s.size(),v);
    if(r.ec!=std::errc{} || r.ptr!=s.data()+s.size())return std::nullopt;
    return v;
}
inline bool zero(std::string_view s) {
    if(s.empty())return true; // absent x/y has the native default zero
    if(s.front()=='-'||s.front()=='+')s.remove_prefix(1);
    bool digit=false,dot=false;
    for(char c:s){if(c=='0')digit=true;else if(c=='.'&&!dot)dot=true;else return false;}return digit;
}
struct Record {
    std::string_view raw;
    std::vector<std::pair<std::string_view,std::string_view>> fields;
    bool valid=true;
    explicit Record(std::string_view s):raw(s){
        std::vector<std::string_view> words;
        std::size_t start=0;
        if(!s.empty())for(;;){
            auto end=s.find(',',start);if(end==s.npos)end=s.size();
            words.push_back(s.substr(start,end-start));
            if(end==s.size())break;
            start=end+1;
        }
        valid=words.size()%2==0;
        if(valid)for(std::size_t i=0;i<words.size();i+=2)fields.emplace_back(words[i],words[i+1]);
    }
    std::string_view get(std::string_view key) const {
        std::string_view result;
        bool found=false;
        for(auto [k,v]:fields)if(k==key){if(found)throw std::runtime_error("Duplicate transport-relevant property");result=v;found=true;}
        return result;
    }
    int num(std::string_view key,int fallback=0) const {auto v=integer(get(key));return v?*v:fallback;}
    bool smart() const {int id=num("1");return id>=2895&&id<=2897;}
    std::string rewrite(std::string_view state,std::string_view groups) const {
        std::string out;bool sawState=false,sawGroups=false;
        auto append=[&](std::string_view k,std::string_view v){if(!out.empty())out+=',';out+=k;out+=',';out+=v;};
        for(auto [k,v]:fields){
            if(k=="157"){if(sawState)throw std::runtime_error("Duplicate property157");sawState=true;append(k,state);}
            else if(k=="57"){if(sawGroups)throw std::runtime_error("Duplicate groups");sawGroups=true;if(!groups.empty())append(k,groups);}
            else append(k,v);
        }
        if(!sawState)append("157",state);
        if(!sawGroups&&!groups.empty())append("57",groups);
        return out;
    }
};
inline std::vector<Record> records(std::string_view s) {
    if(s.size()>kMaxBytes)throw std::runtime_error("Level exceeds 64 MiB transport limit");
    std::vector<Record> out;std::size_t start=0;
    while(start<s.size()){
        auto end=s.find(';',start);if(end==s.npos)end=s.size();
        out.emplace_back(s.substr(start,end-start));start=end+1;
        if(out.size()>kMaxRecords)throw std::runtime_error("Level exceeds transport object limit");
    }return out;
}
inline std::vector<int> groupList(std::string_view s) {
    std::vector<int> result;std::size_t start=0;
    while(start<s.size()){
        auto end=s.find('.',start);if(end==s.npos)end=s.size();auto n=integer(s.substr(start,end-start));
        if(!n||*n<1||*n>9999)throw std::runtime_error("Invalid group membership on a carrier");
        for(int v:result)if(v==*n)throw std::runtime_error("Duplicate carrier group membership");
        result.push_back(*n);start=end+1;
        if(result.size()>10)throw std::runtime_error("Carrier exceeds the conservative ten-group transport limit");
    }return result;
}
inline std::string groupText(const std::vector<int>& groups) {
    std::string s;for(int n:groups){if(!s.empty())s+='.';s+=std::to_string(n);}return s;
}
inline std::string headerPayload(Mapping m) {
    const auto body=std::string(kMagic)+"N="+std::to_string(m.neverGroup)+"|M="+std::to_string(m.maybeGroup);
    return body+"|C="+hex8(crc32(body));
}
inline Mapping readMapping(std::string_view text) {
    if(!text.starts_with(kMagic))throw std::runtime_error("Unknown cloud header version");
    auto mpos=text.find("|M="),cpos=text.find("|C=");
    if(!text.substr(kMagic.size()).starts_with("N=") || mpos==text.npos||cpos==text.npos || cpos<=mpos || text.size()!=cpos+11)
        throw std::runtime_error("Malformed cloud header");
    auto n=integer(text.substr(kMagic.size()+2,mpos-kMagic.size()-2));
    auto m=integer(text.substr(mpos+3,cpos-mpos-3));
    if(!n||!m||*n<1||*m<1||*n>9999||*m>9999||*n==*m)throw std::runtime_error("Invalid cloud group mapping");
    if(text.substr(cpos+3)!=hex8(crc32(text.substr(0,cpos))))throw std::runtime_error("Cloud header checksum failed");
    return {*n,*m};
}
inline std::string headerObject(Mapping m) {
    // 914 is GD's native non-colliding text object; 31 is its base64 text.
    return "1,914,2,0,3,0,32,0.25,31,"+base64(headerPayload(m));
}
inline void appendRecord(std::string& out,std::string_view record) {
    if(out.size()+record.size()+1>kMaxBytes)throw std::runtime_error("Encoded level exceeds 64 MiB");
    out+=record;out+=';';
}
inline Result rejected(std::string_view input,const char* message) {
    Result r;r.status=Status::Rejected;r.text=input;r.detail=message;return r;
}
inline Result decode(std::string_view input) {
    Result r;r.text=input;
    // The signature is in base64. This fast path leaves most normal levels alone.
    if(input.find("TkVDTE9VR") == input.npos)return r;
    try {
        auto rows=records(input);std::optional<Mapping> mapping;
        std::vector<bool> header(rows.size(),false);
        for(std::size_t i=0;i<rows.size();++i){const auto& o=rows[i];
            if(!o.valid||o.num("1")!=914)continue;
            auto text=unbase64(o.get("31"));if(!text||!text->starts_with("NECLOUD"))continue;
            if(!zero(o.get("2"))||!zero(o.get("3")))throw std::runtime_error("Cloud header moved away from (0,0); left unchanged");
            auto m=readMapping(*text);
            if(mapping&&*mapping!=m)throw std::runtime_error("Conflicting cloud headers; left unchanged");
            mapping=m;header[i]=true;++r.headers;
        }
        if(!mapping)return r;
        for(const auto& row:rows)if(!row.valid&&!row.raw.empty())
            throw std::runtime_error("Malformed property list; no partial cloud decoding performed");
        r.neverGroup=mapping->neverGroup;r.maybeGroup=mapping->maybeGroup;
        std::string out;out.reserve(input.size());
        for(std::size_t i=0;i<rows.size();++i){if(header[i])continue;const auto& o=rows[i];
            if(!o.valid||!o.smart()){appendRecord(out,o.raw);continue;}
            auto groups=groupList(o.get("57"));int state=0;std::vector<int> keep;
            for(int g:groups){
                int s=g==mapping->neverGroup?2:g==mapping->maybeGroup?3:0;
                if(s){if(state)throw std::runtime_error("Carrier has both state tags");state=s;}
                else keep.push_back(g);
            }
            if(!state){appendRecord(out,o.raw);continue;}
            if(o.num("157")!=1)throw std::runtime_error("Tagged carrier is not an ordinary Reference Only marker");
            appendRecord(out,o.rewrite(std::to_string(state),groupText(keep)));
            if(state==2)++r.neverCount;else ++r.maybeCount;
        }
        r.text=std::move(out);r.status=Status::Decoded;r.detail="Header removed; native states restored";return r;
    }catch(const std::exception& e){return rejected(input,e.what());}
}
inline Mapping chooseGroups(std::string_view input) {
    // Reserve every decimal integer token, including trigger targets, memberships,
    // and linked-group fields. Over-reserving is preferable to hijacking a group.
    std::array<bool,10000> used{};
    for(std::size_t i=0;i<input.size();){
        if(input[i]<'0'||input[i]>'9'){++i;continue;}
        unsigned n=0;bool large=false;
        while(i<input.size()&&input[i]>='0'&&input[i]<='9'){
            if(!large){n=n*10u+static_cast<unsigned>(input[i]-'0');if(n>9999)large=true;}++i;
        }
        if(!large)used[n]=true;
    }
    Mapping m;
    for(int g=9999;g>=1;--g)if(!used[static_cast<std::size_t>(g)]){if(!m.neverGroup)m.neverGroup=g;else{m.maybeGroup=g;return m;}}
    throw std::runtime_error("No two unused native group IDs available; nothing changed");
}
inline Result encode(std::string_view input) {
    try {
        auto decoded=decode(input);if(decoded.status==Status::Rejected)return decoded;
        const std::string_view native=decoded.text;
        auto rows=records(native);Result r;r.text=input;
        for(const auto& o:rows)if(o.valid&&o.smart()){
            const int state=o.num("157");if(state==2)++r.neverCount;else if(state==3)++r.maybeCount;
        }
        if(!r.neverCount&&!r.maybeCount){
            if(decoded.status==Status::Decoded){r=std::move(decoded);r.status=Status::Encoded;r.detail="Removed stale empty transport header";}
            return r;
        }
        for(const auto& row:rows)if(!row.valid&&!row.raw.empty())
            throw std::runtime_error("Malformed property list; no partial cloud encoding performed");
        const auto mapping=chooseGroups(native);
        r.neverGroup=mapping.neverGroup;r.maybeGroup=mapping.maybeGroup;r.headers=1;
        std::string out;out.reserve(native.size()+256+(r.neverCount+r.maybeCount)*12);
        bool inserted=false;
        for(std::size_t i=0;i<rows.size();++i){const auto& o=rows[i];
            // Keep the level-settings record first. A header is never a level setting.
            if(!inserted&&!(i==0&&(!o.valid||o.get("1").empty()))){appendRecord(out,headerObject(mapping));inserted=true;}
            if(o.valid&&o.smart()&&(o.num("157")==2||o.num("157")==3)){
                auto groups=groupList(o.get("57"));
                if(groups.size()>=10)throw std::runtime_error("A special marker already has ten groups; transport not applied");
                const int g=o.num("157")==2?mapping.neverGroup:mapping.maybeGroup;
                groups.push_back(g);appendRecord(out,o.rewrite("1",groupText(groups)));
            }else appendRecord(out,o.raw);
        }
        if(!inserted)appendRecord(out,headerObject(mapping));
        r.text=std::move(out);r.status=Status::Encoded;r.detail="Native reference carriers plus checksummed (0,0) header";return r;
    }catch(const std::exception& e){return rejected(input,e.what());}
}
} // namespace neverexist::cloud
