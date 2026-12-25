// The game without fastfood2.exe: gives the places of the original's variables their first values, and native code to everything in the tables that
// native code still looks up there. Decision 0 in docs/architecture-decisions.md.
#include "port/without_program.h"
#include "core/log.h"
#include "port/port.h"
#include "sim/changed_area.h"
#include "sim/host.h"
#include "sim/list.h"
#include "sim/lock.h"

namespace pc2::port {
using namespace guest;
namespace {
// ---- objects that are deleted through the table of their class -------------------------------------------------------------------
template <addr kDestructor> void deleting(Call& c) {        // 0: a class that owns nothing
    if constexpr (kDestructor) thiscall(kDestructor, c.r.ecx);
    if (c.args[0] & 1) sim::host().release(ptr(c.r.ecx));
    c.r.eax = c.r.ecx;
}
void delete_list(Call& c) {
    ref<sim::List>(c.r.ecx).destroy();
    deleting<0>(c);
}
void delete_changed_area(Call& c) {
    sim::host().release(ref<sim::ChangedArea>(c.r.ecx).spans().get());
    deleting<0>(c);
}
constexpr Replacement kDeleting[] = {
    {0x401020, "delete account", {0x56, 0x8b, 0xf1, 0xe8, 0x48}, deleting<0>, 4, true},
    {0x4012e0, "delete lock", {0x56, 0x8b, 0xf1, 0xe8, 0x18}, deleting<0x401300>, 4, true},
    {0x401420, "delete list", {0x56, 0x8b, 0xf1, 0xe8, 0x58}, delete_list, 4, true},
    {0x401a00, "delete archives", {0x56, 0x8b, 0xf1, 0xe8, 0x18}, deleting<0x401a20>, 4, true},
    {0x402ef0, "delete names", {0x56, 0x8b, 0xf1, 0xe8, 0xe8}, deleting<0x402fe0>, 4, true},
    {0x403350, "delete list entry", {0x56, 0x8b, 0xf1, 0xe8, 0x28}, deleting<0x403480>, 4, true},
    {0x403a40, "delete timers", {0x56, 0x8b, 0xf1, 0xe8, 0x18}, deleting<0x403a60>, 4, true},
    {0x4d1b80, "delete topping", {0x56, 0x8b, 0xf1, 0xe8, 0x18}, deleting<0>, 4, true},
    {0x4d1d80, "delete building", {0x56, 0x8b, 0xf1, 0xe8, 0x78}, deleting<0x4d2200>, 4, true},
    {0x4d3240, "delete car", {0x56, 0x8b, 0xf1, 0xe8, 0x38}, deleting<0x4d3280>, 4, true},
    {0x4d3710, "delete employee", {0x56, 0x8b, 0xf1, 0xe8, 0x68}, deleting<0>, 4, true},
    {0x4d47e0, "delete city", {0x56, 0x8b, 0xf1, 0xe8, 0xd8}, deleting<0x4d73c0>, 4, true},
    {0x4dd2e0, "delete clock", {0x56, 0x8b, 0xf1, 0xe8, 0x88}, deleting<0x4dd670>, 4, true},
    {0x4e4030, "delete type of furniture", {0x56, 0x8b, 0xf1, 0xe8, 0x18}, deleting<0>, 4, true},
    {0x4e47c0, "delete ingredient", {0x56, 0x8b, 0xf1, 0xe8, 0x58}, deleting<0>, 4, true},
    {0x4e5da0, "delete furniture", {0x56, 0x8b, 0xf1, 0xe8, 0x38}, deleting<0>, 4, true},
    {0x4e9d70, "delete sprite library", {0x56, 0x8b, 0xf1, 0xe8, 0xb8}, deleting<0x4e9e30>, 4, true},
    {0x4eade0, "delete map", {0x56, 0x8b, 0xf1, 0xe8, 0x68}, deleting<0x4eb350>, 4, true},
    {0x4f5e20, "delete goals", {0x56, 0x8b, 0xf1, 0xe8, 0x18}, deleting<0>, 4, true},
    {0x4f6db0, "delete computer players", {0x56, 0x8b, 0xf1, 0xe8, 0x68}, deleting<0x4fc720>, 4, true},
    {0x504980, "delete person", {0x56, 0x8b, 0xf1, 0xe8, 0x98}, deleting<0x504a20>, 4, true},
    {0x50fdd0, "delete recipe", {0x56, 0x8b, 0xf1, 0xe8, 0x38}, deleting<0x510c10>, 4, true},
    {0x513d30, "delete warehouse", {0x56, 0x8b, 0xf1, 0xe8, 0xa8}, deleting<0x513fe0>, 4, true},
    {0x532c20, "delete animations", {0x56, 0x8b, 0xf1, 0xe8, 0xc8}, deleting<0x5335f0>, 4, true},
    {0x534db0, "delete changed area", {0x56, 0x8b, 0xf1, 0xe8, 0x18}, delete_changed_area, 4, true},
    {0x536140, "delete picture", {0x56, 0x8b, 0xf1, 0xe8, 0x08}, deleting<0x537350>, 4, true},
    {0x537d60, "delete surface", {0x56, 0x8b, 0xf1, 0xe8, 0x18}, deleting<0x538a80>, 4, true},
    {0x53a1f0, "delete image", {0x56, 0x8b, 0xf1, 0xe8, 0x18}, deleting<0>, 4, true},
    {0x53c7d0, "delete sprite", {0x56, 0x8b, 0xf1, 0xe8, 0x68}, deleting<0x53cf40>, 4, true},
};
// Every table begins with the function that deletes an object. Native code calls no other one of them.
constexpr ClassTable kClasses[] = {
    {0x55c2e0, 0x401020}, {0x55c2e8, 0x4012e0}, {0x55c2ec, 0x401420}, {0x55c2f0, 0x401a00}, {0x55c2f4, 0x402ef0}, {0x55c2f8, 0x403350},
    {0x55c308, 0x403a40}, {0x55c30c, 0x476fe0}, {0x55c44c, 0x4817a0}, {0x55c4e8, 0x4d1b80}, {0x55c4ec, 0x4d1d80}, {0x55c4f8, 0x4d3240},
    {0x55c4fc, 0x4d3710}, {0x55c500, 0x4d47e0}, {0x55c564, 0x4dd2e0}, {0x55c568, 0x4dd8d0}, {0x55c5a0, 0x4e4030}, {0x55c5a4, 0x4e4320},
    {0x55c5b8, 0x4e47c0}, {0x55c5bc, 0x4e5da0}, {0x55c5d0, 0x4e9d70}, {0x55c5d4, 0x4eade0}, {0x55c5e8, 0x4f5e20}, {0x55c618, 0x4f6db0},
    {0x55c660, 0x501a10}, {0x55c664, 0x501b50}, {0x55c668, 0x504980}, {0x55c684, 0x50e9c0}, {0x55c688, 0x50f670}, {0x55c698, 0x50fdd0}, {0x55c700, 0x513d30}, {0x55c704, 0x51f210},
    {0x55c720, 0x520af0}, {0x55c73c, 0x521160}, {0x55c758, 0x5221c0}, {0x55c774, 0x522ed0}, {0x55c778, 0x523590}, {0x55c78c, 0x529140},
    {0x55c7b0, 0x52b210}, {0x55c7cc, 0x52bd50}, {0x55c7e8, 0x52d690}, {0x55c804, 0x52e510}, {0x55c808, 0x52e9b0}, {0x55c80c, 0x532c20},
    {0x55c810, 0x534db0}, {0x55c814, 0x536140}, {0x55c818, 0x537d60}, {0x55c828, 0x53a1f0}, {0x55c82c, 0x53c7d0}, {0x55cb40, 0x54a8c0},
    {0x55cb44, 0x54b620},
};

// ---- functions of the system -----------------------------------------------------------------------------------------------------
constexpr Import kImports[] = {
    {0x55c06c, "kernel32", "FindNextFileA"}, {0x55c070, "kernel32", "FindFirstFileA"}, {0x55c0b0, "kernel32", "FindClose"},
    {0x55c054, "kernel32", "QueryPerformanceCounter"}, {0x55c058, "kernel32", "SetFileAttributesA"}, {0x55c05c, "kernel32", "GetLocalTime"},
    {0x55c060, "kernel32", "GetTimeFormatA"}, {0x55c064, "kernel32", "GetFileAttributesA"}, {0x55c078, "kernel32", "QueryPerformanceFrequency"},
    {0x55c088, "kernel32", "WaitForMultipleObjects"}, {0x55c08c, "kernel32", "Sleep"}, {0x55c090, "kernel32", "WaitForSingleObject"},
    {0x55c094, "kernel32", "SetEvent"}, {0x55c098, "kernel32", "CreateFileA"}, {0x55c09c, "kernel32", "CreateEventA"},
    {0x55c0a4, "kernel32", "SetFilePointer"}, {0x55c0a8, "kernel32", "CloseHandle"}, {0x55c0ac, "kernel32", "GetDateFormatA"},
    {0x55c174, "kernel32", "InitializeCriticalSection"}, {0x55c1c0, "kernel32", "DeleteCriticalSection"}, {0x55c1e0, "user32", "DispatchMessageA"},
    {0x55c1fc, "user32", "SetCursorPos"}, {0x55c228, "user32", "ClientToScreen"}, {0x55c24c, "user32", "ScreenToClient"},
    {0x55c254, "user32", "SetClassLongA"}, {0x55c258, "user32", "GetAsyncKeyState"}, {0x55c25c, "user32", "MessageBeep"}, {0x55c264, "user32", "PostMessageA"},
    {0x55c278, "user32", "LoadCursorA"}, {0x55c294, "winmm", "timeGetTime"}, {0x55c29c, "binkw32", "_BinkOpenDirectSound@4"},
    {0x55c2ac, "binkw32", "_BinkWait@4"}, {0x55c2b4, "binkw32", "_BinkGoto@12"}, {0x55c2b8, "binkw32", "_BinkClose@4"},
    {0x55c2bc, "binkw32", "_BinkSetSoundSystem@8"}, {0x55c2c0, "binkw32", "_BinkOpen@8"},
};

// ---- variables -------------------------------------------------------------------------------------------------------------------
constexpr StartValue kValues[] = {
    {0x55cc38, 0x1a4},                                      // how files are shared; for the C library
    {0x56386c, 21},                                         // the first page: MenuPage::Main
    {0x563870, 1},                                          // a right click turns the ingredient
    {0x567da0, uint32_t(-1)}, {0x568404, uint32_t(-1)},     // no letter has been asked about, no button of the furniture page is chosen
    {0x568310, '?' * 0x010101},                             // the name of an unknown role: "???"
    {0x56adec, 2},                                          // FurnitureTool::Look
    // Pages of a restaurant: all curves are shown, no line of a list is marked, no subject is chosen
    {0x568628, 1}, {0x56862c, 1}, {0x568630, 1}, {0x568634, 1}, {0x56aa68, 1}, {0x56aa6c, 1}, {0x56aa70, 1}, {0x56aa74, 1},
    {0x568728, uint32_t(-1)}, {0x56872c, uint32_t(-1)}, {0x568790, 3}, 
    {0x568910, 1}, {0x568914, uint32_t(-1)}, {0x568af8, 1}, {0x568af4, uint32_t(-1)}, {0x568994, uint32_t(-1)}, {0x5689f0, 1}, {0x568b48, 1}, {0x568bdc, 1},
    // Pages of a town and its companies: the same
    {0x568c78, 70}, {0x568d00, uint32_t(-1)}, {0x568ef0, uint32_t(-1)}, {0x568ef4, uint32_t(-1)}, {0x5692d0, uint32_t(-1)}, {0x56a800, uint32_t(-1)},
    {0x569354, uint32_t(-9999)}, {0x569358, uint32_t(-1)}, {0x56951c, uint32_t(-1)}, {0x56a68c, uint32_t(-1)}, {0x56a6d0, uint32_t(-1)}, {0x56a6d4, uint32_t(-1)},
    {0x56a6d8, uint32_t(-1)}, {0x56a7d4, uint32_t(-1)}, {0x56a644, 0x01010101}, {0x56a648, 0x0101}, {0x56a734, 0x01010101}, {0x56a738, 0x01010101}, {0x56a73c, 1},
    {0x56a760, 1}, {0x56a764, 1}, {0x56a768, 1}, {0x56a76c, 1}, {0x56a770, 1}, {0x56a774, 1}, {0x56a778, 1}, {0x56a77c, 1}, {0x56a780, 1}, {0x56a784, 1},
    {0x56a788, 1}, {0x56a78c, 1}, {0x56a790, 1}, {0x56a794, 1}, {0x56a798, 1}, {0x56a79c, 1}, {0x56a7a0, 1}, {0x56a7a4, 1}, {0x56a7a8, 1}, {0x56a7ac, 1},
    {0x56b154, uint32_t(-1)}, {0x56b270, uint32_t(-1)},     // no line of a list is marked, no subject of the results is chosen
    {0x56b250, 0x01010101}, {0x56b254, 0x0101},             // the curves of all six companies are shown
    {0x56b40c, 1},                                          // busy: the opening films
    {0x571950, 596}, {0x571954, 551}, {0x571958, 596}, {0x57195c, 551}, {0x571960, 3}, {0x571964, 5},   // view of a map and its buffer; columns and rows of cells around it
    {0x5719a8, 0xffff}, {0x5719ac, 0xffff}, {0x5719b0, uint32_t(-1)}, {0x5719b4, uint32_t(-1)},         // area of a piece of furniture that is being placed: none
    {0x574734, 800}, {0x574738, 600},                       // screen
    {0x575090, 1}, {0x575094, 10'000}, {0x575098, 5'000}, {0x57509c, 5'000},                            // SoundOptions
};
// What the original makes before its first function runs.
void create_globals() {
    for (const addr lock : {0x579af0u, 0x584180u, 0x584248u, 0x5842a0u, 0x585520u}) ref<sim::Lock>(lock).create();
    for (const addr list : {0x57c590u, 0x57de38u}) ref<sim::List>(list).create(0);
}
} // namespace

std::span<const Replacement> deleting_functions() { return kDeleting; }
std::span<const ClassTable> class_tables() { return kClasses; }
std::span<const Import> imports() { return kImports; }
std::span<const StartValue> start_values() { return kValues; }

bool begin_without_program(std::string& error) {
    if (!guest::begin_without_program(error)) return false;
    std::memset(ptr(kProgramTables), 0xcc, kProgramTablesEnd - kProgramTables);     // calls through a table that is not here name this
    for (const ClassTable& t : kClasses) ref<addr>(t.table) = t.deletes;
    for (const Import& i : kImports) ref<addr>(i.slot) = find_export(i.library, i.name);
    for (const StartValue& v : kValues) ref<uint32_t>(v.variable) = v.value;
    install(kDeleting);
    install_library();
    return true;
}
bool start_without_program(uint32_t stack_bytes, std::string& error) {
    constexpr addr kStart = 0x403d90;
    const addr first = make_thunk("start without the program", [](Call& c) {
        create_globals();
        c.r.eax = call(kStart, {0, 0, 0, 0});
    }, 0);
    return guest::start_without_program(first, stack_bytes, error);
}
} // namespace pc2::port
