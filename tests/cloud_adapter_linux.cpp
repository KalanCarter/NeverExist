// Integration boundaries with REAL native GameString allocation/assignment/free.
// The full editor serializer/parser are mocks; no live Cocos or network is run.
#define main retained_adapter_main
#include "native_adapter_linux.cpp"
#undef main
static unsigned dialogs=0,saves=0,loads=0;
extern "C" int MessageBoxA(HANDLE,LPCSTR,LPCSTR,unsigned){++dialogs;return 1;}
static std::string sourceText,loadedText;
MS nn::GameString* fixtureSave(void* editor,nn::GameString* output){
 check(editor==reinterpret_cast<void*>(0x12340),"serializer receiver is preserved");
 ++saves;nn::api.construct(output,sourceText.data(),sourceText.size());return output;
}
MS void fixtureLoad(void* editor,nn::GameString* input){
 check(editor==reinterpret_cast<void*>(0x12340),"loader receiver is preserved");
 ++loads;loadedText=*nn::stringValue(input);
 // Original loader clears, but does not destroy, its borrowed string.
 nn::assignString(input,"");
}
int main(int argc,char**argv){try{
 if(argc!=2)return 2;
 init(argv[1]);
 nn::originalCloudSave=fixtureSave;nn::originalCloudLoad=fixtureLoad;
 void* editor=reinterpret_cast<void*>(0x12340);
 sourceText="kA2,0;1,2895,2,15,3,45,157,2;1,2897,2,90.125,3,-17,6,270,57,4.5,157,3;1,1,2,0,3,0;";
 for(int i=0;i<200;++i){
  nn::GameString output{};auto* returned=nn::cloudSaveHook(editor,&output);
  check(returned==&output,"sret output identity");
  auto wire=nn::stringValue(returned);check(wire.has_value(),"native string readable after save");
  check(wire->find("157,2")==wire->npos&&wire->find("157,3")==wire->npos,"wire only native state1");
  nn::cloudLoadHook(editor,&output);
  check(loadedText==sourceText,"adapter roundtrip retains every object property");
  check(nn::stringValue(&output)==std::optional<std::string>(""),"loader owns clear, caller owns destruction");
  nn::api.destroy(&output);
 }
 check(saves==200&&loads==200,"original save/load called exactly once per request");
 check(dialogs==0,"valid encoding does not warn");
 sourceText="kA2,0;1,2895,157,2,57,1.2.3.4.5.6.7.8.9.10;";
 for(int i=0;i<2;++i){nn::GameString output{};nn::cloudSaveHook(editor,&output);
  check(*nn::stringValue(&output)==sourceText,"failed encode preserves original native output");nn::api.destroy(&output);}
 check(dialogs==1,"same rejection warns once, not every autosave");
 sourceText="kA2,0;1,1,2,0,3,0;";
 nn::GameString output{};nn::cloudSaveHook(editor,&output);check(*nn::stringValue(&output)==sourceText,"ordinary save is byte-identical");
 nn::cloudLoadHook(editor,&output);check(loadedText==sourceText,"ordinary editor loading unchanged");nn::api.destroy(&output);
 std::cout<<"PASS cloud native-string adapter: "<<assertions<<" assertions\n";return 0;
 }catch(const std::exception& e){std::cerr<<"FAIL cloud adapter: "<<e.what()<<'\n';return 1;}}
