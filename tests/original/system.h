#pragma once
// Functions of Windows that the original program calls and native code does not. They use the same files, window and sound as src/win32.
#include "original.h"
#include "win32/internal.h"

namespace pc2::win32 {
void register_kernel32();
void register_files();
void register_locale();
void register_user32();
void register_misc();       // gdi32, advapi32, ole32, comctl32, comdlg32
void register_ddraw();
addr create_direct_sound(); // new IDirectSound object
} // namespace pc2::win32

namespace pc2::original_program {
void change_waiting();      // timing.cpp: before the program starts
}
