// Linux x86-64 verification only. Runs real game transformation routines from
// a local mapped image; no game binary is redistributed. See REPORT.md.
#include <sys/mman.h>
#include <unistd.h>
#include <fcntl.h>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <cstdio>
#include <cerrno>
#include <string>
#include <array>
#include <fstream>
#include <stdexcept>
#include <vector>
#include <csignal>
#include <ucontext.h>
#include <sys/stat.h>
#define MS __attribute__((ms_abi))
struct S { union {char local[16]; char* ptr;}; uint64_t size;uint64_t cap; };
S make(const std::string& s){S x{};x.size=s.size();x.cap=15;if(s.size()>15)std::abort();memcpy(x.local,s.data(),s.size());return x;}
std::string text(const S& s){if(s.size>100000)throw std::runtime_error("bad string size");return {s.cap<16?s.local:s.ptr,static_cast<size_t>(s.size)};}
extern "C" {
MS void* move_(void*a,const void*b,size_t c){return memmove(a,b,c);} MS void* copy_(void*a,const void*b,size_t c){return memcpy(a,b,c);} MS void* set_(void*a,int b,size_t c){return memset(a,b,c);} MS int cmp_(const void*a,const void*b,size_t c){return memcmp(a,b,c);} MS int ncmp_(const char*a,const char*b,size_t c){return strncmp(a,b,c);} MS int scmp_(const char*a,const char*b){return strcmp(a,b);} MS void free_(void*a){free(a);} MS void* alloc_(size_t a){return malloc(a);} MS void* realloc_(void*a,size_t b){return realloc(a,b);} 
}
constexpr uintptr_t base=0x140000000;
void fault(int n,siginfo_t* info,void* v){auto*u=(ucontext_t*)v;fprintf(stderr,"native fault signal=%d addr=%p rip=%llx\n",n,info->si_addr,(unsigned long long)u->uc_mcontext.gregs[REG_RIP]);_Exit(90);}
using Simple=S* (MS *)(S*,S*);using Rotate=S* (MS *)(S*,S*,unsigned);using Flip=S* (MS *)(S*,S*,bool,bool);
using Destroy=void(MS *)(S*);
std::string simple(uint32_t rva,const std::string& p){S in=make(p),out{};out.cap=15;((Simple)(base+rva))(&out,&in);std::string t=text(out);((Destroy)(base+0x3d310))(&out);return t.empty()?p:t;}
std::string rotate(const std::string&p,unsigned degrees){S in=make(p),out{};out.cap=15;((Rotate)(base+0x3ba7d0))(&out,&in,degrees);auto t=text(out);((Destroy)(base+0x3d310))(&out);return t;}
std::string flip(const std::string&p,bool x,bool y){S in=make(p),out{};out.cap=15;((Flip)(base+0x3bab30))(&out,&in,x,y);auto t=text(out);((Destroy)(base+0x3d310))(&out);return t;}
int main(int argc,char**argv){
 if(argc!=2)return 2;
 struct sigaction sa{};sa.sa_sigaction=fault;sa.sa_flags=SA_SIGINFO;sigaction(SIGSEGV,&sa,nullptr);sigaction(SIGILL,&sa,nullptr);sigaction(SIGBUS,&sa,nullptr);
 int fd=open(argv[1],O_RDONLY);if(fd<0){perror("open");return 2;}
 constexpr size_t n=0xc9d000;void*mem=mmap((void*)base,n,PROT_READ|PROT_WRITE|PROT_EXEC,MAP_PRIVATE|MAP_FIXED_NOREPLACE,fd,0);close(fd);if(mem==MAP_FAILED){perror("mmap");return 2;}
 auto patch=[](uint32_t off,void*p){memcpy((void*)(base+off),&p,8);};
 patch(0x6ce348,(void*)move_);patch(0x6ce380,(void*)cmp_);patch(0x6ce3a0,(void*)copy_);patch(0x6ce3a8,(void*)set_);patch(0x6ce630,(void*)ncmp_);patch(0x6ce640,(void*)scmp_);patch(0x6ce430,(void*)free_);patch(0x6ce440,(void*)realloc_);patch(0x6ce448,(void*)alloc_);
 for(const std::string p:{"000000000","111111111","160100000","012345678","1!0000000","1?0000000","1!?01?0!0"}){printf("%s connected=%s occupancy=%s rotate90=%s flipX=%s\n",p.c_str(),simple(0x3b7540,p).c_str(),simple(0x3b7ce0,p).c_str(),rotate(p,90).c_str(),flip(p,true,false).c_str());fflush(stdout);}
 size_t passed=0;
 auto check=[&](bool b,const char*m){if(!b){fprintf(stderr,"FAILED %s\n",m);exit(1);}++passed;};
 for(unsigned mask=0;mask<512;++mask){std::string p(9,'0');for(int j=0;j<9;++j)if(mask&(1u<<j))p[j]='1';check(rotate(rotate(rotate(rotate(p,90),90),90),90)==p,"binary rotations restore");check(flip(flip(p,true,false),true,false)==p,"binary X flip restore");check(flip(flip(p,false,true),false,true)==p,"binary Y flip restore");check(simple(0x3b7ce0,p)==p,"binary occupancy stable");}
 for(char shape:std::string("0123456789ABCDEFGHIJKL"))for(int j=0;j<9;++j){std::string p(9,'0');p[j]=shape;check(rotate(rotate(rotate(rotate(p,90),90),90),90)==p,"shape4x90");check(rotate(rotate(p,180),180)==p,"shape180");check(flip(flip(p,true,false),true,false)==p,"shapeFlipX");check(flip(flip(p,false,true),false,true)==p,"shapeFlipY");}
 printf("PASS native machine-code isolated transformations: %zu assertions\n",passed);
}
