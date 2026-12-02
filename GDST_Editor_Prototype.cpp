// NeverExist native integration, audited against the supplied 2.2091 executable.
// Despite the historical filename, this is NOT the old F5/Windows GUI prototype.
// Shared by the Geode mod and the standalone native build.
#include "native/GameABI.hpp"
#include "native/AtlasLayout.hpp"
#ifdef NE_GEODE
#include <Geode/loader/Mod.hpp>
#include "native/HookManifest.hpp"
#else
#include "native/HookEngine.hpp"
#endif
#include "native/Sha256.hpp"
#include "native/CloudCodec.hpp"
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <set>
#include <stdexcept>
#include <unordered_map>
#include <utility>
#include <vector>

namespace neverexist::native {
using Builder = void* (__fastcall*)(GameString*, std::uintptr_t, bool, void*, const Point*,
    void*, void*, float, float, float, const Point*, const char*, bool, int, void*);
using Callback = void (__fastcall*)(void*, void*);
using Visual = void (__fastcall*)(void*);
using Load = void (__fastcall*)(void*, const void*, const void*);
using Save = GameString* (__fastcall*)(void*, GameString*, void*);
using Destroy = void* (__fastcall*)(void*, unsigned);
using Build = void (__fastcall*)(void*, void*, void*);
using Character = std::uint64_t (__fastcall*)(void*, const Point*);
using IndexBuilder = void (__fastcall*)(void*, GameString*);
using Lookup = void* (__fastcall*)(void*, GameString*, bool, bool);
using PatternFlip = GameString* (__fastcall*)(GameString*, GameString*, bool, bool);
using BrowserPreview = void* (__fastcall*)(void*, void*, float);

inline Builder originalBuilder = nullptr;
inline Callback originalReference = nullptr;
inline Visual originalVisual = nullptr;
inline Load originalLoad = nullptr;
inline Save originalSave = nullptr;
inline Destroy originalSmartDestroy = nullptr, originalPopupDestroy = nullptr,
    originalTemplateDestroy = nullptr;
inline Build originalBuild = nullptr;
inline Character originalCharacter = nullptr;
inline IndexBuilder originalIndex = nullptr;
inline Lookup originalLookup = nullptr;
inline BrowserPreview originalPreview = nullptr;
inline PatternFlip originalFlip = nullptr;
using LevelSave = GameString* (__fastcall*)(void*,GameString*);
using EditorLoad = void (__fastcall*)(void*,GameString*);
inline LevelSave originalCloudSave=nullptr;
inline EditorLoad originalCloudLoad=nullptr;

struct PopupControls {
    void* checkbox=nullptr; void* label=nullptr;
    void* dash=nullptr; void* mixed=nullptr;
};
struct Appearance { Color color{255,255,255}; unsigned char opacity=255; bool active=false; };
struct AtlasFrame {
    void* texture=nullptr;
    void* frame=nullptr; // explicitly retained; process-lifetime cache
    Rect rectangle{};
    int variant=-1;
    Requirement mode=Requirement::NeverExist;
};
struct TemplateIndex {
    void* primary=nullptr;
    bool scanned=false;
    std::vector<std::string> negatives;
};
struct Runtime {
    StateStore states;
    std::unordered_map<void*,PopupControls> popups;
    std::unordered_map<void*,Appearance> appearances;
    std::unordered_map<void*,TemplateIndex> templates;
    std::vector<AtlasFrame> frames;
    std::set<std::string> warnings;
    std::filesystem::path resources;
    std::filesystem::path modulePath;
    HANDLE log=INVALID_HANDLE_VALUE;
};
// Kept alive until process termination. Hook callbacks must never outlive their
// state during DLL/static destruction. All Cocos work is on the native game path.
inline Runtime* runtime=nullptr;
inline std::atomic<bool> installed{false};
inline std::atomic<bool> lastExist{true};
inline std::atomic<int> lastRequirement{1};
inline std::atomic<unsigned> toggleCount{0};
inline std::atomic<unsigned> visualChanges{0};
inline std::atomic<unsigned> acceptedMatches{0};
inline std::atomic<unsigned> rejectedConstraints{0};
inline LONG startOnce=0;
inline thread_local unsigned buildDepth=0;
inline thread_local unsigned nativeLookupDepth=0;
inline thread_local bool buildingCheckbox=false;

void logf(const char* format, ...) noexcept {
    if(!runtime || runtime->log==INVALID_HANDLE_VALUE)return;
    char buffer[2048]{};
    va_list args;va_start(args,format);
    const int length=vsnprintf(buffer,sizeof(buffer)-3,format,args);va_end(args);
    if(length<0)return;
    const auto size=(std::min)(static_cast<std::size_t>(length),sizeof(buffer)-3);
    buffer[size]='\r';buffer[size+1]='\n';
    DWORD written=0;
    WriteFile(runtime->log,buffer,static_cast<DWORD>(size+2),&written,nullptr);
}
void warnOnce(const std::string& key,const char* message) {
    if(runtime->warnings.insert(key).second)logf("[ERROR] %s",message);
}
struct DepthScope {
    unsigned& value;
    explicit DepthScope(unsigned& v):value(v){++value;}
    ~DepthScope(){--value;}
};
struct BoolScope {
    bool& value;bool old;
    explicit BoolScope(bool& v):value(v),old(v){value=true;}
    ~BoolScope(){value=old;}
};
std::uintptr_t objectId(void* p) noexcept {return reinterpret_cast<std::uintptr_t>(p);}
bool exists(void* object) {return runtime->states.exists(objectId(object));}
Requirement modeOf(void* object) {return runtime->states.mode(objectId(object));}

std::vector<void*> selectedObjects(void* popup) {
    std::vector<void*> result;
    if(!isPopup(popup))return result;
    void* single=field<void*>(popup,kSingleOffset);
    if(single){if(isSmartObject(single))result.push_back(single);return result;}
    void* selection=field<void*>(popup,kSelectionOffset);
    if(!selection)return result;
    const unsigned count=api.arrayCount(selection);
    if(count>100000)throw std::runtime_error("Selection count is invalid");
    result.reserve(count);
    for(unsigned i=0;i<count;++i){void* obj=api.arrayAt(selection,i);if(isSmartObject(obj))result.push_back(obj);}
    return result;
}
std::optional<Requirement> selectionMode(const std::vector<void*>& objects) {
    if(objects.empty())return std::nullopt;
    const auto first=modeOf(objects.front());
    for(void* obj:objects)if(modeOf(obj)!=first)return std::nullopt;
    return first;
}
bool allExist(const std::vector<void*>& objects) {
    const auto mode=selectionMode(objects);
    return mode && *mode==Requirement::MustExist;
}
bool allReference(const std::vector<void*>& objects) {
    if(objects.empty())return false;
    for(void* obj:objects)if(!referenceOnly(obj))return false;
    return true;
}
void updateControls(void* popup,bool updateCheck=true) {
    const auto found=runtime->popups.find(popup);
    if(found==runtime->popups.end())return;
    const auto objects=selectedObjects(popup);
    const bool show=allReference(objects);
    const auto& ui=found->second;
    const auto mode=selectionMode(objects);
    if(ui.checkbox){api.visible(ui.checkbox,show);if(updateCheck)api.toggle(ui.checkbox,mode && *mode==Requirement::MustExist);}
    if(ui.label)api.visible(ui.label,show);
    if(ui.dash)api.visible(ui.dash,show && mode && *mode==Requirement::MaybeExist);
    if(ui.mixed)api.visible(ui.mixed,show && !mode);
    lastExist.store(mode && *mode!=Requirement::NeverExist,std::memory_order_relaxed);
    lastRequirement.store(mode?static_cast<int>(*mode):0,std::memory_order_relaxed);
}

void* makeCheckboxGlyph(void* checkbox,const char* glyph,float widthFraction) {
    if(!checkbox)return nullptr;
    void* label=api.labelCreate(glyph,"bigFont.fnt");
    if(!label)return nullptr;
    Size box{},letters{};
    if(!read(api.contentSize(checkbox),box) || !read(api.contentSize(label),letters) ||
       !std::isfinite(box.width) || !std::isfinite(box.height) ||
       !std::isfinite(letters.width) || !std::isfinite(letters.height) ||
       box.width<=0 || box.height<=0 || letters.width<=0 || letters.height<=0)return nullptr;
    const float scale=(std::min)(box.width*widthFraction/letters.width,box.height*0.85f/letters.height);
    if(!std::isfinite(scale) || scale<=0)return nullptr;
    const Point anchor{0.5f,0.5f},center{box.width*0.5f,box.height*0.5f};
    api.nodeAnchor(label,&anchor);api.nodeScale(label,scale);api.nodePosition(label,&center);
    api.visible(label,false);
    api.nodeAddZ(checkbox,label,20);
    return label;
}
std::optional<std::string> readPlist(const std::filesystem::path& path) {
    std::ifstream f(path,std::ios::binary|std::ios::ate);
    if(!f)return std::nullopt;
    const std::streamoff length=f.tellg();
    if(length<0 || length>8*1024*1024)return std::nullopt;
    std::string data(static_cast<std::size_t>(length),'\0');
    f.seekg(0);
    if(!data.empty() && !f.read(data.data(),static_cast<std::streamsize>(data.size())))return std::nullopt;
    return data;
}

ImageSize pngDimensions(const std::filesystem::path& file) {
    std::ifstream input(file,std::ios::binary);
    unsigned char h[24]{};
    if(!input.read(reinterpret_cast<char*>(h),sizeof(h)))return {};
    static constexpr unsigned char signature[8]={137,80,78,71,13,10,26,10};
    if(std::memcmp(h,signature,8)!=0 || std::memcmp(h+12,"IHDR",4)!=0)return {};
    const auto be=[](const unsigned char* p)->std::uint32_t{
        return (std::uint32_t(p[0])<<24)|(std::uint32_t(p[1])<<16)|(std::uint32_t(p[2])<<8)|p[3];};
    const ImageSize size{be(h+16),be(h+20)};
    if(!size.width || !size.height || size.width>32768 || size.height>32768)return {};
    return size;
}
const char* normalFrame(int id,bool reference) {
    static constexpr const char* names[3][2]={
        {"smartBlock01_001.png","smartBlock01b_001.png"},
        {"smartBlock02_001.png","smartBlock02b_001.png"},
        {"smartBlock03_001.png","smartBlock03b_001.png"}};
    if(id<0xb4f || id>0xb51)return nullptr;
    return names[id-0xb4f][reference?1:0];
}
AtlasFrame* resolveAtlasFrameForId(int markerId,Requirement mode=Requirement::NeverExist) {
    void* cache=api.frameCache();
    if(!cache)return nullptr;
    const char* referenceName=normalFrame(markerId,true);
    if(!referenceName)return nullptr;
    void* referenceFrame=api.frameByName(cache,referenceName);
    if(!referenceFrame){warnOnce("reference-frame","Native smart reference frame is absent from the game's cache");return nullptr;}
    void* texture=api.frameTexture(referenceFrame);
    if(!texture)return nullptr;
    for(auto& frame:runtime->frames)if(frame.texture==texture && frame.mode==mode)return &frame;

    // Use the ALREADY LOADED texture that actually renders the smart markers.
    // A sprite in a CCSpriteBatchNode cannot draw a different texture merely
    // because setDisplayFrame changed its UV rectangle.
    void* director=api.director();
    const float contentScale=director?api.contentScale(director):0.0f;
    void* whole=api.createFullTextureSprite(texture);
    Size dimensions{};
    if(!whole || !read(api.contentSize(whole),dimensions))return nullptr;
    const std::array<ImageSize,3> files{
        pngDimensions(runtime->resources/L"GJ_GameSheet02.png"),
        pngDimensions(runtime->resources/L"GJ_GameSheet02-hd.png"),
        pngDimensions(runtime->resources/L"GJ_GameSheet02-uhd.png")};
    auto region=atlasRegion(dimensions.width,dimensions.height,contentScale,files,mode);
    if(!region) {
        if(runtime->warnings.insert("atlas-size-mismatch").second)logf("[ATLAS ERROR] Loaded texture=%p size=%.2fx%.2f points, contentScale=%.3f; "
             "on-disk PNG sizes=%ux%u / %ux%u / %ux%u. No unique matching sheet; no guessed atlas used.",
             texture,dimensions.width,dimensions.height,contentScale,files[0].width,files[0].height,
             files[1].width,files[1].height,files[2].width,files[2].height);
        return nullptr;
    }
    static constexpr const wchar_t* plists[]={L"GJ_GameSheet02.plist",L"GJ_GameSheet02-hd.plist",L"GJ_GameSheet02-uhd.plist"};
    const char* frameName=markerFrameName(mode);
    const auto plist=readPlist(runtime->resources/plists[region->variant]);
    const char* source="documented corner layout";
    if(plist) {
        const auto entry=plistMarkerFrame(*plist,frameName,region->pixels);
        if(entry.status==FrameEntryStatus::Invalid) {
            warnOnce(std::string("plist-")+frameName,"Marker PLIST rectangle is invalid/rotated/out of bounds. State is kept; unrelated atlas pixels will not be applied.");
            return nullptr;
        }
        if(entry.status==FrameEntryStatus::Valid) {
            region->points={entry.pixels.x/contentScale,entry.pixels.y/contentScale,
                            entry.pixels.width/contentScale,entry.pixels.height/contentScale};
            source="installed PLIST entry";
        }
    }
    logf("[ATLAS SOURCE] %s: %s",frameName,source);
    // Construct a fresh, unrotated frame from the verified corner every time a
    // different GPU atlas is first encountered. Do not trust a stale/rotated
    // NeverExist cache entry, and do not reload or replace the batch's texture.
    // CCRect is passed BY REFERENCE; no nontrivial Cocos return-value ABI is guessed.
    void* crop=api.createTextureSprite(texture,&region->points);
    if(!crop){warnOnce("atlas-crop","CCSprite::createWithTexture(atlas, rect) returned null");return nullptr;}
    void* chosen=api.displayFrame(crop);
    if(!chosen || api.frameTexture(chosen)!=texture){warnOnce("frame-source","Constructed frame did not retain the intended atlas texture");return nullptr;}
    api.retain(chosen);
    runtime->frames.push_back({texture,chosen,region->points,region->variant,mode});
    static constexpr const char* suffixes[]={"normal","HD","UHD"};
    logf("[ATLAS READY] state=%s quality=%s texture=%p frame=%p rect=(%.3f,%.3f,%.3f,%.3f) points "
         "PNG=%ux%u scale=%.3f",requirementName(mode),suffixes[region->variant],texture,chosen,region->points.x,region->points.y,
         region->points.width,region->points.height,region->pixels.width,region->pixels.height,contentScale);
    return &runtime->frames.back();
}

AtlasFrame* resolveAtlasFrame(void* object) {
    return resolveAtlasFrameForId(field<int>(object,kIdOffset),modeOf(object));
}

// The existing Browser's pattern renderer constructs reference sprites in its
// own node tree. Reuse those sprites and its geometry rather than a new UI layer.
// Its second argument owns strings at +8/+40 and the native function destroys
// them, so snapshot the nine-byte rule BEFORE calling the original exactly once.
void* __fastcall previewHook(void* cell,void* ownedRecord,float opacity) {
    const auto bytes=patternBytes(static_cast<const GameString*>(at(ownedRecord,8)));
    void* sprites=originalPreview(cell,ownedRecord,opacity);
    if(!runtime || !sprites || !bytes)return sprites;
    const std::string_view pattern(bytes->data(),bytes->size());
    if(!specialPattern(pattern))return sprites;
    try {
        unsigned expected=0;
        const auto order=previewOrder(pattern,expected);
        if(api.arrayCount(sprites)!=expected) {
            warnOnce("browser-count","Browser preview array differs from verified native ordering; preview left unchanged.");
            return sprites;
        }
        unsigned changed=0;
        for(unsigned i=0;i<expected;++i) {
            const char c=pattern[order[i]];
            if(c!=kForbidden && c!=kMaybe)continue;
            auto* frame=resolveAtlasFrameForId(0xb4f,c==kMaybe?Requirement::MaybeExist:Requirement::NeverExist);
            if(!frame)continue;
            void* sprite=api.arrayAt(sprites,i);
            if(!sprite || textureOf(sprite)!=frame->texture)continue;
            auto set=virtualFunction<SetObject>(sprite,0x3f0);
            if(!set)continue;
            set(sprite,frame->frame);
            const Color white{255,255,255};
            colorOf(sprite,white);
            // Keep native Browser opacity (including disabled/selected states).
            ++changed;
        }
        logf("[BROWSER] constraint markers=%u rule=%.*s",changed,9,pattern.data());
    } catch(const std::exception& e){logf("[BROWSER ERROR] %s",e.what());}
      catch(...){logf("[BROWSER ERROR] unexpected C++ exception");}
    return sprites;
}

void restoreAppearance(void* object) {
    const auto it=runtime->appearances.find(object);
    if(it==runtime->appearances.end())return;
    if(it->second.active){colorOf(object,it->second.color);opacityOf(object,it->second.opacity);}
    runtime->appearances.erase(it);
}
bool applyRequirementVisual(void* object) {
    auto* replacement=resolveAtlasFrame(object);
    if(!replacement)return false;
    // CCSprite::getTexture is implemented for its CCTextureProtocol secondary
    // base (+0x158), NOT object+0. Calling it on object+0 read unrelated memory.
    // Do not call CCSpriteBatchNode::getTexture on an unadjusted batch pointer.
    // The current sprite's texture is the texture its batch must already use.
    void* currentTexture=textureOf(object);
    if(currentTexture!=replacement->texture) {
        warnOnce("sprite-atlas-mismatch","Current smart sprite does not use the resolved atlas. No batch/texture pointer was changed.");
        return false;
    }
    Rect before{};
    const bool already=textureOf(object)==replacement->texture &&
        read(api.textureRect(object),before) && sameRect(before,replacement->rectangle);
    if(!already)logf("[VISUAL APPLY] object=%p textureInterface=%p rgbaInterface=%p frame=%p",
        object,at(object,kTextureProtocolOffset),at(object,kRGBAOffset),replacement->frame);
    auto& appearance=runtime->appearances[object];
    if(!appearance.active) {
        if(!read(colorOf(object),appearance.color))appearance.color={255,255,255};
        appearance.opacity=opacityOf(object);
        appearance.active=true;
    }
    if(!already) {
        // Use the same virtual setDisplayFrame slot as native SmartGameObject's
        // update function, preserving the object's parent, transforms and batch.
        const auto setter=virtualFunction<SetObject>(object,0x3f0);
        if(!setter)return false;
        logf("[VISUAL FRAME] calling complete-object setDisplayFrame");
        setter(object,replacement->frame);
        logf("[VISUAL FRAME] applied");
    }
    if(!already)logf("[VISUAL COLOR] using verified RGBA secondary interface");
    const Color white{255,255,255};
    colorOf(object,white);
    opacityOf(object,255);
    if(!already)logf("[VISUAL COLOR] applied");
    Rect after{};
    if(textureOf(object)!=replacement->texture ||
       !read(api.textureRect(object),after) || !sameRect(after,replacement->rectangle)) {
        warnOnce("frame-verification","Game sprite did not accept the atlas frame/rectangle; state remains saved, rendering was not reported as successful.");
        return false;
    }
    // The native updater checks this cached name. Updating it prevents an
    // unchanged-name shortcut on restoration and makes subsequent native refresh
    // calls route through our hook instead of silently reverting the image.
    assignString(static_cast<GameString*>(at(object,kFrameNameOffset)),markerFrameName(modeOf(object)));
    if(!already) {
        visualChanges.fetch_add(1,std::memory_order_relaxed);
        logf("[TEXTURE APPLIED] object=%p id=%d state=%s sameAtlas=%p rect=(%.2f,%.2f,%.2f,%.2f)",
             object,field<int>(object,kIdOffset),requirementName(modeOf(object)),replacement->texture,after.x,after.y,after.width,after.height);
    }
    return true;
}
void __fastcall visualHook(void* object) {
    if(!runtime || !isSmartObject(object)){originalVisual(object);return;}
    try {
        if(referenceOnly(object) && modeOf(object)!=Requirement::MustExist) {
            if(applyRequirementVisual(object))return;
            restoreAppearance(object);
        } else restoreAppearance(object);
    } catch(const std::exception& e){logf("[VISUAL ERROR] %s",e.what());}
      catch(...){logf("[VISUAL ERROR] unexpected C++ exception");}
    // Exceptions in atlas discovery must not strand a previously saved tint.
    restoreAppearance(object);
    // This is the GAME's refresh path, not a remembered snapshot from a portal.
    // It selects the correct square/slope/reference sprite itself.
    originalVisual(object);
}

void __fastcall requiredCallback(void* owner,void* sender) {
    try {
        if(!isPopup(owner))return;
        auto objects=selectedObjects(owner);
        if(!allReference(objects))return;
        const auto current=selectionMode(objects);
        const auto next=current?nextRequirement(*current):Requirement::MustExist;
        for(void* object:objects)runtime->states.setMode(objectId(object),next);
        lastExist.store(next!=Requirement::NeverExist,std::memory_order_relaxed);
        lastRequirement.store(static_cast<int>(next),std::memory_order_relaxed);
        toggleCount.fetch_add(1,std::memory_order_relaxed);
        // Native activation calls our callback, then looks at +0x188 and runs
        // its on/off child. Prime the OPPOSITE of the intended final value so
        // that this automatic toggle leaves Required checked and both others
        // unchecked. The independent dash is unaffected by the native toggle.
        api.toggle(sender,next!=Requirement::MustExist);
        logf("[CHECKBOX] objects=%zu state=%s",objects.size(),requirementName(next));
        for(void* object:objects)visualHook(object);
        updateControls(owner,false);
    } catch(const std::exception& e){logf("[CHECKBOX ERROR] %s",e.what());}
      catch(...){logf("[CHECKBOX ERROR] unexpected C++ exception");}
}
void* __fastcall builderHook(GameString* label,std::uintptr_t callback,bool checked,void* menu,
    const Point* position,void* owner,void* container,float checkboxScale,float textScale,
    float maxWidth,const Point* offset,const char* font,bool above,int tag,void* outputNodes) {
    const bool ours=!buildingCheckbox && callback==gameBase+0x5ed360 && isPopup(owner) && position;
    if(!ours)return originalBuilder(label,callback,checked,menu,position,owner,container,
                                     checkboxScale,textScale,maxWidth,offset,font,above,tag,outputNodes);
    Point left=*position;left.x-=72.0f;
    // Keep the native return value and ABI intact for every original caller.
    void* referenceControl=originalBuilder(label,callback,checked,menu,&left,owner,container,
        checkboxScale,textScale,maxWidth,offset,font,above,tag,outputNodes);
    try {
        BoolScope recursionGuard(buildingCheckbox);
        auto objects=selectedObjects(owner);
        if(objects.empty())return referenceControl;
        NativeString newLabel("A block has to be here");
        Point right=*position;right.x+=62.0f;
        void* nodes=api.arrayCreate();
        if(!nodes)return referenceControl;
        void* checkbox=originalBuilder(newLabel.releaseToGame(),reinterpret_cast<std::uintptr_t>(&requiredCallback),
            allExist(objects),menu,&right,owner,container,checkboxScale,textScale,112.0f,
            offset,font,false,0,nodes);
        void* text=api.arrayCount(nodes)>=2?api.arrayAt(nodes,1):nullptr;
        void* dash=makeCheckboxGlyph(checkbox,"-",0.60f);
        void* mixed=makeCheckboxGlyph(checkbox,"?",0.50f);
        runtime->popups[owner]={checkbox,text,dash,mixed};
        if(!dash)warnOnce("dash-ui","Native checkbox dash could not be created; see build/API validation.");
        updateControls(owner);
        const auto mode=selectionMode(objects);
        logf("[POPUP] native controls ready; selection=%zu, referenceOnly=%d, state=%s, dash=%d",
            objects.size(),allReference(objects)?1:0,mode?requirementName(*mode):"Mixed",dash?1:0);
    } catch(const std::exception& e){logf("[POPUP ERROR] %s",e.what());}
      catch(...){logf("[POPUP ERROR] unexpected C++ exception");}
    return referenceControl;
}
void __fastcall referenceHook(void* owner,void* sender) {
    originalReference(owner,sender);
    try {
        for(void* object:selectedObjects(owner)) {
            // Disabling Reference Only returns the marker to ordinary mode.
            if(!referenceOnly(object))runtime->states.set(objectId(object),true);
            visualHook(object);
        }
        updateControls(owner);
    } catch(const std::exception& e){logf("[REFERENCE ERROR] %s",e.what());}
      catch(...){logf("[REFERENCE ERROR] unexpected C++ exception");}
}
void* __fastcall popupDestroyHook(void* object,unsigned flags) {
    if(runtime)runtime->popups.erase(object); // before native children are released
    return originalPopupDestroy(object,flags);
}
void* __fastcall smartDestroyHook(void* object,unsigned flags) {
    if(runtime){runtime->states.forget(objectId(object));runtime->appearances.erase(object);}
    return originalSmartDestroy(object,flags);
}

Requirement serializedMode(const void* values,const void* presence) {
    const auto entries=field<std::uintptr_t>(values,0);
    const auto entriesEnd=field<std::uintptr_t>(values,sizeof(void*));
    const auto flags=field<std::uintptr_t>(presence,0);
    const auto flagsEnd=field<std::uintptr_t>(presence,sizeof(void*));
    constexpr std::size_t key=157;
    if(!entries || !flags || entriesEnd<entries || flagsEnd<flags ||
       entriesEnd-entries<(key+1)*sizeof(GameString) || flagsEnd-flags<(key+1)*sizeof(std::uintptr_t))return Requirement::MustExist;
    if(field<std::uintptr_t>(reinterpret_cast<void*>(flags),key*sizeof(std::uintptr_t))==0)return Requirement::MustExist;
    const auto value=stringValue(reinterpret_cast<const GameString*>(entries+key*sizeof(GameString)),64);
    return value && *value=="3"?Requirement::MaybeExist:value && *value=="2"?Requirement::NeverExist:Requirement::MustExist;
}
void __fastcall loadHook(void* object,const void* values,const void* presence) {
    try {
        if(isSmartObject(object))runtime->states.setMode(objectId(object),serializedMode(values,presence));
    } catch(...){logf("[LOAD ERROR] Could not decode NeverExist property 157");}
    // Native load writes Reference Only and invokes our SmartVisual hook.
    originalLoad(object,values,presence);
}
GameString* __fastcall saveHook(void* object,GameString* result,void* context) {
    GameString* out=originalSave(object,result,context);
    try {
        if(isSmartObject(object) && referenceOnly(object) && modeOf(object)!=Requirement::MustExist) {
            const auto original=stringValue(out);
            if(original)assignString(out,saveRequirement(*original,modeOf(object)));
            else logf("[SAVE ERROR] Native serialized object string is invalid");
        }
    } catch(const std::exception& e){logf("[SAVE ERROR] %s",e.what());}
      catch(...){logf("[SAVE ERROR] unexpected C++ exception");}
    return out;
}

// Native template generation is reused, including output serialization and the
// user's selected design. Only the neighborhood character for an explicit
// NeverExist/MaybeExist reference becomes '!'/'?'. Unmarked positions remain '0'.
void __fastcall buildHook(void* editor,void* smartTemplate,void* objects) {
    DepthScope scope(buildDepth);
    if(runtime && smartTemplate)runtime->templates.erase(smartTemplate);
    originalBuild(editor,smartTemplate,objects);
}
std::uint64_t __fastcall characterHook(void* object,const Point* direction) {
    if(runtime && referenceOnly(object) && modeOf(object)!=Requirement::MustExist) {
        if(!buildDepth)return '0';
        return modeOf(object)==Requirement::MaybeExist?kMaybe:kForbidden;
    }
    return originalCharacter(object,direction);
}
// Vanilla character flipping has no cases for ! or ?. Its default does not
// preserve those symbols. Feed only valid native characters into it, transform
// separate binary masks with the SAME native positional mapping, then restore
// the two symbols in the returned native string. This also preserves slopes.
GameString* __fastcall flipHook(GameString* result,GameString* owned,bool x,bool y) {
    const auto source=patternBytes(owned);
    if(!source || !specialPattern(std::string_view(source->data(),9)))return originalFlip(result,owned,x,y);
    auto normalized=*source;
    for(char& c:normalized)if(c==kForbidden || c==kMaybe)c='0';
    assignString(owned,std::string_view(normalized.data(),9));
    GameString* out=originalFlip(result,owned,x,y); // consumes owned exactly once
    auto changed=patternBytes(out);
    if(!changed)return out;
    for(const char symbol:{kForbidden,kMaybe}) {
        if(std::find(source->begin(),source->end(),symbol)==source->end())continue;
        std::array<char,9> mask{};
        for(std::size_t i=0;i<9;++i)mask[i]=(*source)[i]==symbol?'1':'0';
        NativeString input(std::string_view(mask.data(),9)),transformed;
        originalFlip(transformed.get(),input.releaseToGame(),x,y);
        const auto bits=patternBytes(transformed.get());
        if(!bits)continue; // native nine-character result is verified by tests
        for(std::size_t i=0;i<9;++i)if((*bits)[i]=='1')(*changed)[i]=symbol;
    }
    assignString(out,std::string_view(changed->data(),9));
    return out;
}
TemplateIndex& getIndex(void* owner) {
    const auto primary=field<void*>(owner,0x38);
    auto& index=runtime->templates[owner];
    if(index.primary!=primary){index={};index.primary=primary;}
    if(!index.scanned && primary) {
        if(void* keys=api.dictionaryKeys(primary)) {
            const auto count=api.arrayCount(keys);
            if(count>100000)throw std::runtime_error("Template dictionary is unreasonably large");
            for(unsigned i=0;i<count;++i) {
                void* keyObject=api.arrayAt(keys,i);
                const char* name=keyObject?api.cString(keyObject):nullptr;
                // The native keys are NUL-terminated CCStrings. A valid pattern
                // is exactly nine bytes, so never scan an unbounded C string.
                char key[10]{};
                if(name && safeCopy(key,name,sizeof(key)) && key[9]=='\0') {
                    std::string candidate(key,9);
                    if(validPattern(candidate,true) && specialPattern(candidate))
                        index.negatives.push_back(std::move(candidate));
                }
            }
        }
        std::sort(index.negatives.begin(),index.negatives.end());
        index.negatives.erase(std::unique(index.negatives.begin(),index.negatives.end()),index.negatives.end());
        index.scanned=true;
    }
    return index;
}
void __fastcall indexHook(void* owner,GameString* pattern) {
    const auto bytes=patternBytes(pattern);
    const std::string_view value=bytes?std::string_view(bytes->data(),bytes->size()):std::string_view{};
    if(bytes && specialPattern(value)) {
        // Never let vanilla occupancy simplification turn '!' into occupied '1'
        // and register incorrect keys in fallback dictionaries. '?' is kept out too.
        if(runtime && validPattern(value,true)) {
            try {
                auto& index=runtime->templates[owner];
                const auto primary=field<void*>(owner,0x38);
                if(index.primary!=primary){index={};index.primary=primary;}
                if(std::find(index.negatives.begin(),index.negatives.end(),value)==index.negatives.end())
                    index.negatives.emplace_back(value);
                logf("[TEMPLATE RULE] registered %.*s (!=empty, ?=either; all constraints checked)",9,value.data());
            } catch(...){logf("[INDEX ERROR] Could not cache negative rule; dictionary scan remains available");}
        }
        api.destroy(pattern); // same ownership contract as originalIndex
        return;
    }
    originalIndex(owner,pattern);
}
struct MatchChoice { std::string key; int stage=99; int specificity=-1; };
std::optional<MatchChoice> chooseNegative(void* owner,std::string_view actual,bool exactOnly) {
    auto& index=getIndex(owner);
    if(!index.primary || index.negatives.empty())return std::nullopt;
    std::optional<MatchChoice> best;
    for(const auto& key:index.negatives) {
        const auto plan=prepareConstraints(key,actual);
        if(!plan){rejectedConstraints.fetch_add(1,std::memory_order_relaxed);continue;}
        NativeString lookupKey(key);
        void* candidates=api.dictionaryGet(index.primary,lookupKey.get());
        if(!candidates || api.arrayCount(candidates)==0)continue; // removed/stale key
        const int stage=matchStage(*plan,actual,exactOnly,[](std::string_view p,int s){return transform(p,s);});
        if(stage<0)continue;
        if(!best || stage<best->stage || (stage==best->stage && plan->specificity>best->specificity) ||
           (stage==best->stage && plan->specificity==best->specificity && key<best->key))
            best=MatchChoice{key,stage,plan->specificity};
    }
    return best;
}
// A nested native lookup may use a simplified key or a stale alias. Keep the
// ORIGINAL occupancy for that orientation until the entire lookup finishes.
struct RawLookupContext {
    void* owner=nullptr;
    std::array<char,9> cells{};
    bool known=false;
    bool allowNegative=false;
};
inline thread_local const RawLookupContext* rawLookupContext=nullptr;
struct RawLookupScope {
    const RawLookupContext* previous=rawLookupContext;
    RawLookupContext value{};
    RawLookupScope(void* owner,std::string_view query,bool extended) {
        if(previous && previous->owner==owner && nativeLookupDepth) return;
        value.owner=owner;
        value.known=validPattern(query,false);
        value.allowNegative=value.known && !extended;
        if(value.known)std::copy_n(query.data(),9,value.cells.data());
        rawLookupContext=&value;
    }
    ~RawLookupScope(){rawLookupContext=previous;}
};
// Native candidate pattern is the GameString at +0x38, written by
// FUN_1401b5860. Check it even when VANILLA supplied the result; an alias or
// normalized dictionary key is not permission to discard a negative cell.
void* validateCandidateResult(void* owner,void* candidate) {
    if(!candidate || !runtime)return candidate;
    const auto rule=patternBytes(static_cast<const GameString*>(at(candidate,0x38)));
    if(!rule)return candidate; // not a readable nine-cell negative rule
    const std::string_view key(rule->data(),rule->size());
    if(!specialPattern(key))return candidate;
    const auto* context=rawLookupContext;
    if(!context || context->owner!=owner || !context->allowNegative ||
       !prepareConstraints(key,std::string_view(context->cells.data(),9))) {
        const auto rejected=rejectedConstraints.fetch_add(1,std::memory_order_relaxed);
        if(rejected<32)logf("[ALL-EMPTY REJECT] candidate=%.*s: full raw occupancy fails",9,key.data());
        return nullptr;
    }
    return candidate;
}
void* weightedChoice(void* owner,const MatchChoice& choice) {
    const auto* context=rawLookupContext;
    if(!context || context->owner!=owner || !context->allowNegative ||
       !prepareConstraints(choice.key,std::string_view(context->cells.data(),9)))
        return nullptr;
    NativeString key(choice.key);
    void* result=validateCandidateResult(owner,api.weighted(owner,key.releaseToGame()));
    if(result)acceptedMatches.fetch_add(1,std::memory_order_relaxed);
    return result;
}
void* callOriginalLookup(void* owner,std::string_view actual,bool exactOnly,bool extended) {
    NativeString input(actual);
    DepthScope scope(nativeLookupDepth);
    return validateCandidateResult(owner,originalLookup(owner,input.releaseToGame(),exactOnly,extended));
}
void* __fastcall lookupHook(void* owner,GameString* ownedQuery,bool exactOnly,bool extended) {
    const auto bytes=patternBytes(ownedQuery);
    const std::string_view query=bytes?std::string_view(bytes->data(),bytes->size()):std::string_view{};
    RawLookupScope rawScope(owner,query,extended);
    // Never let native exact aliases directly resolve '!'/ '?' constraint queries.
    if(bytes && specialPattern(query)) {
        api.destroy(ownedQuery);return nullptr;
    }
    if(!runtime || nativeLookupDepth || !bytes || !validPattern(query,false) || extended) {
        DepthScope passThrough(nativeLookupDepth);
        return validateCandidateResult(owner,originalLookup(owner,ownedQuery,exactOnly,extended));
    }
    try {
        auto& index=getIndex(owner);
        if(index.negatives.empty()) {
            DepthScope passThrough(nativeLookupDepth);
            return validateCandidateResult(owner,originalLookup(owner,ownedQuery,exactOnly,extended));
        }
        void* result=callOriginalLookup(owner,query,true,false);
        if(!result) {
            if(const auto candidate=chooseNegative(owner,query,true))result=weightedChoice(owner,*candidate);
        }
        if(!result && !exactOnly) {
            result=callOriginalLookup(owner,query,false,false);
            if(!result) {
                if(const auto candidate=chooseNegative(owner,query,false))result=weightedChoice(owner,*candidate);
            }
        }
        result=validateCandidateResult(owner,result);
        api.destroy(ownedQuery);
        return result;
    } catch(const std::exception& e){logf("[MATCH ERROR] %s",e.what());}
      catch(...){logf("[MATCH ERROR] unexpected C++ exception");}
    DepthScope scope(nativeLookupDepth);
    return validateCandidateResult(owner,originalLookup(owner,ownedQuery,exactOnly,extended));
}
void* __fastcall templateDestroyHook(void* object,unsigned flags) {
    if(runtime)runtime->templates.erase(object);
    return originalTemplateDestroy(object,flags);
}

// Level export/save/autosave serializes here BEFORE native compression.
// Only the outgoing string changes: live markers and editor undo records do not.
GameString* __fastcall cloudSaveHook(void* editor,GameString* output) {
    GameString* result=originalCloudSave(editor,output);
    try {
        const auto text=stringValue(result,cloud::kMaxBytes);
        if(!text){logf("[CLOUD SAVE ERROR] invalid/oversize level string; original preserved");return result;}
        const auto encoded=cloud::encode(*text);
        if(encoded.status==cloud::Status::Encoded) {
            assignString(result,encoded.text);
            logf("[CLOUD ENCODE] Never=%zu Maybe=%zu headers=%zu groups=%d/%d bytes=%zu",
                encoded.neverCount,encoded.maybeCount,encoded.headers,
                encoded.neverGroup,encoded.maybeGroup,encoded.text.size());
        } else if(encoded.status==cloud::Status::Rejected) {
            logf("[CLOUD SAVE REJECTED] %s. Original native level saved; NOT portable.",encoded.detail.c_str());
            const auto key=std::string("cloud-save:")+encoded.detail;
            if(runtime && runtime->warnings.insert(key).second)
                MessageBoxA(nullptr,encoded.detail.c_str(),"NeverExist: cloud encoding skipped (local state preserved)",MB_OK|MB_ICONERROR);
        }
    }catch(const std::exception& e){logf("[CLOUD SAVE ERROR] %s; original preserved unless assignment completed",e.what());}
     catch(...){logf("[CLOUD SAVE ERROR] unexpected C++ exception");}
    return result;
}
// This input is a BORROWED mutable GameString. Native loader clears it but the
// caller owns its storage. Never destroy it, or pass a DLL std::string as a game object.
void __fastcall cloudLoadHook(void* editor,GameString* input) {
    try {
        const auto text=stringValue(input,cloud::kMaxBytes);
        if(text) {
            const auto decoded=cloud::decode(*text);
            if(decoded.status==cloud::Status::Decoded) {
                assignString(input,decoded.text);
                logf("[CLOUD DECODE] Never=%zu Maybe=%zu headers=%zu; original positions retained",
                    decoded.neverCount,decoded.maybeCount,decoded.headers);
            } else if(decoded.status==cloud::Status::Rejected) {
                logf("[CLOUD LOAD REJECTED] %s; carriers left as ordinary objects",decoded.detail.c_str());
                const auto key=std::string("cloud-load:")+decoded.detail;
                if(runtime && runtime->warnings.insert(key).second)
                    MessageBoxA(nullptr,decoded.detail.c_str(),"NeverExist: invalid cloud header (level left unchanged)",MB_OK|MB_ICONERROR);
            }
        } else logf("[CLOUD LOAD] invalid/oversize string; native loader receives original input");
    }catch(const std::exception& e){logf("[CLOUD LOAD ERROR] %s",e.what());}
     catch(...){logf("[CLOUD LOAD ERROR] unexpected C++ exception");}
    originalCloudLoad(editor,input);
}

std::filesystem::path moduleFile(HMODULE module) {
    std::vector<wchar_t> path(32768);
    const auto count=GetModuleFileNameW(module,path.data(),static_cast<DWORD>(path.size()));
    if(!count || count>=path.size())throw std::runtime_error("GetModuleFileNameW failed");
    return std::filesystem::path(std::wstring(path.data(),count));
}
bool verifyExecutable(const std::filesystem::path& path) {
    IMAGE_DOS_HEADER dos{};IMAGE_NT_HEADERS64 nt{};
    if(!read(reinterpret_cast<void*>(gameBase),dos) || dos.e_magic!=IMAGE_DOS_SIGNATURE ||
       dos.e_lfanew<=0 || dos.e_lfanew>0x100000 ||
       !read(reinterpret_cast<void*>(gameBase+static_cast<unsigned>(dos.e_lfanew)),nt) ||
       nt.Signature!=IMAGE_NT_SIGNATURE || nt.FileHeader.Machine!=IMAGE_FILE_MACHINE_AMD64 ||
       nt.OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
       nt.OptionalHeader.SizeOfImage!=kImageSize || nt.FileHeader.TimeDateStamp!=kTimestamp) {
        logf("[FATAL] Executable PE identity does not match the audited build");return false;
    }
    std::ifstream input(path,std::ios::binary);
    if(!input){logf("[FATAL] Cannot open the executable for SHA-256 verification");return false;}
    Sha256 sha;std::array<char,65536> buffer{};
    while(input){input.read(buffer.data(),buffer.size());const auto n=input.gcount();if(n>0)sha.update(buffer.data(),static_cast<std::size_t>(n));}
    if(input.bad()){logf("[FATAL] Error reading the executable");return false;}
    const auto actual=sha.finish();
    logf("[IDENTITY] EXE SHA256=%s",actual.c_str());
    if(actual!=kExeSha256){logf("[FATAL] Unsupported executable. No hook addresses will be guessed.");return false;}
    return true;
}
#ifdef NE_GEODE
void installGeodeHooks() {
    auto* mod = geode::Mod::get();
    std::array<std::shared_ptr<geode::Hook>, kHookCount> hooks;
    const auto add = [&]<class Fn>(unsigned i, Fn detour, Fn& original) {
        const auto& spec = kHookSpecs[i];
        auto* address = reinterpret_cast<void*>(gameBase + spec.rva);
        original = reinterpret_cast<Fn>(address);
        hooks[i] = geode::Hook::create(address, detour, spec.name, tulip::hook::TulipConvention::Default);
        hooks[i]->setAutoEnable(false);
    };
    add(0, &builderHook, originalBuilder);
    add(1, &referenceHook, originalReference);
    add(2, &visualHook, originalVisual);
    add(3, &loadHook, originalLoad);
    add(4, &saveHook, originalSave);
    add(5, &smartDestroyHook, originalSmartDestroy);
    add(6, &popupDestroyHook, originalPopupDestroy);
    add(7, &buildHook, originalBuild);
    add(8, &characterHook, originalCharacter);
    add(9, &indexHook, originalIndex);
    add(10, &lookupHook, originalLookup);
    add(11, &templateDestroyHook, originalTemplateDestroy);
    add(12, &previewHook, originalPreview);
    add(13, &flipHook, originalFlip);
    add(14, &cloudSaveHook, originalCloudSave);
    add(15, &cloudLoadHook, originalCloudLoad);

    std::size_t claimed = 0;
    std::size_t enabled = 0;
    try {
        for (auto& hook : hooks) {
            auto result = mod->claimHook(hook);
            if (!result) throw std::runtime_error(result.unwrapErr());
            ++claimed;
        }
        for (auto& hook : hooks) {
            auto result = hook->enable();
            if (!result) throw std::runtime_error(std::string(hook->getDisplayName()) + ": " + result.unwrapErr().toString());
            ++enabled;
        }
    } catch (...) {
        while (enabled) {
            auto result = hooks[--enabled]->disable();
            if (!result) logf("[HOOK ROLLBACK ERROR] %s", fmt::format("{}", result.unwrapErr()).c_str());
        }
        while (claimed) {
            auto result = mod->disownHook(hooks[--claimed].get());
            if (!result) logf("[HOOK ROLLBACK ERROR] %s", fmt::format("{}", result.unwrapErr()).c_str());
        }
        throw;
    }
    for (auto& hook : hooks) hook->setAutoEnable(true);
}
#endif

DWORD WINAPI initialize(LPVOID) {
    try {
        const auto game=moduleFile(nullptr);
        HMODULE self=nullptr;
#ifdef NE_GEODE
        constexpr DWORD moduleFlags = GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                      GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT;
#else
        if(_wcsicmp(game.filename().wstring().c_str(),L"GeometryDash.exe")!=0)return 0;
        constexpr DWORD moduleFlags = GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN;
#endif
        if(!GetModuleHandleExW(moduleFlags,reinterpret_cast<LPCWSTR>(&initialize),&self))return 0;
        runtime=new Runtime;
        runtime->modulePath=moduleFile(self);
        runtime->resources=game.parent_path()/L"Resources";
#ifdef NE_GEODE
        const std::filesystem::path logDir(geode::Mod::get()->getSaveDir().native());
        std::filesystem::create_directories(logDir);
#else
        const auto logDir=runtime->modulePath.parent_path();
#endif
        const auto logPath=logDir/L"GDST_Runtime.log";
        runtime->log=CreateFileW(logPath.wstring().c_str(),FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE,
            nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        logf("\n[START] %s | compiled %s %s",kBuild.data(),__DATE__,__TIME__);
        logf("[MODULE] %ls",runtime->modulePath.wstring().c_str());
        logf("[RESOURCES] %ls",runtime->resources.wstring().c_str());
        gameBase=reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
        if(!verifyExecutable(game))throw std::runtime_error("GeometryDash.exe does not match the audited binary. See GDST_Runtime.log.");
        if(!api.bind())throw std::runtime_error("A verified Cocos import is unavailable. No hooks were installed.");
#ifdef NE_GEODE
        installGeodeHooks();
#else
        std::array<HookBinding,kHookCount> bindings{{
            {reinterpret_cast<void*>(&builderHook)}, {reinterpret_cast<void*>(&referenceHook)},
            {reinterpret_cast<void*>(&visualHook)}, {reinterpret_cast<void*>(&loadHook)},
            {reinterpret_cast<void*>(&saveHook)}, {reinterpret_cast<void*>(&smartDestroyHook)},
            {reinterpret_cast<void*>(&popupDestroyHook)}, {reinterpret_cast<void*>(&buildHook)},
            {reinterpret_cast<void*>(&characterHook)}, {reinterpret_cast<void*>(&indexHook)},
            {reinterpret_cast<void*>(&lookupHook)}, {reinterpret_cast<void*>(&templateDestroyHook)},
            {reinterpret_cast<void*>(&previewHook)}, {reinterpret_cast<void*>(&flipHook)},
            {reinterpret_cast<void*>(&cloudSaveHook)}, {reinterpret_cast<void*>(&cloudLoadHook)}}};
        std::string error;
        if(!prepareHooks(bindings,error))throw std::runtime_error(error);
        originalBuilder=reinterpret_cast<Builder>(bindings[0].original);
        originalReference=reinterpret_cast<Callback>(bindings[1].original);
        originalVisual=reinterpret_cast<Visual>(bindings[2].original);
        originalLoad=reinterpret_cast<Load>(bindings[3].original);
        originalSave=reinterpret_cast<Save>(bindings[4].original);
        originalSmartDestroy=reinterpret_cast<Destroy>(bindings[5].original);
        originalPopupDestroy=reinterpret_cast<Destroy>(bindings[6].original);
        originalBuild=reinterpret_cast<Build>(bindings[7].original);
        originalCharacter=reinterpret_cast<Character>(bindings[8].original);
        originalIndex=reinterpret_cast<IndexBuilder>(bindings[9].original);
        originalLookup=reinterpret_cast<Lookup>(bindings[10].original);
        originalTemplateDestroy=reinterpret_cast<Destroy>(bindings[11].original);
        originalPreview=reinterpret_cast<BrowserPreview>(bindings[12].original);
        originalFlip=reinterpret_cast<PatternFlip>(bindings[13].original);
        originalCloudSave=reinterpret_cast<LevelSave>(bindings[14].original);
        originalCloudLoad=reinterpret_cast<EditorLoad>(bindings[15].original);
        if(!activateHooks(bindings,error))throw std::runtime_error(error);
        if(!error.empty())logf("[PROTECTION WARNING] %s",error.c_str());
#endif
        installed.store(true,std::memory_order_release);
        logf("[READY] %u native hooks installed. Per-object state, same-atlas visuals, property 157 persistence, NeverExist AND constraints, MaybeExist wildcard matching, tri-state controls, Browser previews and cloud header transport enabled. F5 disabled.",kHookCount);
        for(const auto& spec:kHookSpecs)logf("[HOOK] %s RVA=0x%X",spec.name,spec.rva);
    } catch(const std::exception& e) {
        logf("[INITIALIZATION FAILED] %s",e.what());
#ifndef NE_GEODE
        MessageBoxA(nullptr,e.what(),"NeverExist initialization failed",MB_OK|MB_ICONERROR);
#endif
    } catch(...) {logf("[INITIALIZATION FAILED] unexpected C++ exception");}
    return 0;
}
} // namespace neverexist::native

extern "C" void GDST_StartNativeTextTest() {
    using namespace neverexist::native;
    if(InterlockedCompareExchange(&startOnce,1,0)!=0)return;
#ifdef NE_GEODE
    initialize(nullptr);
#else
    HANDLE thread=CreateThread(nullptr,0,initialize,nullptr,0,nullptr);
    if(thread)CloseHandle(thread);
#endif
}
extern "C" __declspec(dllexport) int __cdecl GDST_GetExist() {
    return neverexist::native::lastExist.load(std::memory_order_relaxed)?1:0;
}
extern "C" __declspec(dllexport) int __cdecl GDST_GetRequirement() {return neverexist::native::lastRequirement.load();}
extern "C" __declspec(dllexport) unsigned __cdecl GDST_GetExistToggleCount() {
    return neverexist::native::toggleCount.load(std::memory_order_relaxed);
}
extern "C" __declspec(dllexport) unsigned __cdecl GDST_NativeHooksInstalled() {
    return neverexist::native::installed.load(std::memory_order_acquire)?neverexist::native::kHookCount:0;
}
extern "C" __declspec(dllexport) const char* __cdecl GDST_BuildIdentifier() {
    return neverexist::kBuild.data();
}
extern "C" __declspec(dllexport) unsigned __cdecl GDST_ConfirmedVisualChanges() {
    return neverexist::native::visualChanges.load(std::memory_order_relaxed);
}
extern "C" __declspec(dllexport) unsigned __cdecl GDST_AcceptedNeverExistMatches() {
    return neverexist::native::acceptedMatches.load(std::memory_order_relaxed);
}
