#pragma once
#include "windows_util.h"
#include <vector>

namespace dayapp {
// Opens the Windows share window for these files, as Share in File Explorer does. Returns false
// when Windows offers none for them.
bool shareFiles(HWND owner, const std::vector<std::wstring>& paths);
}
