// One compilation unit, preserving the existing native DLL build workflow.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#define main GDST_ReconstructionConsoleMain
#include "GDSmartTemplate_NeverExist.cpp"
#undef main
#include "GDST_Bridge.cpp"
#include "GDST_Editor_Prototype.cpp"
// The retired GDST_Texture_F5.cpp is intentionally NOT compiled.
extern "C" __declspec(dllexport) int __cdecl GDST_RunReconstructionTests() {
    const char* args[]={"GDST","--test"};
    return GDST_ReconstructionConsoleMain(2,const_cast<char**>(args));
}
extern "C" __declspec(dllexport) unsigned __cdecl GDST_IntegratedVersion(){return 2;}
