#include "../native/Core.hpp"
#include "../native/AtlasLayout.hpp"
#include "../native/Sha256.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>
#include <random>
using namespace neverexist;
static std::size_t checks=0;
static void require(bool value,const char* message) {
    ++checks;if(!value)throw std::runtime_error(message);
}
static std::optional<std::string> occupancy(std::string_view s,int) {
    std::string result(s);for(std::size_t i=1;i<result.size();++i)if(result[i]!='0')result[i]='1';return result;
}
int main() {
    try {
        require(Sha256::digest("")=="e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855","SHA empty");
        require(Sha256::digest("abc")=="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad","SHA abc");
        const std::string million(1000000,'a');
        require(Sha256::digest(million)=="cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0","SHA million a");
        Sha256 incremental;for(std::size_t p=0;p<million.size();p+=37)incremental.update(million.data()+p,(std::min)(std::size_t(37),million.size()-p));
        require(incremental.finish()==Sha256::digest(million),"SHA incremental boundaries");
        StateStore states;require(states.exists(1),"object defaults true");states.set(1,false);require(!states.exists(1)&&states.exists(2),"per-object independence");
        states.set(2,false);states.set(1,true);require(states.exists(1)&&!states.exists(2),"independent restore");states.forget(2);require(states.exists(2)&&states.size()==0,"delete pointer reuse");states.set(0,false);require(states.size()==0,"null not stored");
        for(const auto& s:std::vector<std::string>{"1,2895,157,1","1,2895,157,1;",",157,1","157,1","1,2895","1,2895;","","1,2895,157,0,2,42","1,2895,157,1,157,1","1,2895,1157,1,2,157"}) {
            const auto changed=saveNeverExist(s);require(referenceProperty(changed)==2,"serialization property157 round trip");require(saveNeverExist(changed)==changed,"serialization idempotence");
        }
        require(saveNeverExist("1,2895,2,157,1157,1")=="1,2895,2,157,1157,1,157,2","unrelated keys and values preserved");
        require(saveNeverExist("1,2895,157,1,2,100;")=="1,2895,157,2,2,100;","terminator preserved");
        require(referenceProperty("1,2895,157,1")==1,"normal reference stays normal");
        require(!validPattern("1!000000",true)&&!validPattern("!00000000",true),"invalid length and forbidden center");
        require(validPattern("1!0000000",true)&&!validPattern("1!0000000",false),"marker only allowed on template side");
        for(unsigned forbidden=1;forbidden<256;++forbidden)for(unsigned occupied=0;occupied<256;++occupied) {
            std::string rule(9,'?'),actual(9,'0');rule[0]=actual[0]='1';
            for(unsigned bit=0;bit<8;++bit){if(forbidden&(1u<<bit))rule[bit+1]='!';if(occupied&(1u<<bit))actual[bit+1]='1';}
            const auto plan=prepareConstraints(rule,actual);
            require(plan.has_value()==((forbidden&occupied)==0),"exhaustive raw forbidden occupancy");
            if(plan){require(matchStage(*plan,actual,false,occupancy)==0,"wildcards preserve exact contextual match");require(plan->forbidden==static_cast<std::uint16_t>(forbidden<<1),"forbidden mask indexing");}
        }
        for(unsigned required=0;required<128;++required)for(unsigned actualMask=0;actualMask<256;++actualMask) {
            std::string r="1!???????",a="100000000";
            for(unsigned bit=0;bit<7;++bit)if(required&(1u<<bit))r[bit+2]='2';
            for(unsigned bit=0;bit<8;++bit)if(actualMask&(1u<<bit))a[bit+1]='3';
            const bool expected=(actualMask&1u)==0 && (((actualMask>>1)&required)==required);
            const auto p=prepareConstraints(r,a);require(p.has_value()==expected,"required occupied plus forbidden empty");
            if(p){const auto stage=matchStage(*p,a,false,occupancy);require(stage>=0,"shape occupancy fallback allowed");}
        }
        // A simplifier that erases every cell MUST NOT bypass the raw occupancy test.
        require(!prepareConstraints("1!0000000","110000000"),"forbidden checked before simplification");
        auto exact=prepareConstraints("1!2000000","103000000");require(exact&&matchStage(*exact,"103000000",true,occupancy)==-1,"exact-only suppresses shape fallback");
        // Regression: two forbidden cells plus two required cells. Each occupied
        // forbidden cell must independently veto, before every fallback stage.
        for(unsigned bits=0;bits<16;++bits) {
            std::string actual="100000000";
            for(unsigned i=0;i<4;++i)if(bits&(1u<<i))actual[i+1]='1';
            const bool expected=(bits&3u)==0 && (bits&12u)==12u;
            require(satisfiesAllCells(0x06,0x19,actual)==expected,"ALL negatives empty AND ALL positives occupied");
            auto valid=prepareConstraints("1!!110000","100110000");
            require(valid.has_value(),"two-negative regression plan");
            const auto erase=[](std::string_view,int){return std::optional<std::string>("100000000");};
            require((matchStage(*valid,actual,false,erase)>=0)==expected,"fallback cannot erase an occupied negative");
        }
        const std::array<ImageSize,3> images{{{512,1024},{1024,2048},{2048,4096}}};
        for(int quality=0;quality<3;++quality){const float scale=static_cast<float>(1u<<quality);const auto r=atlasRegion(512,1024,scale,images);require(r&&r->variant==quality,"active texture quality matched by dimensions");if(quality==0)require(sameRect(r->points,{0,992,32,32}),"normal bottom-left");if(quality==1)require(sameRect(r->points,{0,993,31,31}),"HD bottom-left");if(quality==2)require(sameRect(r->points,{481.5f,0,30.5f,30.5f}),"UHD top-right");}
        for(int quality=0;quality<3;++quality)for(float contentScale:{1.0f,2.0f,4.0f}) {
            const auto pixel=images[static_cast<std::size_t>(quality)];
            const auto region=atlasRegion(static_cast<float>(pixel.width)/contentScale,static_cast<float>(pixel.height)/contentScale,contentScale,images);
            require(region&&region->variant==quality,"quality selection is not guessed from contentScale alone");
        }
        require(!atlasRegion(0,1024,1,images),"zero dimensions rejected");require(!atlasRegion(512,1024,0,images),"zero scale rejected");
        require(!atlasRegion(std::numeric_limits<float>::infinity(),1024,1,images),"infinity rejected");require(!atlasRegion(512,1024,std::numeric_limits<float>::quiet_NaN(),images),"NaN rejected");
        auto duplicate=images;duplicate[1]=duplicate[0];require(!atlasRegion(512,1024,1,duplicate),"ambiguous quality rejected");
        auto shortSheet=images;shortSheet[0]={16,16};require(!atlasRegion(16,16,1,shortSheet),"undersized atlas rejected");
        require(!sameRect({0,0,32,32},{0,0,32,31}),"wrong frame rectangle rejected");
        require(!sameRect({0,0,32,32},{0,0,32,std::numeric_limits<float>::quiet_NaN()}),"NaN frame rejected");
        // Native Browser skip conditions, checked against literal decompiled
        // switch predicates rather than using the same enumeration as production.
        for(char c:std::string("0123456789ABCDEFGHIJKL!?"))for(unsigned i=1;i<9;++i){
            std::string pattern="100000000";pattern[i]=c;unsigned count=0;
            auto order=previewOrder(pattern,count);
            bool skip=false;
            switch(c){
            case '7':case 'B':skip=((0x142u>>i)&1u)!=0||i==2;break;
            case '9':case 'D':skip=(((i-1)&0xfffffff9u)==0&&i!=3)||i==2;break;
            case 'F':case 'H':skip=(((i-3)&0xfffffffau)==0&&i!=4)||i==4;break;
            case 'J':case 'L':skip=(((i-3)&0xfffffffcu)==0&&i!=4)||i==4;break;
            default:break;
            }
            const bool included=std::find(order.begin(),order.begin()+count,i)!=order.begin()+count;
            require(included==!skip,"Browser preview source predicates");
            require(count==(skip?8u:9u)&&order[0]==0,"Browser keeps center and native count");
        }
        for(unsigned mask=0;mask<256;++mask){std::string p="100000000";
            for(unsigned i=0;i<8;++i){if(mask&(1u<<i))p[i+1]='!';}
            unsigned count=0;
            auto order=previewOrder(p,count);require(count==9,"Browser preserves every forbidden cell");
            for(unsigned i=0;i<9;++i)require(order[i]==i,"Browser negative marker array ordering");
        }
        // Exhaust all eight neighbor states and all 256 binary neighborhoods.
        // Oracle computes each cell independently, not by calling production masks.
        for(unsigned code=0;code<6561;++code) {
            unsigned value=code;std::string rule="100000000";
            for(unsigned i=1;i<9;++i){rule[i]="1!?"[value%3];value/=3;}
            if(!specialPattern(rule))continue;
            for(unsigned occupied=0;occupied<256;++occupied) {
                std::string actual="100000000";bool expected=true;
                for(unsigned i=1;i<9;++i) {
                    const bool bit=(occupied&(1u<<(i-1)))!=0;
                    actual[i]=bit?'1':'0';
                    if(rule[i]=='1'&&!bit)expected=false;
                    if(rule[i]=='!'&&bit)expected=false;
                }
                const auto plan=prepareConstraints(rule,actual);
                require(plan.has_value()==expected,"exhaustive ternary truth table");
                if(plan)require(matchStage(*plan,actual,true,occupancy)==0,"wildcards accept occupied AND empty before fallback");
            }
        }
        require(prepareConstraints("1?0000000","100000000").has_value(),"Maybe accepts empty");
        require(prepareConstraints("1?0000000","110000000").has_value(),"Maybe accepts occupied");
        require(!prepareConstraints("1?0000000","101000000"),"unmarked zero is empty, NOT wildcard");
        require(!prepareConstraints("1!0000000","101000000"),"unmarked zero empty in NeverExist templates too");
        require(!prepareConstraints("1!?100000","110100000"),"Maybe cannot cancel an occupied NeverExist");
        require(!prepareConstraints("1!?100000","100000000"),"Maybe cannot cancel missing MustExist");
        require(!validPattern("?00000000",true),"Maybe cannot be generating center");
        require(!validPattern("1?0000000",false),"Maybe cannot be raw occupancy");
        for(const auto mode:{Requirement::MustExist,Requirement::NeverExist,Requirement::MaybeExist}) {
            require(nextRequirement(nextRequirement(nextRequirement(mode)))==mode,"three clicks restore state");
            states.setMode(100,mode);require(states.mode(100)==mode,"state store preserves all three values");
            for(const auto text:{"1,2895,157,1,2,5;","1,2895,157,2;","1,2895","1,2895,157,3,157,2;"}) {
                const auto saved=saveRequirement(text,mode);
                require(requirementFromProperty(referenceProperty(saved))==mode,"all three serialized property values");
                require(saveRequirement(saved,mode)==saved,"tri-state serialization idempotent");
            }
        }
        states.setMode(200,Requirement::MaybeExist);states.setMode(201,Requirement::NeverExist);
        require(states.mode(200)==Requirement::MaybeExist&&states.mode(201)==Requirement::NeverExist,"Maybe does not overwrite other object state");
        states.forget(200);require(states.mode(200)==Requirement::MustExist,"Maybe deletion removes pointer state");
        const std::array<ImageSize,3> realImages{{{512,997},{1022,1753},{3502,1911}}};
        const Rect orange[3]{{32,965,32,32},{31,845.5f,31,31},{845,30.5f,30.5f,30.5f}};
        for(int i=0;i<3;++i) {
            const auto im=realImages[static_cast<std::size_t>(i)];const float scale=float(1u<<i);
            const auto region=atlasRegion(float(im.width)/scale,float(im.height)/scale,scale,realImages,Requirement::MaybeExist);
            require(region&&sameRect(region->points,orange[i]),"Maybe coordinates for user full-resolution atlases");
        }
        auto resized=realImages;resized[2]={2048,1117};
        auto smallUhd=atlasRegion(512,279.25f,4,resized,Requirement::MaybeExist);
        require(smallUhd&&sameRect(smallUhd->points,{494.25f,17.75f,17.75f,17.75f}),"actual uploaded 71 pixel UHD region");
        Rect parsed{};require(parseRect(" {{32,965}, {32,32}} ",parsed)&&sameRect(parsed,{32,965,32,32}),"PLIST rectangle parse");
        for(const auto bad:{"{{-1,0},{32,32}}","{{0,0},{32,32}}junk","{{0,0},{999999999999999,32}}","{0,0,32,32}","{{nan,0},{32,32}}"})
            require(!parseRect(bad,parsed),"malformed PLIST rect rejected");
        const auto plist=[](const char* rect,const char* rotated="<false/>") {
            return std::string("<plist><dict><key>frames</key><dict><key>MaybeExist.png</key><dict><key>textureRect</key><string>")+rect+
                "</string><key>textureRotated</key>"+rotated+"</dict></dict></dict></plist>";
        };
        auto entry=plistMarkerFrame(plist("{{32,965},{32,32}}"),"MaybeExist.png",{512,997});
        require(entry.status==FrameEntryStatus::Valid&&sameRect(entry.pixels,{32,965,32,32}),"installed XML PLIST supplies orange rectangle");
        require(plistMarkerFrame(plist("{{0,0},{32,32}}","<true/>"),"MaybeExist.png",{512,997}).status==FrameEntryStatus::Invalid,"rotated special frame rejected");
        require(plistMarkerFrame(plist("{{500,965},{32,32}}"),"MaybeExist.png",{512,997}).status==FrameEntryStatus::Invalid,"out-of-bounds frame rejected");
        require(plistMarkerFrame("bplist00", "MaybeExist.png", {512,997}).status==FrameEntryStatus::Binary,"binary plist uses documented layout, not XML guess");
        require(plistMarkerFrame("<plist/>", "MaybeExist.png", {512,997}).status==FrameEntryStatus::Missing,"missing special frame can use documented layout");
        std::cout<<"NeverExist portable core: "<<checks<<" assertions passed; 0 failed\n";
        return 0;
    } catch(const std::exception& e){std::cerr<<"FAILED after "<<checks<<" checks: "<<e.what()<<'\n';return 1;}
}
