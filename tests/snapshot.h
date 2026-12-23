#pragma once
#include "../src/platform/windows_util.h"
#include "../src/presentation/theme.h"
#include "fit.h"
#include <gdiplus.h>
#include <string>
#include <vector>

// With PERCH_SNAPSHOTS set to a folder, saves a picture of a window there, to look at by eye.
inline void savePicture(HWND window, const std::wstring& name) {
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
// With PERCH_LOOKS set as well, also shows the open notch in both themes and at each scale, and checks that everything fits.
inline void snapshot(HWND window, const wchar_t* name) {
    if (!window || !GetEnvironmentVariableW(L"PERCH_SNAPSHOTS", nullptr, 0)) return;
    wchar_t kind[40]{}; GetClassNameW(window, kind, 40);
    if (!GetEnvironmentVariableW(L"PERCH_LOOKS", nullptr, 0) || std::wstring(kind) != L"Perch.Notch") { savePicture(window, name); return; }
    int& theme = dayapp::ui::appearance(); const int chosen = theme, scale = static_cast<int>(GetDpiForWindow(window));
    auto fits = [&](int dpi) {
        auto where = dayapp::toUtf8(name) + " at " + std::to_string(dpi); checkControls(window, where, false, dpi);
        for (HWND c = GetWindow(window, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT)) {
            wchar_t part[40]{}; GetClassNameW(c, part, 40);
            if (IsWindowVisible(c) && !wcsncmp(part, L"Perch.", 6)) checkControls(c, where, false, dpi);
        }
    };
    for (int look : {1, 2}) {
        theme = look; SendMessageW(window, WM_SETTINGCHANGE, 0, 0);
        for (int dpi : {96, 120, 144, 192}) {
            SendMessageW(window, 0x02E0 /* WM_DPICHANGED */, MAKEWPARAM(dpi, dpi), 0); fits(dpi);
            RedrawWindow(window, nullptr, nullptr, RDW_UPDATENOW | RDW_ALLCHILDREN); // what is still to be painted, and no more
            GdiFlush(); DwmFlush(); DwmFlush();
            savePicture(window, std::wstring(name) + (look == 1 ? L"-light-" : L"-dark-") + std::to_wstring(dpi));
        }
    }
    theme = chosen; SendMessageW(window, 0x02E0, MAKEWPARAM(scale, scale), 0); SendMessageW(window, WM_SETTINGCHANGE, 0, 0);
}
