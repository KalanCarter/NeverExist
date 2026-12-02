#pragma once
// TEST ONLY. Declaration stubs for Linux syntax/adapter tests, NOT a Windows SDK.
#include <cstddef>
#include <cstdint>
#include <cwchar>
#ifndef _WIN32
#define __fastcall __attribute__((ms_abi))
#define __cdecl __attribute__((ms_abi))
#define __declspec(x)
#define WINAPI __attribute__((ms_abi))
#define APIENTRY WINAPI
#endif
using BOOL=int;using BYTE=unsigned char;using WORD=std::uint16_t;using DWORD=std::uint32_t;using LONG=std::int32_t;using DWORD64=std::uint64_t;using ULONG_PTR=std::uintptr_t;using SIZE_T=std::size_t;using HANDLE=void*;using HMODULE=void*;using HINSTANCE=void*;using LPVOID=void*;using LPCVOID=const void*;using LPCWSTR=const wchar_t*;using LPWSTR=wchar_t*;using LPCSTR=const char*;using INT_PTR=std::intptr_t;using FARPROC=void(*)();using LPTHREAD_START_ROUTINE=DWORD(WINAPI*)(void*);
constexpr BOOL FALSE=0,TRUE=1;
#define INVALID_HANDLE_VALUE ((HANDLE)(std::intptr_t)-1)
#define MAX_PATH 260
#define PAGE_NOACCESS 1
#define PAGE_READONLY 2
#define PAGE_READWRITE 4
#define PAGE_EXECUTE 16
#define PAGE_EXECUTE_READ 32
#define PAGE_EXECUTE_READWRITE 64
#define PAGE_EXECUTE_WRITECOPY 128
#define PAGE_GUARD 256
#define MEM_COMMIT 0x1000
#define MEM_RESERVE 0x2000
#define MEM_RELEASE 0x8000
#define MEM_FREE 0x10000
#define THREAD_SUSPEND_RESUME 2
#define THREAD_GET_CONTEXT 8
#define THREAD_SET_CONTEXT 16
#define THREAD_QUERY_INFORMATION 64
#define SYNCHRONIZE 0x100000
#define CONTEXT_CONTROL 0x100001
#define ERROR_INVALID_PARAMETER 87
#define WAIT_OBJECT_0 0
#define WAIT_TIMEOUT 258
#define GET_MODULE_HANDLE_EX_FLAG_PIN 1
#define GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT 2
#define GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS 4
#define FILE_APPEND_DATA 4
#define FILE_SHARE_READ 1
#define FILE_SHARE_WRITE 2
#define OPEN_ALWAYS 4
#define FILE_ATTRIBUTE_NORMAL 128
#define FILE_ATTRIBUTE_DIRECTORY 16
#define INVALID_FILE_ATTRIBUTES 0xffffffffu
#define MB_OK 0
#define MB_ICONERROR 16
#define DLL_PROCESS_ATTACH 1
#define IMAGE_DOS_SIGNATURE 0x5a4d
#define IMAGE_NT_SIGNATURE 0x4550
#define IMAGE_FILE_MACHINE_AMD64 0x8664
#define IMAGE_NT_OPTIONAL_HDR64_MAGIC 0x20b
#define FORMAT_MESSAGE_ALLOCATE_BUFFER 0x100
#define FORMAT_MESSAGE_FROM_SYSTEM 0x1000
#define FORMAT_MESSAGE_IGNORE_INSERTS 0x200
#define PROCESS_CREATE_THREAD 2
#define PROCESS_QUERY_INFORMATION 0x400
#define PROCESS_VM_OPERATION 8
#define PROCESS_VM_WRITE 0x20
#define PROCESS_VM_READ 0x10
#define SW_SHOWNORMAL 1
struct MEMORY_BASIC_INFORMATION{void* BaseAddress;void* AllocationBase;DWORD AllocationProtect;std::size_t RegionSize;DWORD State;DWORD Protect;DWORD Type;};
struct SYSTEM_INFO{DWORD placeholder[7];DWORD dwAllocationGranularity;};
struct CONTEXT{DWORD ContextFlags;DWORD64 Rip;};
struct RUNTIME_FUNCTION{DWORD BeginAddress;DWORD EndAddress;DWORD UnwindData;};using PRUNTIME_FUNCTION=RUNTIME_FUNCTION*;
struct IMAGE_DOS_HEADER{WORD e_magic;BYTE padding[58];LONG e_lfanew;};
struct IMAGE_FILE_HEADER{WORD Machine;WORD NumberOfSections;DWORD TimeDateStamp;DWORD extra[4];};
struct IMAGE_OPTIONAL_HEADER64{WORD Magic;BYTE unused[54];DWORD SizeOfImage;};
struct IMAGE_NT_HEADERS64{DWORD Signature;IMAGE_FILE_HEADER FileHeader;IMAGE_OPTIONAL_HEADER64 OptionalHeader;};
extern "C" {
SIZE_T VirtualQuery(LPCVOID,MEMORY_BASIC_INFORMATION*,SIZE_T);
void GetSystemInfo(SYSTEM_INFO*);
LPVOID VirtualAlloc(LPVOID,SIZE_T,DWORD,DWORD);
BOOL VirtualProtect(LPVOID,SIZE_T,DWORD,DWORD*);
BOOL FlushInstructionCache(HANDLE,LPCVOID,SIZE_T);
DWORD GetCurrentProcessId();DWORD GetCurrentThreadId();HANDLE GetCurrentProcess();DWORD GetLastError();
HANDLE OpenThread(DWORD,BOOL,DWORD);DWORD SuspendThread(HANDLE);DWORD ResumeThread(HANDLE);BOOL CloseHandle(HANDLE);DWORD WaitForSingleObject(HANDLE,DWORD);BOOL GetThreadContext(HANDLE,CONTEXT*);BOOL SetThreadContext(HANDLE,const CONTEXT*);
BOOL RtlAddFunctionTable(PRUNTIME_FUNCTION,DWORD,DWORD64);
DWORD GetModuleFileNameW(HMODULE,LPWSTR,DWORD);HMODULE GetModuleHandleW(LPCWSTR);BOOL GetModuleHandleExW(DWORD,LPCWSTR,HMODULE*);
HANDLE CreateFileW(LPCWSTR,DWORD,DWORD,LPVOID,DWORD,DWORD,HANDLE);BOOL WriteFile(HANDLE,LPCVOID,DWORD,DWORD*,LPVOID);
int MessageBoxA(HANDLE,LPCSTR,LPCSTR,unsigned);LONG InterlockedCompareExchange(volatile LONG*,LONG,LONG);HANDLE CreateThread(LPVOID,SIZE_T,LPTHREAD_START_ROUTINE,LPVOID,DWORD,DWORD*);
DWORD GetFileAttributesW(LPCWSTR);HANDLE OpenProcess(DWORD,BOOL,DWORD);FARPROC GetProcAddress(HMODULE,LPCSTR);DWORD FormatMessageW(DWORD,LPCVOID,DWORD,DWORD,LPWSTR,DWORD,LPVOID);LPVOID LocalFree(LPVOID);void Sleep(DWORD);
LPVOID VirtualAllocEx(HANDLE,LPVOID,SIZE_T,DWORD,DWORD);BOOL VirtualFreeEx(HANDLE,LPVOID,SIZE_T,DWORD);BOOL WriteProcessMemory(HANDLE,LPVOID,LPCVOID,SIZE_T,SIZE_T*);HANDLE CreateRemoteThread(HANDLE,LPVOID,SIZE_T,LPTHREAD_START_ROUTINE,LPVOID,DWORD,DWORD*);
}
inline int _wcsicmp(const wchar_t*a,const wchar_t*b){return wcscasecmp(a,b);}
