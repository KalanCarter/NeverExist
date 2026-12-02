// Linux-only verification harness. Executes selected x64 routines from the
// supplied PE image using ms_abi, with mocked Cocos objects (NOT a renderer).
// No game binary is redistributed. See verification/REPORT.md.
#include <sys/mman.h>
#include <fcntl.h>
#include <unistd.h>
#include <csignal>
#include <ucontext.h>
#include <map>
#include <memory>
#include <cassert>
#include <cstdlib>
#include <iostream>
#include "../GDST_Editor_Prototype.cpp"
namespace ne=neverexist;
namespace nn=neverexist::native;
#define MS __attribute__((ms_abi))
extern "C" SIZE_T VirtualQuery(LPCVOID p,MEMORY_BASIC_INFORMATION* r,SIZE_T){if(!p)return 0;r->State=MEM_COMMIT;r->Protect=PAGE_EXECUTE_READ;return sizeof(*r);}
extern "C" BOOL WriteFile(HANDLE,LPCVOID,DWORD n,DWORD*out,LPVOID){if(out)*out=n;return TRUE;}
extern "C" {
MS int ai(const char*p){return atoi(p);}
MS int rn(){return rand()&32767;}
MS void* mv(void*a,const void*b,size_t c){return memmove(a,b,c);} MS void* cp(void*a,const void*b,size_t c){return memcpy(a,b,c);} MS void* st(void*a,int b,size_t c){return memset(a,b,c);} MS int mc(const void*a,const void*b,size_t c){return memcmp(a,b,c);} MS int nc(const char*a,const char*b,size_t c){return strncmp(a,b,c);} MS int sc(const char*a,const char*b){return strcmp(a,b);} MS void fr(void*a){free(a);} MS void* al(size_t a){return malloc(a);} MS void* re(void*a,size_t b){return realloc(a,b);}
}
static size_t assertions=0;
void check(bool b,const char* what){++assertions;if(!b)throw std::runtime_error(what);}
struct Texture {nn::Size size;};
struct Frame {Texture* texture;ne::Rect rect;};
struct Node {alignas(16) unsigned char bytes[0x600]{};Frame* frame=nullptr;Texture* batch=nullptr;nn::Size size{};nn::Color color{90,130,210};unsigned char opacity=120;bool visible=true; std::vector<void*> children;nn::Point position{},anchor{};float nodeScale=1;};
struct Array {std::vector<void*> items;};
struct Dict {std::map<std::string,void*> values;};
struct Key {std::string text;};
std::vector<std::unique_ptr<Node>> nodes;
std::vector<std::unique_ptr<Frame>> frames;
std::vector<std::unique_ptr<Array>> arrays;
std::vector<std::unique_ptr<Key>> keys;
std::map<std::string,Frame*> cachedFrames;
Texture texture{{512,1024}};
float activeScale=2;
Node* newNode(){nodes.push_back(std::make_unique<Node>());return nodes.back().get();}
Frame* newFrame(Texture*t,ne::Rect r){frames.push_back(std::make_unique<Frame>(Frame{t,r}));return frames.back().get();}
void put(void*obj,size_t off,auto value){memcpy(static_cast<unsigned char*>(obj)+off,&value,sizeof(value));}
MS void* shared(){return &cachedFrames;}
MS void* frameName(void*,const char*s){auto it=cachedFrames.find(s);return it==cachedFrames.end()?nullptr:it->second;}
MS void* frameTexture(void*p){return static_cast<Frame*>(p)->texture;}
Node* interfaceNode(void* p,size_t offset) {
 auto* base=reinterpret_cast<Node*>(static_cast<unsigned char*>(p)-offset);
 const bool valid=std::any_of(nodes.begin(),nodes.end(),[&](auto& n){return n.get()==base;});
 check(valid,"native method received the correct secondary-interface this pointer");
 return base;
}
MS void* spriteTexture(void*p){return interfaceNode(p,nn::kTextureProtocolOffset)->frame->texture;}
MS void* batch(void*p){return static_cast<Node*>(p)->batch;}
MS void* batchTexture(void*p){return p;}
MS void* display(void*p){return static_cast<Node*>(p)->frame;}
MS void setFrame(void*p,void*f){auto*n=static_cast<Node*>(p);n->frame=static_cast<Frame*>(f);n->size={n->frame->rect.width,n->frame->rect.height};}
MS void* crop(void*t,const ne::Rect*r){auto*n=newNode();n->frame=newFrame(static_cast<Texture*>(t),*r);n->size={r->width,r->height};return n;}
MS void* whole(void*t){auto*tex=static_cast<Texture*>(t);ne::Rect r{0,0,tex->size.width,tex->size.height};return crop(t,&r);}
MS void* fromFrame(void*f){auto*n=newNode();setFrame(n,f);return n;}
MS const ne::Rect* rect(void*p){return &static_cast<Node*>(p)->frame->rect;}
MS const nn::Size* size(const void*p){return &static_cast<const Node*>(p)->size;}
MS float scale(void*){return activeScale;}
MS void* arr(){arrays.push_back(std::make_unique<Array>());return arrays.back().get();}
MS unsigned count(const void*p){return p?static_cast<unsigned>(static_cast<const Array*>(p)->items.size()):0;}
MS void* arrayIndex(void*p,unsigned i){return static_cast<Array*>(p)->items.at(i);}
MS void add(void*p,void*v){static_cast<Array*>(p)->items.push_back(v);}
MS void lifetime(void*){}
MS void visible(void*p,bool b){static_cast<Node*>(p)->visible=b;}
MS const nn::Color* color(void*p){return &interfaceNode(p,nn::kRGBAOffset)->color;}
MS void setColor(void*p,const nn::Color*c){interfaceNode(p,nn::kRGBAOffset)->color=*c;}
MS unsigned char opacity(void*p){return interfaceNode(p,nn::kRGBAOffset)->opacity;}
MS void setOpacity(void*p,unsigned char c){interfaceNode(p,nn::kRGBAOffset)->opacity=c;}
MS void* labelCreate(const char*text,const char*){auto* n=newNode();n->size={float(strlen(text))*20,32};return n;}
MS void nodePosition(void*p,const nn::Point*v){static_cast<Node*>(p)->position=*v;}
MS void nodeAnchor(void*p,const nn::Point*v){static_cast<Node*>(p)->anchor=*v;}
MS void nodeScale(void*p,float value){static_cast<Node*>(p)->nodeScale=value;}
MS void nodeAddZ(void*p,void* child,int){static_cast<Node*>(p)->children.push_back(child);}
MS void toggle(void*p,bool b){put(p,0x188,static_cast<unsigned char>(b));}
MS void* dictKeys(void*p){auto*a=static_cast<Array*>(arr());for(auto&kv:static_cast<Dict*>(p)->values){keys.push_back(std::make_unique<Key>(Key{kv.first}));a->items.push_back(keys.back().get());}return a;}
MS void* dictGet(void*p,const nn::GameString*s){auto v=nn::stringValue(s);if(!p||!v)return nullptr;auto&d=static_cast<Dict*>(p)->values;auto i=d.find(*v);return i==d.end()?nullptr:i->second;}
MS const char* cstr(const void*p){return static_cast<const Key*>(p)->text.c_str();}
MS void* destructor(void*p,unsigned){return p;}
MS void noIndex(void*,nn::GameString*s){nn::api.destroy(s);}
// Execute the real SmartGameObject saver while mocking only its base-object
// serializer and external fmt writer. The native property157 branch is real.
struct FmtRef{const char* data;std::size_t length;};
std::map<void*,std::string> writers;
MS void* writerCreate(void*p){writers[p].clear();return p;}
MS void writerDestroy(void*p){writers.erase(p);}
MS FmtRef* writerRef(FmtRef*out,const nn::GameString*value){out->data=value->capacity<16?value->storage.small:value->storage.heap;out->length=value->size;return out;}
MS void* writerText(void*p,const FmtRef*value){writers[p].append(value->data,value->length?value->length:strlen(value->data));return p;}
MS void* writerInt(void*p,int value){writers[p]+=std::to_string(value);return p;}
MS const char* writerChars(void*p){return writers[p].c_str();}
MS nn::GameString* baseSave(void*,nn::GameString*out,void*){constexpr auto value="1,2895,2,150,3,150";nn::api.construct(out,value,strlen(value));return out;}
MS void* builder(nn::GameString*label,uintptr_t callback,bool checked,void*,const nn::Point*,void*,void*,float,float,float,const nn::Point*,const char*,bool,int,void*out){auto t=nn::stringValue(label);check(t.has_value(),"builder native label readable");nn::api.destroy(label);auto*n=newNode();n->size={32,32};toggle(n,checked);auto*l=newNode();put(n,0x200,callback);if(out){add(out,n);add(out,l);}return n;}
void patchImport(uint32_t rva,void*p){memcpy((void*)(nn::gameBase+rva),&p,sizeof(p));}
void* patchHook(unsigned i,void*replacement){const auto&h=nn::kHookSpecs[i];auto*slot=(unsigned char*)(0x13f000000ULL+i*nn::kSlotBytes);memcpy(slot,h.prefix,h.length);for(unsigned j=0;j<h.relocationCount;++j){auto&r=h.relocations[j];const auto displacement=static_cast<int32_t>((nn::gameBase+r.targetRva)-(reinterpret_cast<uintptr_t>(slot)+r.instructionEnd));memcpy(slot+r.offset,&displacement,4);}nn::absoluteJump(slot+h.length,(void*)(nn::gameBase+h.rva+h.length));nn::absoluteJump((unsigned char*)(nn::gameBase+h.rva),replacement);return slot;}
void init(const char*image){constexpr uintptr_t base=0x140000000ULL;int fd=open(image,O_RDONLY);if(fd<0)throw std::runtime_error("mapped image missing");void*p=mmap((void*)base,0xc9d000,PROT_READ|PROT_WRITE|PROT_EXEC,MAP_PRIVATE|MAP_FIXED_NOREPLACE,fd,0);close(fd);if(p==MAP_FAILED)throw std::runtime_error("image mmap failed");if(mmap((void*)0x13f000000ULL,65536,PROT_READ|PROT_WRITE|PROT_EXEC,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0)==MAP_FAILED)throw std::runtime_error("trampoline mmap failed");nn::gameBase=base;
 patchImport(0x6ce3e8,(void*)ai);patchImport(0x6ce6b0,(void*)rn);patchImport(0x6ce348,(void*)mv);patchImport(0x6ce380,(void*)mc);patchImport(0x6ce3a0,(void*)cp);patchImport(0x6ce3a8,(void*)st);patchImport(0x6ce630,(void*)nc);patchImport(0x6ce640,(void*)sc);patchImport(0x6ce430,(void*)fr);patchImport(0x6ce440,(void*)re);patchImport(0x6ce448,(void*)al);
 patchImport(0x6cf9b8,(void*)shared);patchImport(0x6cf9b0,(void*)frameName);patchImport(0x6cfbb0,(void*)setFrame);patchImport(0x6d0120,(void*)count);patchImport(0x6d0128,(void*)arrayIndex);patchImport(0x6d0098,(void*)dictGet);patchImport(0x6d0078,(void*)cstr);
 patchImport(0x6d0050,(void*)writerCreate);patchImport(0x6d0030,(void*)writerDestroy);patchImport(0x6cf258,(void*)writerRef);patchImport(0x6d0038,(void*)writerText);patchImport(0x6d0040,(void*)writerInt);patchImport(0x6d0048,(void*)writerChars);
 nn::absoluteJump((unsigned char*)(nn::gameBase+0x29c200),(void*)baseSave);
 auto&a=nn::api;a.construct=nn::function<nn::StringConstruct>(0x3d230);a.assign=nn::function<nn::StringAssign>(0x405a0);a.destroy=nn::function<nn::StringDestroy>(0x3d310);a.connected=nn::function<nn::Simplify>(0x3b7540);a.occupancy=nn::function<nn::Simplify>(0x3b7ce0);a.weighted=nn::function<nn::Weighted>(0x3b8e90);
 a.frameCache=shared;a.frameByName=frameName;a.frameTexture=frameTexture;a.spriteTexture=spriteTexture;a.spriteBatch=batch;a.batchTexture=batchTexture;a.displayFrame=display;a.setFrame=setFrame;a.createTextureSprite=crop;a.createFullTextureSprite=whole;a.textureRect=rect;a.contentSize=size;a.director=shared;a.contentScale=scale;a.arrayCreate=arr;a.arrayCount=count;a.arrayAt=arrayIndex;a.arrayAdd=add;a.retain=lifetime;a.release=lifetime;a.visible=visible;a.getColor=color;a.setColor=setColor;a.getOpacity=opacity;a.setOpacity=setOpacity;a.dictionaryKeys=dictKeys;a.dictionaryGet=dictGet;a.cString=cstr;a.toggle=toggle;a.labelCreate=labelCreate;a.nodePosition=nodePosition;a.nodeAnchor=nodeAnchor;a.nodeScale=nodeScale;a.nodeAddZ=nodeAddZ;
 nn::originalFlip=reinterpret_cast<nn::PatternFlip>(patchHook(13,(void*)nn::flipHook));
 nn::runtime=new nn::Runtime;nn::originalVisual=reinterpret_cast<nn::Visual>(patchHook(2,(void*)nn::visualHook));nn::originalLookup=reinterpret_cast<nn::Lookup>(patchHook(10,(void*)nn::lookupHook));nn::originalReference=nn::function<nn::Callback>(0x5ed360);nn::originalLoad=nn::function<nn::Load>(0x641800);nn::originalSave=reinterpret_cast<nn::Save>(patchHook(4,(void*)nn::saveHook));nn::originalBuilder=builder;nn::originalIndex=noIndex;nn::originalSmartDestroy=destructor;nn::originalPopupDestroy=destructor;nn::originalTemplateDestroy=destructor;
}
Node* smart(bool reference=true){auto*n=newNode();put(n,0,nn::gameBase+nn::kSmartVtable);put(n,nn::kIdOffset,0xb4f);put(n,nn::kReferenceOffset,static_cast<unsigned char>(reference));n->frame=cachedFrames.at(nn::normalFrame(0xb4f,reference));n->batch=&texture;auto*s=(nn::GameString*)(n->bytes+nn::kFrameNameOffset);nn::api.construct(s,nn::normalFrame(0xb4f,reference),strlen(nn::normalFrame(0xb4f,reference)));return n;}
Node* popup(std::vector<void*>selection){auto*n=newNode();put(n,0,nn::gameBase+nn::kPopupVtable);auto*a=static_cast<Array*>(arr());a->items=selection;put(n,nn::kSelectionOffset,a);put(n,nn::kPopupReferenceOffset,static_cast<unsigned char>(true));return n;}
void click(Node*owner,void*sender){nn::requiredCallback(owner,sender);toggle(sender,nn::field<unsigned char>(sender,0x188)==0);}
// The next fixture executes the game's actual activation and toggle machine code.
// Only Cocos virtual leaf methods and base CCMenuItem callback dispatch are mocked.
Node* activationOwner=nullptr;
std::map<void*,void*> toggleOwners;
MS void nativeBaseActivate(void* sender){nn::requiredCallback(activationOwner,sender);}
MS nn::Size* copySize(nn::Size*out,const nn::Size*in){*out=*in;return out;}
MS nn::Point* pointXY(nn::Point*out,float x,float y){*out={x,y};return out;}
MS void setSize(void*p,const nn::Size*in){static_cast<Node*>(p)->size=*in;}
MS void turnOn(void*child){nn::function<nn::Callback>(0x492e0)(toggleOwners.at(child),child);}
MS void turnOff(void*child){nn::function<nn::Callback>(0x49300)(toggleOwners.at(child),child);}
void nativeActivationFixture(Node*owner,void*checkbox) {
 static std::array<std::uintptr_t,128> parentVt{},offVt{},onVt{};
 parentVt[0x138/8]=reinterpret_cast<std::uintptr_t>(&setSize);
 for(auto*vt:{&offVt,&onVt}) {
  (*vt)[0x150/8]=reinterpret_cast<std::uintptr_t>(&visible);
  (*vt)[0x140/8]=reinterpret_cast<std::uintptr_t>(&size);
  (*vt)[0xb8/8]=reinterpret_cast<std::uintptr_t>(&nodePosition);
 }
 offVt[0x378/8]=reinterpret_cast<std::uintptr_t>(&turnOn);
 onVt[0x378/8]=reinterpret_cast<std::uintptr_t>(&turnOff);
 auto*off=newNode();auto*on=newNode();off->size={32,32};on->size={32,32};
 put(checkbox,0,parentVt.data());put(off,0,offVt.data());put(on,0,onVt.data());
 put(checkbox,0x178,off);put(checkbox,0x180,on);put(checkbox,0x189,static_cast<unsigned char>(0));
 toggleOwners[off]=checkbox;toggleOwners[on]=checkbox;
 patchImport(0x6cea10,reinterpret_cast<void*>(&nativeBaseActivate));
 patchImport(0x6cea40,reinterpret_cast<void*>(&copySize));
 patchImport(0x6cf738,reinterpret_cast<void*>(&pointXY));
 activationOwner=owner;const auto oldToggle=nn::api.toggle;
 nn::api.toggle=nn::function<nn::Toggle>(0x49320);
 nn::updateControls(owner);
 const auto ui=nn::runtime->popups.at(owner);
 for(unsigned i=0;i<60;++i) {
  const auto expect=ne::nextRequirement(nn::modeOf(nn::selectedObjects(owner).front()));
  using Activate=void(MS*)(void*);
  nn::function<Activate>(0x49210)(checkbox);
  check(nn::modeOf(nn::selectedObjects(owner).front())==expect,"actual native activation preserves tri-state callback result");
  check((nn::field<unsigned char>(checkbox,0x188)!=0)==(expect==ne::Requirement::MustExist),"actual native post-callback toggle keeps correct checked flag");
  check(on->visible==(expect==ne::Requirement::MustExist)&&off->visible!=(expect==ne::Requirement::MustExist),"real native toggle shows correct checkbox face");
  check(static_cast<Node*>(ui.dash)->visible==(expect==ne::Requirement::MaybeExist),"actual activation does not hide Maybe dash");
 }
 nn::api.toggle=oldToggle;activationOwner=nullptr;
}
void makeAssets(){auto path=std::filesystem::temp_directory_path()/("neverexist_mock_atlas_"+std::to_string(getpid()));std::filesystem::create_directories(path);nn::runtime->resources=path;std::array<const char*,3>names{"GJ_GameSheet02.png","GJ_GameSheet02-hd.png","GJ_GameSheet02-uhd.png"};for(int i=0;i<3;++i){unsigned char h[24]={137,80,78,71,13,10,26,10,0,0,0,13,'I','H','D','R'};uint32_t w=512u<<i,he=1024u<<i;for(int b=0;b<4;++b){h[16+b]=(unsigned char)(w>>(24-8*b));h[20+b]=(unsigned char)(he>>(24-8*b));}std::ofstream f(path/names[i],std::ios::binary);f.write((char*)h,24);}}

struct NativeResult {void* candidate=nullptr;nn::GameString actual{},key{};unsigned stage=0;unsigned char flag=0;unsigned char pad[3]{};int rotation=0;unsigned char flipX=0,flipY=0,extended=0,pad2=0;};
static_assert(offsetof(NativeResult,key)==0x28 && offsetof(NativeResult,rotation)==0x50);
using Controller=NativeResult*(MS*)(void*,NativeResult*,nn::GameString*);
using RotateNative=nn::GameString*(MS*)(nn::GameString*,nn::GameString*,unsigned);
using FlipNative=nn::GameString*(MS*)(nn::GameString*,nn::GameString*,bool,bool);
std::string rotatePatternNative(std::string_view p,unsigned d){nn::NativeString in(p),out;nn::function<RotateNative>(0x3ba7d0)(out.get(),in.releaseToGame(),d);return *out.text();}
std::string flipPatternNative(std::string_view p,bool x,bool y){nn::NativeString in(p),out;nn::function<FlipNative>(0x3bab30)(out.get(),in.releaseToGame(),x,y);return *out.text();}
struct CacheHeader {alignas(16) unsigned char bytes[0x98]{};};
void resetNativeCache(Node*templ,CacheHeader&header){
 if(nn::field<void*>(templ,0x70)){
  using Clear=void(MS*)(void*,void*,void*);
  nn::function<Clear>(0x3bd060)(templ->bytes+0x70,templ->bytes+0x70,nn::field<void*>(&header,8));
 }
 const auto self=reinterpret_cast<uintptr_t>(&header);put(&header,0,self);put(&header,8,self);put(&header,16,self);put(&header,24,static_cast<std::uint16_t>(0x101));put(templ,0x70,&header);put(templ,0x78,static_cast<uintptr_t>(0));
}
MS void* mockPreview(void*,void* record,float alpha) {
    auto* rule=reinterpret_cast<nn::GameString*>(static_cast<unsigned char*>(record)+8);
    const auto text=nn::stringValue(rule);check(text.has_value(),"Browser input string valid");
    unsigned n=0;const auto order=ne::previewOrder(*text,n);(void)order;
    auto* result=static_cast<Array*>(arr());
    for(unsigned i=0;i<n;++i){auto* sprite=smart();sprite->opacity=static_cast<unsigned char>(255*alpha);result->items.push_back(sprite);}
    nn::api.destroy(rule); // native consumes the by-value record strings
    nn::api.destroy(reinterpret_cast<nn::GameString*>(static_cast<unsigned char*>(record)+40));
    return result;
}
void* controllerLookup(Node*templ,std::string_view actual){nn::NativeString input(actual);NativeResult result;nn::function<Controller>(0x3b7f80)(templ,&result,input.releaseToGame());void*p=result.candidate;nn::api.destroy(&result.actual);nn::api.destroy(&result.key);return p;}

void fault(int sig,siginfo_t*info,void*v){auto*u=(ucontext_t*)v;fprintf(stderr,"FAULT sig=%d ptr=%p rip=%llx assertions=%zu\n",sig,info->si_addr,(unsigned long long)u->uc_mcontext.gregs[REG_RIP],assertions);_Exit(90);}
int main(int argc,char**argv){try{if(argc!=2)return 2;struct sigaction sa{};sa.sa_sigaction=fault;sa.sa_flags=SA_SIGINFO;sigaction(SIGSEGV,&sa,nullptr);sigaction(SIGILL,&sa,nullptr);init(argv[1]);makeAssets();
 for(int id=0xb4f;id<=0xb51;++id)for(bool ref:{false,true})cachedFrames[nn::normalFrame(id,ref)]=newFrame(&texture,{10.0f+float(id-0xb4f)*32,ref?20.0f:60.0f,30,30});
 // Exercise REAL game allocator/string functions, including heap/large strings.
 for(size_t len:{0u,1u,9u,15u,16u,21u,64u,4096u,8192u}){std::string s(len,'X');nn::NativeString n(s);check(n.text()==s,"native constructor");nn::assignString(n.get(),s+"longer");check(n.text()==s+"longer","native string assign");}
 auto*o=smart();auto*p=popup({o});auto*sender=newNode();toggle(sender,true);auto*before=o->frame;const auto oldColor=o->color;const auto oldOpacity=o->opacity;
 click(p,sender);check(!nn::exists(o),"unchecked saves per object false");check(o->frame!=before,"unchecked changes frame");check(o->frame->texture==&texture,"same batch texture");check(ne::sameRect(o->frame->rect,{0,993,31,31}),"HD corner and scale");check(o->color.r==255&&o->opacity==255,"visible untinted replacement");nn::originalVisual(o);check(o->frame==before,"native visual path would restore without hook");nn::visualHook(o);check(o->frame!=before,"hook reapplies after native refresh");click(p,sender);check(nn::modeOf(o)==ne::Requirement::MaybeExist&&ne::sameRect(o->frame->rect,{31,993,31,31}),"second click uses orange Maybe atlas region");click(p,sender);check(nn::exists(o)&&o->frame==before,"third click restores native frame");check(o->color.r==oldColor.r&&o->opacity==oldOpacity,"recheck restores tint opacity");
 auto*o2=smart();click(p,sender);check(!nn::exists(o)&&nn::exists(o2),"independent object states");
 nn::Point point{240,160},offset{8,0};nn::NativeString label("Reference Only");nn::builderHook(label.releaseToGame(),nn::gameBase+0x5ed360,true,nullptr,&point,p,nullptr,0.6f,0.35f,0,&offset,"bigFont.fnt",false,0,nullptr);auto ui=nn::runtime->popups.at(p);check(nn::field<unsigned char>(ui.checkbox,0x188)==0,"reopened checkbox remains unchecked");check(static_cast<Node*>(ui.checkbox)->visible&&static_cast<Node*>(ui.label)->visible,"controls shown for reference");nn::referenceHook(p,nullptr);check(nn::exists(o)&&!nn::referenceOnly(o),"reference disabled resets negative");check(!static_cast<Node*>(ui.checkbox)->visible&&!static_cast<Node*>(ui.label)->visible,"controls hidden without reference");nn::referenceHook(p,nullptr);check(static_cast<Node*>(ui.checkbox)->visible,"reference enables controls again");
 auto*multi=popup({o,o2});toggle(sender,true);click(multi,sender);check(!nn::exists(o)&&!nn::exists(o2),"multiselect state update");check(ne::sameRect(o2->frame->rect,{0,993,31,31}),"multiselect frame update");
 nn::GameString saved{};auto*out=nn::saveHook(o,&saved,nullptr);auto serialized=nn::stringValue(out);check(serialized&&ne::referenceProperty(*serialized)==2,"save emits property157 value2");nn::api.destroy(out);
 std::vector<nn::GameString> values(160);std::vector<uintptr_t> present(160);nn::api.construct(&values[157],"2",1);present[157]=1;struct Vector{uintptr_t begin,end,cap;};Vector vv{(uintptr_t)values.data(),(uintptr_t)(values.data()+values.size()),(uintptr_t)(values.data()+values.size())};Vector vp{(uintptr_t)present.data(),(uintptr_t)(present.data()+present.size()),(uintptr_t)(present.data()+present.size())};auto*loaded=smart(false);nn::loadHook(loaded,&vv,&vp);check(nn::referenceOnly(loaded)&&!nn::exists(loaded),"native loader restored ReferenceOnly and Exist=false");check(ne::sameRect(loaded->frame->rect,{0,993,31,31}),"native load hook refreshes texture");nn::api.destroy(&values[157]);
 nn::smartDestroyHook(o2,0);check(nn::exists(o2),"destruction removes pointer state");nn::popupDestroyHook(p,0);check(!nn::runtime->popups.count(p),"popup cleanup");
 // Exact target validation, single selection, asset failures and all resolutions.
 auto*single=popup({});put(single,nn::kSingleOffset,loaded);
 check(nn::selectedObjects(single).size()==1&&nn::selectedObjects(single)[0]==loaded,"single selected pointer offset");
 auto*ordinary=newNode();put(single,nn::kSingleOffset,ordinary);
 check(nn::selectedObjects(single).empty(),"ordinary object cannot be treated as SmartGameObject");
 check(!nn::isPopup(ordinary),"wrong popup vtable rejected");
 nn::runtime->states.set(nn::objectId(loaded),false);
 nn::Point direction{};check(nn::characterHook(loaded,&direction)=='0',"negative marker is empty outside template generation");
 {nn::DepthScope build(nn::buildDepth);check(nn::characterHook(loaded,&direction)=='!',"negative marker encodes ! during native template generation");}
 const auto setCache=[&](Texture*tex){for(int id=0xb4f;id<=0xb51;++id)for(bool ref:{false,true})cachedFrames[nn::normalFrame(id,ref)]=newFrame(tex,{10.0f+float(id-0xb4f)*32,ref?20.0f:60.0f,30,30});};
 Texture variants[3]{{{512,1024}},{{512,1024}},{{512,1024}}};
 const ne::Rect expected[3]{{0,992,32,32},{0,993,31,31},{481.5f,0,30.5f,30.5f}};
 for(int quality=0;quality<3;++quality){activeScale=float(1u<<quality);setCache(&variants[quality]);
  for(int id=0xb4f;id<=0xb51;++id){auto*obj=smart();put(obj,nn::kIdOffset,id);obj->batch=&variants[quality];obj->frame=cachedFrames.at(nn::normalFrame(id,true));nn::assignString((nn::GameString*)(obj->bytes+nn::kFrameNameOffset),nn::normalFrame(id,true));
   auto*normal=obj->frame;nn::runtime->states.set(nn::objectId(obj),false);nn::visualHook(obj);
   check(obj->frame->texture==&variants[quality]&&ne::sameRect(obj->frame->rect,expected[quality]),"all three smart marker shapes use correct quality corner");
   nn::runtime->states.set(nn::objectId(obj),true);nn::visualHook(obj);check(obj->frame==normal,"all three smart shapes restore native frame");
  }
 }
 activeScale=2;Texture invalid{{777,333}};setCache(&invalid);auto*bad=smart();bad->batch=&invalid;
 auto*badPopup=popup({bad});auto*badNormal=bad->frame;toggle(sender,true);click(badPopup,sender);
 check(!nn::exists(bad)&&bad->frame==badNormal,"asset mismatch preserves Exist=false without false rendering success");
 check(!nn::allExist(nn::selectedObjects(badPopup)),"failed rendering cannot reset checkbox on reopen");
 setCache(&texture);auto*wrongTexture=smart();wrongTexture->frame=newFrame(&invalid,{1,2,30,30});auto*originalFrame=wrongTexture->frame;
 nn::runtime->states.set(nn::objectId(wrongTexture),false);nn::visualHook(wrongTexture);
 check(!nn::exists(wrongTexture),"texture mismatch preserves independent state");
 check(wrongTexture->frame==originalFrame,"texture mismatch does not force an unsafe batch texture replacement");
 wrongTexture->frame=cachedFrames.at(nn::normalFrame(0xb4f,true));
 nn::visualHook(wrongTexture);check(ne::sameRect(wrongTexture->frame->rect,expected[1]),"valid atlas retry applies frame");
 nn::api.construct(&values[157],"1",1);nn::loadHook(loaded,&vv,&vp);check(nn::exists(loaded)&&nn::referenceOnly(loaded),"native load of ordinary reference clears old negative state");nn::api.destroy(&values[157]);
 // Browser's post-render adapter reuses native child sprites, not an overlay.
 nn::originalPreview=mockPreview;
 for(const std::string rule:{"100000000","1!0000000","1!!!!!!!!","1B!0H0!J0","1?0000000","1????????","1!?0H0?J0"}) {
  alignas(16) unsigned char record[80]{};
  nn::api.construct(reinterpret_cast<nn::GameString*>(record+8),rule.data(),rule.size());
  nn::api.construct(reinterpret_cast<nn::GameString*>(record+40),"fixture",7);
  auto* previews=static_cast<Array*>(nn::previewHook(nullptr,record,0.5f));
  unsigned n=0;auto order=ne::previewOrder(rule,n);check(previews->items.size()==n,"Browser native array retained");
  for(unsigned i=0;i<n;++i){auto* sprite=static_cast<Node*>(previews->items[i]);
   check(ne::sameRect(sprite->frame->rect,expected[1])==(rule[order[i]]=='!'),"Browser only uses red for NeverExist markers");
   check(ne::sameRect(sprite->frame->rect,{31,993,31,31})==(rule[order[i]]=='?'),"Browser only uses orange for MaybeExist markers");
   check(sprite->opacity==127,"Browser native alpha retained");
  }
 }
 // Three-state UI lifecycle, save/load and mixed selection. The glyph is
 // its own child of the checkbox; it never changes the description label.
 auto*tri=smart();auto*triPopup=popup({tri});
 nn::NativeString triLabel("Reference Only");
 nn::builderHook(triLabel.releaseToGame(),nn::gameBase+0x5ed360,true,nullptr,&point,triPopup,nullptr,0.6f,0.35f,0,&offset,"bigFont.fnt",false,0,nullptr);
 const auto triUi=nn::runtime->popups.at(triPopup);
 check(triUi.dash&&triUi.mixed,"native dash and mixed glyph nodes constructed");
 check(static_cast<Node*>(triUi.checkbox)->children.size()==2,"dash is a checkbox child, not appended label text");
 check(static_cast<Node*>(triUi.dash)->position.x==16&&static_cast<Node*>(triUi.dash)->position.y==16,"dash is centered in checkbox local coordinates");
 for(unsigned turn=0;turn<30;++turn) {
  const auto beforeState=nn::modeOf(tri);click(triPopup,triUi.checkbox);
  const auto m=ne::nextRequirement(beforeState);
  check(nn::modeOf(tri)==m,"three-state cycling is independent of post-callback native toggle");
  check((nn::field<unsigned char>(triUi.checkbox,0x188)!=0)==(m==ne::Requirement::MustExist),"native checked flag is correct after activation");
  check(static_cast<Node*>(triUi.dash)->visible==(m==ne::Requirement::MaybeExist),"dash visible only for Maybe");
  check(!static_cast<Node*>(triUi.mixed)->visible,"uniform selection is not mixed");
  nn::updateControls(triPopup);
  check((nn::field<unsigned char>(triUi.checkbox,0x188)!=0)==(m==ne::Requirement::MustExist),"reopening/refresh retains tri-state checkmark");
  nn::GameString record{};auto*saved3=nn::saveHook(tri,&record,nullptr);auto text3=nn::stringValue(saved3);
  check(text3&&ne::referenceProperty(*text3)==static_cast<int>(m),"native save writes 1/2/3 independently");nn::api.destroy(saved3);
  const std::string digit=std::to_string(static_cast<int>(m));
  nn::api.construct(&values[157],digit.data(),digit.size());auto*copy=smart(false);
  nn::loadHook(copy,&vv,&vp);nn::api.destroy(&values[157]);
  check(nn::referenceOnly(copy)&&nn::modeOf(copy)==m,"actual native load restores all three reference modes");
  if(m==ne::Requirement::MaybeExist)check(ne::sameRect(copy->frame->rect,{31,993,31,31}),"reloaded Maybe uses orange frame");
  if(m==ne::Requirement::NeverExist)check(ne::sameRect(copy->frame->rect,expected[1]),"reloaded Never still uses red frame");
  nn::smartDestroyHook(copy,0);check(nn::modeOf(copy)==ne::Requirement::MustExist,"destroy removes all custom states");
 }
 auto*mix=smart();nn::runtime->states.setMode(nn::objectId(mix),ne::Requirement::MaybeExist);
 nativeActivationFixture(triPopup,triUi.checkbox);
 auto*mixPopup=popup({tri,mix});nn::NativeString mixLabel("Reference Only");
 nn::builderHook(mixLabel.releaseToGame(),nn::gameBase+0x5ed360,true,nullptr,&point,mixPopup,nullptr,0.6f,0.35f,0,&offset,"bigFont.fnt",false,0,nullptr);
 auto mixUi=nn::runtime->popups.at(mixPopup);
 check(static_cast<Node*>(mixUi.mixed)->visible&&!static_cast<Node*>(mixUi.dash)->visible,"mixed selection is question mark, not false Maybe state");
 click(mixPopup,mixUi.checkbox);check(nn::modeOf(mix)==ne::Requirement::MustExist&&nn::modeOf(tri)==ne::Requirement::MustExist,"mixed selection first click makes all required");
 nn::runtime->states.setMode(nn::objectId(tri),ne::Requirement::MaybeExist);
 {nn::DepthScope build(nn::buildDepth);check(nn::characterHook(tri,&direction)=='?',"Maybe encodes ? during native template building");}
 check(nn::characterHook(tri,&direction)=='0',"Maybe reference is not treated as a placed solid outside definition building");
 nn::referenceHook(triPopup,nullptr);check(nn::modeOf(tri)==ne::Requirement::MustExist&&!nn::referenceOnly(tri),"turning Reference Only off clears Maybe mode");
 check(!static_cast<Node*>(triUi.checkbox)->visible&&!static_cast<Node*>(triUi.dash)->visible,"control and dash hide when Reference Only disabled");
 // Native weighted lookup and simplifiers with mocked dictionary/array storage.
 Node*templ=newNode();std::array<Dict,7>dicts;for(unsigned i=0;i<7;++i)put(templ,0x38+8*i,&dicts[i]);Node*candidate=newNode();auto*ca=static_cast<Array*>(arr());ca->items.push_back(candidate);dicts[0].values["1!???????"]=ca;nn::NativeString key("1!???????");nn::indexHook(templ,key.releaseToGame());check(nn::getIndex(templ).negatives.size()==1,"negative template key indexed");
 auto lookup=[&](std::string q,bool exact=false,bool extended=false){nn::NativeString s(q);return nn::lookupHook(templ,s.releaseToGame(),exact,extended);};
 check(lookup("100000000")==candidate,"native matcher accepts empty forbidden cell");check(lookup("110000000")==nullptr,"native matcher rejects occupied forbidden cell");check(lookup("101111111")==candidate,"explicit Maybe neighbors are wildcard");check(lookup("100000000",true)==candidate,"negative exact matching");check(lookup("100000000",false,true)==nullptr,"extended pass cannot lose forbidden occupancy");check(lookup("1!0000000",true)==nullptr,"unguarded native alias is rejected");
 for(unsigned mask=0;mask<256;++mask){std::string actual(9,'0');actual[0]='1';for(unsigned i=0;i<8;++i)if(mask&(1u<<i))actual[i+1]='1';check((lookup(actual)==candidate)==((mask&1u)==0),"all occupancy cases through actual adapter");}
 auto*vanilla=newNode();auto*va=static_cast<Array*>(arr());va->items.push_back(vanilla);dicts[0].values["100000000"]=va;check(lookup("100000000")==vanilla,"vanilla exact precedence");nn::templateDestroyHook(templ,0);check(!nn::runtime->templates.count(templ),"template cache cleanup");

 // A stale/normalized ordinary dictionary key must not bypass the candidate's
 // real two-negative pattern, even when returned directly by native lookup.
 nn::GameString* aliasPattern=reinterpret_cast<nn::GameString*>(candidate->bytes+0x38);
 nn::api.construct(aliasPattern,"1!!110000",9);
 for(unsigned sample=0;sample<16;++sample) {
  const unsigned occupied=(sample+12)%16;
  dicts[0].values.clear();nn::runtime->templates.erase(templ);
  std::string raw="100000000";
  for(unsigned b=0;b<4;++b)if(occupied&(1u<<b))raw[b+1]='1';
  dicts[0].values[raw]=ca; // intentionally stale alias lacking '!' characters
  const bool expected=(occupied&3u)==0 && (occupied&12u)==12u;
  check((lookup(raw)==candidate)==expected,"final native return enforces every negative and positive");

 }
 dicts[0].values.clear();nn::runtime->templates.erase(templ);
 dicts[0].values["100110000"]=ca;
 check(lookup("100110000",false,true)==nullptr,"extended lossy pass cannot return negative aliases");
 nn::api.destroy(aliasPattern);
 // Execute the game's ENTIRE controller, including rotations, flips, its native
 // MSVC tree cache, and reweighted cache hits. Only Cocos collections are mocked.
 dicts[0].values.clear();CacheHeader header{};resetNativeCache(templ,header);
 auto* candidatePattern=reinterpret_cast<nn::GameString*>(candidate->bytes+0x38);
 nn::api.construct(candidatePattern,"",0);
 for(unsigned mask=1;mask<256;++mask){
  resetNativeCache(templ,header);nn::runtime->templates.erase(templ);dicts[0].values.clear();
  std::string rule(9,'1'),actual(9,'1');for(unsigned b=0;b<8;++b)if(mask&(1u<<b)){rule[b+1]='!';actual[b+1]='0';}
  nn::assignString(candidatePattern,rule);dicts[0].values[rule]=ca;
  put(templ,0x80,static_cast<std::uint32_t>(0x01010101)); // FlipX/Y/rotation/extended enabled.
  for(unsigned d:{0u,90u,180u,270u})for(bool flipX:{false,true}){
   auto transformed=flipPatternNative(rotatePatternNative(actual,d),flipX,false);
   check(controllerLookup(templ,transformed)==candidate,"native controller rotated/flipped negative match");
   check(controllerLookup(templ,transformed)==candidate,"native controller cached negative match");
  }
  check(controllerLookup(templ,"111111111")==nullptr,"ignore-corners pass cannot erase forbidden constraints");
  resetNativeCache(templ,header);put(templ,0x80,static_cast<std::uint32_t>(0));
  check(controllerLookup(templ,actual)==candidate,"orientation disabled exact works");
  for(unsigned occupied=0;occupied<256;++occupied){
   std::string mixed(9,'1');
   for(unsigned b=0;b<8;++b)if(!(occupied&(1u<<b)))mixed[b+1]='0';
   const bool expect=(occupied&mask)==0 && ((occupied|mask)==255);
   if((controllerLookup(templ,mixed)==candidate)!=expect){
    std::cerr<<"MIXED FAIL rule="<<rule<<" actual="<<mixed<<" expect="<<expect<<"\n";
    throw std::runtime_error("multiple neverexist conjunctive mixed controller");
   }
   check(true,"multi neverexist mixed occupancy controller");
  }

  const auto transformed=rotatePatternNative(actual,90);
  check((controllerLookup(templ,transformed)==candidate)==(actual==transformed),"orientation disabled does not invent rotation");
 }
 // New wildcard tests through the real native controller/cache. All eight
 // cells are compared to an independent oracle, with no rotations enabled.
 for(unsigned seed=0;seed<260;++seed) {
  const unsigned code=seed<256?(seed*23u)%6561u:seed==256?6560u:seed==257?3280u:seed==258?1u:2u;
  unsigned n=code;std::string rule="100000000";
  for(unsigned i=1;i<9;++i){rule[i]="1!?"[n%3];n/=3;}
  if(!ne::specialPattern(rule))continue;
  resetNativeCache(templ,header);nn::runtime->templates.erase(templ);dicts[0].values.clear();
  nn::assignString(candidatePattern,rule);dicts[0].values[rule]=ca;put(templ,0x80,static_cast<std::uint32_t>(0));
  for(unsigned mask=0;mask<256;++mask) {
   std::string raw="100000000";bool expect=true;
   for(unsigned i=1;i<9;++i){const bool occupied=(mask&(1u<<(i-1)))!=0;raw[i]=occupied?'1':'0';
    if(rule[i]=='1'&&!occupied)expect=false;
    if(rule[i]=='!'&&occupied)expect=false;}
   check((controllerLookup(templ,raw)==candidate)==expect,"native Maybe accepts either occupancy without weakening Never/Must");
   if(mask%37==0)check((controllerLookup(templ,raw)==candidate)==expect,"cached native wildcard result retains all conditions");
  }
 }
 // Both special symbols survive the actual flip routine after the new hook.
 for(char symbol:std::string("!?"))for(unsigned slot=1;slot<9;++slot) {
  std::string rule="111111111",binary="000000000";rule[slot]=symbol;binary[slot]='1';
  for(bool x:{false,true})for(bool y:{false,true}) {
   const auto transformed=flipPatternNative(rule,x,y),mask=flipPatternNative(binary,x,y);
   for(unsigned i=0;i<9;++i)check((transformed[i]==symbol)==(mask[i]=='1'),"special marker follows verified native flip position");
   check(flipPatternNative(transformed,x,y)==rule,"two identical flips restore special pattern");
  }
  for(unsigned angle:{0u,90u,180u,270u}) {
   const auto transformed=rotatePatternNative(rule,angle),mask=rotatePatternNative(binary,angle);
   for(unsigned i=0;i<9;++i)check((transformed[i]==symbol)==(mask[i]=='1'),"special marker follows native rotation");
  }
 }
 for(const std::string rule:{"1!?010?01","1?1!?" "?!01","1????????","1!0?001?0"}) {
  for(unsigned angle:{0u,90u,180u,270u})for(bool fx:{false,true})for(bool fy:{false,true}) {
   resetNativeCache(templ,header);nn::runtime->templates.erase(templ);dicts[0].values.clear();
   const auto transformed=flipPatternNative(rotatePatternNative(rule,angle),fx,fy);
   check(std::count(transformed.begin(),transformed.end(),'!')==std::count(rule.begin(),rule.end(),'!'),"transformed rule retains EVERY NeverExist");
   check(std::count(transformed.begin(),transformed.end(),'?')==std::count(rule.begin(),rule.end(),'?'),"transformed rule retains EVERY MaybeExist");
   nn::assignString(candidatePattern,transformed);dicts[0].values[transformed]=ca;put(templ,0x80,static_cast<std::uint32_t>(0));
   for(unsigned bits=0;bits<256;++bits) {
    std::string raw="100000000";bool expect=true;
    for(unsigned i=1;i<9;++i){bool occupied=(bits&(1u<<(i-1)))!=0;raw[i]=occupied?'1':'0';
     if((transformed[i]=='0'||transformed[i]=='!')&&occupied)expect=false;
     if(transformed[i]=='1'&&!occupied)expect=false;}
    check((controllerLookup(templ,raw)==candidate)==expect,"rotated/flipped mixed rule agrees with cell-by-cell oracle");
   }
  }
 }
 // Automatic controller orientations (rule is not manually transformed).
 resetNativeCache(templ,header);nn::runtime->templates.erase(templ);dicts[0].values.clear();
 const std::string autoRule="1!1?0??01",baseActual="101000001";
 nn::assignString(candidatePattern,autoRule);dicts[0].values[autoRule]=ca;
 put(templ,0x80,static_cast<std::uint32_t>(0x01010101));
 for(unsigned angle:{0u,90u,180u,270u})for(bool fx:{false,true}) {
  const auto raw=flipPatternNative(rotatePatternNative(baseActual,angle),fx,false);
  check(controllerLookup(templ,raw)==candidate,"native automatic orientations include wildcard constraints");
 }
 // A misleading ordinary alias cannot bypass a mixed rule's full constraints.
 resetNativeCache(templ,header);put(templ,0x80,static_cast<std::uint32_t>(0));
 for(unsigned bits=0;bits<16;++bits) {
  dicts[0].values.clear();nn::runtime->templates.erase(templ);
  std::string raw="100000000";for(unsigned i=0;i<4;++i)if(bits&(1u<<i))raw[i+1]='1';
  nn::assignString(candidatePattern,"1!?100000");dicts[0].values[raw]=ca;
  const bool expected=(bits&1u)==0 && (bits&4u)!=0 && (bits&8u)==0;
  check((lookup(raw)==candidate)==expected,"native alias is rechecked for Never, Maybe, Must and unmarked empty");
 }
 resetNativeCache(templ,header);nn::api.destroy(candidatePattern);
 // Runtime PLIST resolution for both markers/all qualities. No state changes
 // depend on a rendering success, and a malformed entry is never sampled.
 for(unsigned quality=0;quality<3;++quality) {
  static const char* names[]={"GJ_GameSheet02.plist","GJ_GameSheet02-hd.plist","GJ_GameSheet02-uhd.plist"};
  activeScale=float(1u<<quality);texture.size={512,1024};
  for(int id=0xb4f;id<=0xb51;++id)for(bool ref:{false,true})
   cachedFrames[nn::normalFrame(id,ref)]=newFrame(&texture,{10,20,30,30});
  auto plistPath=nn::runtime->resources/names[quality];
  {std::ofstream plist(plistPath);plist<<"<plist><dict><key>frames</key><dict>"
    "<key>NeverExist.png</key><dict><key>textureRect</key><string>{{8,12},{32,32}}</string><key>textureRotated</key><false/></dict>"
    "<key>MaybeExist.png</key><dict><key>textureRect</key><string>{{40,12},{32,32}}</string><key>textureRotated</key><false/></dict>"
    "</dict></dict></plist>";}
  nn::runtime->frames.clear();
  auto* red=nn::resolveAtlasFrameForId(0xb4f,ne::Requirement::NeverExist);
  check(red&&ne::sameRect(red->rectangle,{8/activeScale,12/activeScale,32/activeScale,32/activeScale}),"runtime reads red installed PLIST entry in pixels and scales once");
  auto* orange=nn::resolveAtlasFrameForId(0xb4f,ne::Requirement::MaybeExist);
  check(orange&&ne::sameRect(orange->rectangle,{40/activeScale,12/activeScale,32/activeScale,32/activeScale}),"runtime reads distinct orange installed PLIST entry in pixels and scales once");
  {std::ofstream plist(plistPath);plist<<"<plist><dict><key>MaybeExist.png</key><dict><key>textureRect</key><string>{{99999,0},{32,32}}</string></dict></dict></plist>";}
  nn::runtime->frames.clear();
  check(!nn::resolveAtlasFrameForId(0xb4f,ne::Requirement::MaybeExist),"invalid installed marker entry cannot become atlas garbage");
  std::filesystem::remove(plistPath);
 }
 std::filesystem::remove_all(nn::runtime->resources);
 std::cout<<"PASS actual adapter + native x64 string/save/load/visual/lookup routines: "<<assertions<<" assertions\n";return 0;
 }catch(const std::exception&e){std::cerr<<"FAIL after "<<assertions<<": "<<e.what()<<'\n';return 1;}}
