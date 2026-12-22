#pragma once
#include "windows_util.h"

namespace dayapp {
struct OcrText {
    bool engine = false;   // Windows can read text in one of the user's languages
    std::wstring text;     // one line per line found
    std::wstring language; // the language it read, by name
    int lines = 0;
};
// Reads the text in a picture with the text recognition built into Windows. It blocks: call it on
// a Worker, in COM's multithreaded apartment. The picture is only read.
OcrText readText(HBITMAP picture);
// A copy of the picture on the clipboard, for the caller to delete, or nullptr.
HBITMAP clipboardPicture(HWND owner);
}
