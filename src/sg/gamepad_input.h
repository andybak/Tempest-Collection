#pragma once
#include <windows.h>

namespace sgstereo {
// Existing pads receive merged XR input. If no pad enumerates, expose an in-process pad.
bool MergeGamepad(DWORD size, void* data, bool valid);
void InstallVirtualGamepad(void* direct_input, REFIID iid, void (*logger)(const char*, ...));
}  // namespace sgstereo
