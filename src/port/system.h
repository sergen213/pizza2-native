#pragma once
// Functions of Windows and of the film library. Native code calls them through the places in the program's table of imports, and only with system_call():
// it does not compile with a place that is not in this list, and a test of the game as it is shipped looks whether each of them has a function.
#include <algorithm>
#include <initializer_list>
#include <source_location>
#include "runtime/guest.h"

namespace pc2::port {
struct Import { guest::addr slot; const char *library, *name; };
inline constexpr Import kImports[] = {
    {0x55c06c, "kernel32", "FindNextFileA"}, {0x55c070, "kernel32", "FindFirstFileA"}, {0x55c0b0, "kernel32", "FindClose"},
    {0x55c054, "kernel32", "QueryPerformanceCounter"}, {0x55c058, "kernel32", "SetFileAttributesA"}, {0x55c05c, "kernel32", "GetLocalTime"},
    {0x55c060, "kernel32", "GetTimeFormatA"}, {0x55c064, "kernel32", "GetFileAttributesA"}, {0x55c078, "kernel32", "QueryPerformanceFrequency"},
    {0x55c088, "kernel32", "WaitForMultipleObjects"}, {0x55c08c, "kernel32", "Sleep"}, {0x55c090, "kernel32", "WaitForSingleObject"},
    {0x55c094, "kernel32", "SetEvent"}, {0x55c098, "kernel32", "CreateFileA"}, {0x55c09c, "kernel32", "CreateEventA"},
    {0x55c0a4, "kernel32", "SetFilePointer"}, {0x55c0a8, "kernel32", "CloseHandle"}, {0x55c0ac, "kernel32", "GetDateFormatA"},
    {0x55c124, "kernel32", "WriteFile"}, {0x55c12c, "kernel32", "ReadFile"}, {0x55c134, "kernel32", "DeleteFileA"},
    {0x55c174, "kernel32", "InitializeCriticalSection"}, {0x55c1c0, "kernel32", "DeleteCriticalSection"},
    {0x55c1fc, "user32", "SetCursorPos"}, {0x55c228, "user32", "ClientToScreen"}, {0x55c24c, "user32", "ScreenToClient"},
    {0x55c254, "user32", "SetClassLongA"}, {0x55c258, "user32", "GetAsyncKeyState"}, {0x55c25c, "user32", "MessageBeep"}, {0x55c264, "user32", "PostMessageA"},
    {0x55c278, "user32", "LoadCursorA"}, {0x55c294, "winmm", "timeGetTime"}, {0x55c29c, "binkw32", "_BinkOpenDirectSound@4"},
    {0x55c2a0, "binkw32", "_BinkDoFrame@4"}, {0x55c2a4, "binkw32", "_BinkCopyToBuffer@28"}, {0x55c2a8, "binkw32", "_BinkNextFrame@4"},
    {0x55c2ac, "binkw32", "_BinkWait@4"}, {0x55c2b4, "binkw32", "_BinkGoto@12"}, {0x55c2b8, "binkw32", "_BinkClose@4"},
    {0x55c2bc, "binkw32", "_BinkSetSoundSystem@8"}, {0x55c2c0, "binkw32", "_BinkOpen@8"},
};

class SystemFunction {
public:
    consteval SystemFunction(guest::addr slot) : slot_(slot) {
        if (std::ranges::find(kImports, slot, &Import::slot) == std::end(kImports)) throw "not in kImports";
    }
    guest::addr address() const { return guest::ref<guest::addr>(slot_); }
private:
    guest::addr slot_;
};
inline uint32_t system_call(SystemFunction f, std::initializer_list<uint32_t> arguments = {},
    const std::source_location& from = std::source_location::current()) {
    return guest::call(f.address(), arguments, from);
}
} // namespace pc2::port
