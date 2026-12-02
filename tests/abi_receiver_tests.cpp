#include "../native/GameABI.hpp"
#include <iostream>
#include <stdexcept>
namespace nn=neverexist::native;
static unsigned count=0;
alignas(16) static unsigned char object[0x598]{};
static int texture;
static nn::Color color{100,150,200};
static unsigned char opacity=170;
static void expect(void* p,std::size_t offset) {
    ++count;if(p!=object+offset)throw std::runtime_error("incorrect Cocos secondary-interface receiver");
}
static void* __fastcall getTexture(void* p){expect(p,0x158);return &texture;}
static const nn::Color* __fastcall getColor(void* p){expect(p,0x140);return &color;}
static unsigned char __fastcall getOpacity(void* p){expect(p,0x140);return opacity;}
static void __fastcall setColor(void* p,const nn::Color* v){expect(p,0x140);color=*v;}
static void __fastcall setOpacity(void* p,unsigned char v){expect(p,0x140);opacity=v;}
int main(){try{
    nn::api.spriteTexture=getTexture;nn::api.getColor=getColor;nn::api.getOpacity=getOpacity;
    nn::api.setColor=setColor;nn::api.setOpacity=setOpacity;
    if(nn::textureOf(object)!=&texture)throw std::runtime_error("texture getter");
    const nn::Color old=*nn::colorOf(object);const auto alpha=nn::opacityOf(object);
    nn::colorOf(object,nn::Color{255,255,255});nn::opacityOf(object,255);
    if(nn::colorOf(object)->r!=255||nn::opacityOf(object)!=255)throw std::runtime_error("apply");
    nn::colorOf(object,old);nn::opacityOf(object,alpha);
    if(nn::colorOf(object)->r!=100||nn::opacityOf(object)!=170)throw std::runtime_error("restore");
    bool rejected=false;try{getTexture(object);}catch(const std::runtime_error&){rejected=true;}
    if(!rejected)throw std::runtime_error("regression: old unadjusted texture receiver accepted");
    rejected=false;try{setColor(object,&old);}catch(const std::runtime_error&){rejected=true;}
    if(!rejected)throw std::runtime_error("regression: old unadjusted color receiver accepted");
    std::cout<<"PASS Cocos receiver regression: "<<count<<" checks; wrong-base calls rejected\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
