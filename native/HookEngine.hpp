#pragma once
// A deliberately version-specific x64 hook installer. It relocates only the
// complete instructions listed in HookManifest.hpp; it is NOT a generic decoder.
#include <windows.h>
#include <tlhelp32.h>
#include <array>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include "GameABI.hpp"
#include "HookManifest.hpp"

namespace neverexist::native {
struct HookBinding { void* replacement = nullptr; void* original = nullptr; };
inline unsigned char* trampolineArena = nullptr; // pinned for the process lifetime
inline PRUNTIME_FUNCTION unwindTable = nullptr;
inline constexpr std::size_t kArenaBytes = 65536;
inline constexpr unsigned kSlotBytes = 512;

inline void absoluteJump(unsigned char* destination, const void* target) noexcept {
    // jmp qword ptr [rip+0] ; address. No volatile register or flag is destroyed.
    const unsigned char instruction[6] = {0xff,0x25,0,0,0,0};
    std::memcpy(destination, instruction, sizeof(instruction));
    const auto address = reinterpret_cast<std::uintptr_t>(target);
    std::memcpy(destination+6, &address, sizeof(address));
}
inline unsigned char* allocateNearGame() noexcept {
    SYSTEM_INFO system{};
    GetSystemInfo(&system);
    const auto granularity = static_cast<std::uintptr_t>(system.dwAllocationGranularity);
    if (!granularity || (granularity & (granularity-1)) != 0) return nullptr;
    const auto center = gameBase & ~(granularity-1);
    constexpr std::uintptr_t reach = 0x60000000ULL;
    for (std::uintptr_t distance = granularity; distance < reach; distance += granularity) {
        const std::array<std::uintptr_t,2> addresses{
            center > distance ? center-distance : 0, center+distance};
        for (const auto address : addresses) {
            if (address < granularity || address > (std::numeric_limits<std::uintptr_t>::max)()-kArenaBytes)
                continue;
            MEMORY_BASIC_INFORMATION region{};
            if (VirtualQuery(reinterpret_cast<void*>(address), &region, sizeof(region)) != sizeof(region) ||
                region.State != MEM_FREE) continue;
            const auto end = reinterpret_cast<std::uintptr_t>(region.BaseAddress) + region.RegionSize;
            if (end < address || end-address < kArenaBytes) continue;
            auto* allocated = static_cast<unsigned char*>(VirtualAlloc(reinterpret_cast<void*>(address),
                kArenaBytes, MEM_RESERVE|MEM_COMMIT, PAGE_READWRITE));
            if (allocated) return allocated;
        }
    }
    return nullptr;
}

class FrozenThreads {
    struct Entry { HANDLE handle = nullptr; DWORD id = 0; bool suspended = false; };
    std::array<Entry,1024> entries_{};
    unsigned count_ = 0;
    DWORD process_ = GetCurrentProcessId();
    DWORD current_ = GetCurrentThreadId();
public:
    FrozenThreads() = default;
    FrozenThreads(const FrozenThreads&) = delete;
    FrozenThreads& operator=(const FrozenThreads&) = delete;
    ~FrozenThreads() { resume(); }
    void resume() noexcept {
        for (unsigned i=0;i<count_;++i) {
            auto& entry=entries_[i];
            if (entry.suspended) { ResumeThread(entry.handle); entry.suspended=false; }
            if (entry.handle) { CloseHandle(entry.handle); entry.handle=nullptr; }
        }
        count_=0;
    }
    bool collectAndFreeze() noexcept {
        // Take the toolhelp snapshot BEFORE suspending anything: Windows snapshot
        // implementation can allocate memory. Repeating snapshots while another
        // thread holds a heap lock can deadlock, even without STL allocations here.
        HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0);
        if(snapshot==INVALID_HANDLE_VALUE)return false;
        THREADENTRY32 entry{};entry.dwSize=sizeof(entry);
        bool ok=true;
        if(Thread32First(snapshot,&entry))do {
            if(entry.th32OwnerProcessID!=process_ || entry.th32ThreadID==current_)continue;
            if(count_==entries_.size()){ok=false;break;}
            HANDLE handle=OpenThread(THREAD_SUSPEND_RESUME|THREAD_GET_CONTEXT|THREAD_SET_CONTEXT|
                                     THREAD_QUERY_INFORMATION|SYNCHRONIZE,FALSE,entry.th32ThreadID);
            if(!handle){if(GetLastError()==ERROR_INVALID_PARAMETER)continue;ok=false;break;}
            entries_[count_++]={handle,entry.th32ThreadID,false};
        }while(Thread32Next(snapshot,&entry));
        else ok=false;
        CloseHandle(snapshot);
        if(!ok)return false;
        for(unsigned i=0;i<count_;++i) {
            auto& thread=entries_[i];
            if(SuspendThread(thread.handle)==static_cast<DWORD>(-1)) {
                if(WaitForSingleObject(thread.handle,0)==WAIT_OBJECT_0)continue;
                return false;
            }
            thread.suspended=true;
        }
        return true;
    }
    bool redirectInstructionPointers() noexcept {
        for(unsigned i=0;i<count_;++i) {
            if(!entries_[i].suspended)continue;
            CONTEXT context{};context.ContextFlags=CONTEXT_CONTROL;
            if(!GetThreadContext(entries_[i].handle,&context))return false;
            for(unsigned h=0;h<kHookCount;++h) {
                const auto begin=gameBase+kHookSpecs[h].rva;
                if(context.Rip>=begin && context.Rip<begin+kHookSpecs[h].length) {
                    context.Rip=reinterpret_cast<DWORD64>(trampolineArena+h*kSlotBytes)+(context.Rip-begin);
                    if(!SetThreadContext(entries_[i].handle,&context))return false;
                    break;
                }
            }
        }
        return true;
    }
};

inline bool prepareHooks(std::array<HookBinding,kHookCount>& bindings, std::string& error) {
    for(unsigned i=0;i<kHookCount;++i) {
        const auto& spec=kHookSpecs[i];
        unsigned char bytes[32]{};
        if(!bindings[i].replacement || spec.length>sizeof(bytes) ||
           !safeCopy(bytes,reinterpret_cast<void*>(gameBase+spec.rva),spec.length) ||
           std::memcmp(bytes,spec.prefix,spec.length)!=0) {
            error=std::string("Unrecognized or already patched prologue: ")+spec.name;
            return false;
        }
    }
    trampolineArena=allocateNearGame();
    if(!trampolineArena){error="Could not allocate a nearby trampoline arena";return false;}
    unwindTable=reinterpret_cast<PRUNTIME_FUNCTION>(trampolineArena+0xf000);
    for(unsigned i=0;i<kHookCount;++i) {
        const auto& spec=kHookSpecs[i];
        auto* slot=trampolineArena+i*kSlotBytes;
        std::memcpy(slot,spec.prefix,spec.length);
        for(unsigned j=0;j<spec.relocationCount;++j) {
            const auto& r=spec.relocations[j];
            auto target=gameBase+r.targetRva;
            if(r.targetRva>=spec.rva && r.targetRva<spec.rva+spec.length)
                target=reinterpret_cast<std::uintptr_t>(slot)+(r.targetRva-spec.rva);
            const auto from=reinterpret_cast<std::uintptr_t>(slot)+r.instructionEnd;
            const auto displacement=static_cast<std::int64_t>(target)-static_cast<std::int64_t>(from);
            if(displacement<(std::numeric_limits<std::int32_t>::min)() ||
               displacement>(std::numeric_limits<std::int32_t>::max)()) {
                error=std::string("Trampoline relocation out of range: ")+spec.name;return false;
            }
            const auto d=static_cast<std::int32_t>(displacement);
            std::memcpy(slot+r.offset,&d,sizeof(d));
        }
        absoluteJump(slot+spec.length,reinterpret_cast<void*>(gameBase+spec.rva+spec.length));
        if(spec.unwindLength>128){error="Unwind record exceeds reserved capacity";return false;}
        std::memcpy(slot+64,spec.unwind,spec.unwindLength);
        unwindTable[i].BeginAddress=i*kSlotBytes;
        unwindTable[i].EndAddress=i*kSlotBytes+spec.length+14;
        unwindTable[i].UnwindData=i*kSlotBytes+64;
        bindings[i].original=slot;
    }
    if(!RtlAddFunctionTable(unwindTable,kHookCount,reinterpret_cast<DWORD64>(trampolineArena))) {
        error="RtlAddFunctionTable failed";return false;
    }
    DWORD oldProtection=0;
    if(!VirtualProtect(trampolineArena,kArenaBytes,PAGE_EXECUTE_READ,&oldProtection)) {
        error="Could not protect trampoline arena as executable/read-only";return false;
    }
    FlushInstructionCache(GetCurrentProcess(),trampolineArena,kArenaBytes);
    return true;
}

inline bool activateHooks(const std::array<HookBinding,kHookCount>& bindings, std::string& error) {
    FrozenThreads freeze;
    if(!freeze.collectAndFreeze()){freeze.resume();error="Could not suspend the game's threads safely";return false;}
    // Validate ALL targets, then make ALL pages writable BEFORE writing any hook.
    // Multiple targets can share one page: restore protections in reverse order.
    std::array<DWORD,kHookCount> protections{};
    unsigned protectedCount=0;
    const char* failure=nullptr;
    for(unsigned i=0;i<kHookCount;++i) {
        const auto& spec=kHookSpecs[i];
        if(std::memcmp(reinterpret_cast<void*>(gameBase+spec.rva),spec.prefix,spec.length)!=0) {
            failure="Prologue changed during hook installation";break;
        }
    }
    if(!failure)for(unsigned i=0;i<kHookCount;++i) {
        const auto& spec=kHookSpecs[i];
        if(!VirtualProtect(reinterpret_cast<void*>(gameBase+spec.rva),spec.length,
                           PAGE_EXECUTE_READWRITE,&protections[i])) {
            failure="Cannot make every hook target writable; no patches installed";break;
        }
        ++protectedCount;
    }
    if(!failure && !freeze.redirectInstructionPointers())
        failure="Could not redirect a thread in a hook prologue; no patches installed";
    if(!failure)for(unsigned i=0;i<kHookCount;++i) {
        const auto& spec=kHookSpecs[i];
        auto* target=reinterpret_cast<unsigned char*>(gameBase+spec.rva);
        unsigned char patch[32]{};
        std::memset(patch,0x90,spec.length);
        absoluteJump(patch,bindings[i].replacement);
        std::memcpy(target,patch,spec.length);
        FlushInstructionCache(GetCurrentProcess(),target,spec.length);
    }
    bool protectionsRestored=true;
    while(protectedCount) {
        --protectedCount;
        const auto& spec=kHookSpecs[protectedCount];
        DWORD unused=0;
        if(!VirtualProtect(reinterpret_cast<void*>(gameBase+spec.rva),spec.length,
                           protections[protectedCount],&unused))protectionsRestored=false;
    }
    freeze.resume();
    if(failure){error=failure;return false;}
    // Hooks are already installed transactionally. A protection-restoration error
    // must not be misreported as "no hooks installed" or prompt a second install.
    if(!protectionsRestored)error="Hooks installed, but at least one code page protection could not be restored";
    return true;
}
} // namespace neverexist::native
