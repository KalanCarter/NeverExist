#include <Geode/Geode.hpp>

extern "C" void GDST_StartNativeTextTest();
extern "C" unsigned __cdecl GDST_NativeHooksInstalled();

$execute {
    GDST_StartNativeTextTest();
    if (GDST_NativeHooksInstalled() == 16) {
        geode::log::info("NeverExist: all 16 Geode hooks installed");
    } else {
        geode::log::error("NeverExist: initialization failed; see GDST_Runtime.log in {}", geode::Mod::get()->getSaveDir());
    }
}
