#include "../native/CloudCodec.hpp"
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <random>
using namespace neverexist::cloud;
static unsigned checks=0;
static void check(bool yes,const char* message){++checks;if(!yes){std::cerr<<"FAIL "<<message<<'\n';std::exit(1);}}
static std::string fixture="kS38,1,kA2,0;1,2895,2,45,3,75,6,90,57,8.9,157,2;1,2896,2,-15.125,3,120,4,1,157,3;1,1,2,0,3,0;1,901,51,9999,57,9998;1,914,2,0,3,0,31,SGVsbG8=;";
int main(){
 auto e=encode(fixture);check(e.status==Status::Encoded,"encoded");check(e.neverCount==1&&e.maybeCount==1,"counts");
 check(e.neverGroup!=9999&&e.neverGroup!=9998&&e.maybeGroup!=9999&&e.maybeGroup!=9998,"group target collision avoidance");
 check(e.text.find("157,2")==std::string::npos&&e.text.find("157,3")==std::string::npos,"wire has no non-vanilla state values");
 auto d=decode(e.text);check(d.status==Status::Decoded,"decoded");check(d.text==fixture,"position rotation flips groups and unrelated origin objects preserved");
 check(encode(e.text).text==e.text,"encoding idempotent");check(decode(d.text).text==fixture,"decoding idempotent");
 auto rs=records(e.text);std::string header,withoutHeader;
 for(auto& r:rs){if(r.valid&&r.num("1")==914){auto t=unbase64(r.get("31"));if(t&&t->starts_with(kMagic)){header=std::string(r.raw);continue;}}appendRecord(withoutHeader,r.raw);}
 check(decode(withoutHeader).status==Status::Unchanged,"no signature no conversion");
 auto twice=e.text+header+";";auto dd=decode(twice);check(dd.status==Status::Decoded&&dd.text==fixture,"identical duplicate headers removed");
 auto bad=e.text;auto at=bad.find(header);bad.replace(at,header.size(),headerObject({9000,9001}));
 // A valid but different mapping cannot alter blocks that do not have its tags.
 check(decode(bad).neverCount==0&&decode(bad).maybeCount==0,"unrelated IDs never converted");
 check(decode(e.text+headerObject({9000,9001})+";").status==Status::Rejected,"conflicting headers rejected");
 auto move=e.text;auto hp=move.find("1,914,2,0,3,0,32,0.25");check(hp!=std::string::npos,"header native text at origin");move.replace(hp,19,"1,914,2,30,3,0,32,0.25");
 check(decode(move).status==Status::Rejected,"moved header left alone");
 auto htext=headerPayload({9999,9998});htext.back()=htext.back()=='0'?'1':'0';
 auto corrupt="kA2,0;1,914,2,0,3,0,31,"+base64(htext)+";1,2895,157,1,57,9999;";
 check(decode(corrupt).status==Status::Rejected&&decode(corrupt).text==corrupt,"bad CRC transactional");
 auto malformed="kA2,0;1,2895,157,2,57,1.2.3.4.5.6.7.8.9.10;";
 check(encode(malformed).status==Status::Rejected&&encode(malformed).text==malformed,"group overflow is not truncated");
 check(decode("kA2,0;1,2895,157,2;").status==Status::Unchanged,"legacy special objects still load");
 auto plain="kA2,0;1,1,2,0,3,0;1,2895,157,1;";
 check(encode(plain).text==plain&&encode(plain).status==Status::Unchanged,"normal levels byte-identical");
 auto reordered=records(e.text);std::reverse(reordered.begin()+1,reordered.end());std::string reorder;
 for(auto& r:reordered)appendRecord(reorder,r.raw);
 check(decode(reorder).neverCount==1&&decode(reorder).maybeCount==1,"object reorder tolerated");
 auto deleted=e.text;auto loc=deleted.find("1,2896");auto end=deleted.find(';',loc);deleted.erase(loc,end-loc+1);
 check(decode(deleted).neverCount==1&&decode(deleted).maybeCount==0,"deleting a carrier does not invalidate others");
 auto edited=e.text;loc=edited.find("2,45,3,75");edited.replace(loc,9,"2,345.25,3,975");
 auto ed=decode(edited);check(ed.status==Status::Decoded&&ed.text.find("345.25")!=std::string::npos,"vanilla movement retained");

 // A vanilla save can reorder properties/groups and omit explicit zero coords.
 const auto m=Mapping{e.neverGroup,e.maybeGroup};
 std::string normalized="kA2,0;31,"+base64(headerPayload(m))+",1,914,32,0.25;";
 normalized+="157,1,57,"+std::to_string(m.neverGroup)+".9.8,3,75,2,45,1,2895;";
 auto norm=decode(normalized);
 check(norm.status==Status::Decoded&&norm.neverCount==1,"vanilla property/group order changes survive");
 check(norm.text.find("57,9.8")!=norm.text.npos,"original group order after vanilla resave retained");
 auto both="kA2,0;"+headerObject(m)+";1,2895,157,1,57,"+std::to_string(m.neverGroup)+"."+std::to_string(m.maybeGroup)+";";
 check(decode(both).status==Status::Rejected&&decode(both).text==both,"conflicting tags reject atomically");
 auto nonref="kA2,0;"+headerObject(m)+";1,2895,57,"+std::to_string(m.neverGroup)+";";
 check(decode(nonref).status==Status::Rejected,"unmarked reference flag cannot be converted");
 auto notsmart="kA2,0;"+headerObject(m)+";1,1,57,"+std::to_string(m.neverGroup)+";";
 check(decode(notsmart).text=="kA2,0;1,1,57,"+std::to_string(m.neverGroup)+";","normal blocks never treated as smart memory");
 auto nine="kA2,0;1,2897,157,3,57,1.2.3.4.5.6.7.8.9;";
 check(decode(encode(nine).text).text==nine,"nine existing groups can take the tenth transport tag");
 std::string saturated="kA2,0;1,2895,157,2;1,914,31,";
 for(int i=1;i<=9999;++i)saturated+=std::to_string(i)+".";
 saturated+=';';auto noIds=encode(saturated);
 check(noIds.status==Status::Rejected&&noIds.text==saturated,"no free groups preserves level");
 const auto future="kA2,0;1,914,31,"+base64("NECLOUD9|N=1|M=2|C=00000000")+";";
 check(decode(future).status==Status::Rejected,"unknown header version is not guessed");
 check(decode(encode("kA2,0;1,2895,2,15,3,30,157,2,999,untouched;").text).text==
       "kA2,0;1,2895,2,15,3,30,157,2,999,untouched;","unknown unrelated properties preserved");

 auto emptyValue="kA2,0;1,2895,157,2,999,;";
 check(decode(encode(emptyValue).text).text==emptyValue,"empty trailing property value is preserved");
 auto partial="kA2,0;1,2895,157,2;1,2895,157,3,999;";
 check(encode(partial).status==Status::Rejected&&encode(partial).text==partial,"malformed record cannot cause partial export");
 std::mt19937 gen(55721);
 for(int n=0;n<1000;++n){
  std::string f="kA2,0;";int count=1+int(gen()%50);
  for(int j=0;j<count;++j){const int state=1+int(gen()%3);f+="1,"+std::to_string(2895+gen()%3)+",2,"+std::to_string(int(gen()%10000)-5000)+",3,"+std::to_string(gen()%10000)+",6,"+std::to_string(gen()%360)+",157,"+std::to_string(state)+";";}
  auto a=encode(f),b=decode(a.text);check(a.status!=Status::Rejected,"random encode");check(b.text==f,"random roundtrip");
  check(encode(a.text).text==a.text,"random stable reencode");
 }
 std::string cur=fixture;for(int i=0;i<100;++i){auto a=encode(cur);cur=decode(a.text).text;check(cur==fixture,"100 saves no drift");}
 for(int i=0;i<10000;++i){std::string s;const unsigned length=gen()%150;for(unsigned j=0;j<length;++j)s+=char(32+gen()%95);auto a=encode(s),b=decode(s);check(a.status==Status::Unchanged||a.status==Status::Rejected,"random garbage never encoded");check(b.text==s,"random garbage never decoded");}
 std::cout<<"PASS: "<<checks<<" cloud codec checks\n";
}
