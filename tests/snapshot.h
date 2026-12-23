#pragma once
#include "../src/platform/windows_util.h"
#include <gdiplus.h>
#include <string>
#include <vector>

// With PERCH_SNAPSHOTS set to a folder, saves a picture of a window there, to look at by eye.
inline void snapshot(HWND window, const wchar_t* name) {
    wchar_t folder[MAX_PATH]{};
    if (!window || !GetEnvironmentVariableW(L"PERCH_SNAPSHOTS", folder, MAX_PATH)) return;
    UINT count = 0, size = 0; Gdiplus::GetImageEncodersSize(&count, &size);
    std::vector<BYTE> buffer(size); auto encoders = reinterpret_cast<Gdiplus::ImageCodecInfo*>(buffer.data());
    if (!size || Gdiplus::GetImageEncoders(count, size, encoders) != Gdiplus::Ok) return;
    const CLSID* png = nullptr;
    for (UINT i = 0; i < count; ++i) if (std::wstring(encoders[i].MimeType) == L"image/png") png = &encoders[i].Clsid;
    RedrawWindow(window, nullptr, nullptr, RDW_UPDATENOW | RDW_ALLCHILDREN);
    RECT r{}; GetWindowRect(window, &r);
    HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
    HBITMAP bitmap = CreateCompatibleBitmap(screen, r.right - r.left, r.bottom - r.top); auto old = SelectObject(dc, bitmap);
    PrintWindow(window, dc, 2); // PW_RENDERFULLCONTENT: this window only, never what is behind it
    SelectObject(dc, old);
    if (png) { Gdiplus::Bitmap image(bitmap, nullptr); image.Save((std::wstring(folder) + L"\\" + name + L".png").c_str(), png); }
    DeleteObject(bitmap); DeleteDC(dc); ReleaseDC(nullptr, screen);
}
