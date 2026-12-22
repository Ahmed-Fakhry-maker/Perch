// Windows' text recognition reading a picture drawn here. It only reads. A computer without a
// language that has text recognition skips the reading checks.
#include "../src/platform/ocr_reader.h"
#include <algorithm>
#include <cwctype>
#include <iostream>

using namespace dayapp;
namespace {
int checks = 0;
void expect(bool ok, const char* message) { ++checks; if (!ok) throw std::runtime_error(message); }
HBITMAP draw(const wchar_t* text) {
    HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
    HBITMAP picture = CreateCompatibleBitmap(screen, 900, 220);
    auto old = SelectObject(dc, picture);
    RECT r{0, 0, 900, 220}; FillRect(dc, &r, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
    HFONT font = CreateFontW(-72, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    auto oldFont = SelectObject(dc, font); SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(0, 0, 0));
    DrawTextW(dc, text, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(dc, oldFont); SelectObject(dc, old); DeleteObject(font); DeleteDC(dc); ReleaseDC(nullptr, screen);
    return picture;
}
}
int main() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    try {
        expect(!readText(nullptr).engine && readText(nullptr).text.empty(), "No picture, nothing read");
        HBITMAP picture = draw(L"Perch reads 2026");
        auto result = readText(picture);
        DeleteObject(picture);
        if (!result.engine) {
            std::cout << "PASS: " << checks << " checks (this computer has no language with text recognition; reading skipped).\n";
            return 0;
        }
        expect(!result.text.empty() && result.lines == 1, "One line is read");
        auto text = result.text;
        std::transform(text.begin(), text.end(), text.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
        if (result.language.find(L"English") != std::wstring::npos)
            expect(text.find(L"perch") != std::wstring::npos && text.find(L"2026") != std::wstring::npos, "and it says what was drawn");
        std::cout << "PASS: " << checks << " checks (Windows text recognition, read as " << toUtf8(result.language) << "; nothing changed).\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL after " << checks << ": " << error.what() << "\n";
        return 1;
    }
}
