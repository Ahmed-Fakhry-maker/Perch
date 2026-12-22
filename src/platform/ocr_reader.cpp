#include "ocr_reader.h"
#include "winrt_wait.h"
#include <windows.media.ocr.h>
#include <windows.graphics.imaging.h>
#include <windows.globalization.h>
#include <MemoryBuffer.h>
#include <algorithm>
#include <cstring>
#include <vector>

using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Wrappers::HStringReference;
namespace Ocr = ABI::Windows::Media::Ocr;
namespace Imaging = ABI::Windows::Graphics::Imaging;
namespace Foundation = ABI::Windows::Foundation;
namespace Collections = ABI::Windows::Foundation::Collections;

namespace dayapp {
namespace {
// The picture as top-down BGRA rows, scaled to fit within largest on its longer side.
std::vector<BYTE> pixels(HBITMAP picture, int width, int height, int w, int h) {
    std::vector<BYTE> result;
    HDC screen = GetDC(nullptr), source = CreateCompatibleDC(screen), target = CreateCompatibleDC(screen);
    BITMAPINFO info{}; info.bmiHeader.biSize = sizeof(info.bmiHeader); info.bmiHeader.biWidth = w; info.bmiHeader.biHeight = -h;
    info.bmiHeader.biPlanes = 1; info.bmiHeader.biBitCount = 32; info.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP scaled = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (scaled && bits) {
        auto oldSource = SelectObject(source, picture), oldTarget = SelectObject(target, scaled);
        SetStretchBltMode(target, HALFTONE); SetBrushOrgEx(target, 0, 0, nullptr);
        if (StretchBlt(target, 0, 0, w, h, source, 0, 0, width, height, SRCCOPY)) {
            GdiFlush();
            auto start = static_cast<const BYTE*>(bits);
            result.assign(start, start + static_cast<std::size_t>(w) * h * 4);
            for (std::size_t i = 3; i < result.size(); i += 4) result[i] = 255; // GDI leaves alpha empty
        }
        SelectObject(source, oldSource); SelectObject(target, oldTarget);
    }
    if (scaled) DeleteObject(scaled);
    DeleteDC(source); DeleteDC(target); ReleaseDC(nullptr, screen);
    return result;
}
ComPtr<Imaging::ISoftwareBitmap> softwareBitmap(const std::vector<BYTE>& rows, int w, int h) {
    ComPtr<Imaging::ISoftwareBitmapFactory> factory;
    ComPtr<Imaging::ISoftwareBitmap> bitmap;
    if (FAILED(RoGetActivationFactory(HStringReference(RuntimeClass_Windows_Graphics_Imaging_SoftwareBitmap).Get(), IID_PPV_ARGS(&factory))) ||
        FAILED(factory->Create(Imaging::BitmapPixelFormat_Bgra8, w, h, &bitmap))) return nullptr;
    ComPtr<Imaging::IBitmapBuffer> buffer;
    ComPtr<Foundation::IMemoryBuffer> memory;
    ComPtr<Foundation::IMemoryBufferReference> reference;
    ComPtr<Windows::Foundation::IMemoryBufferByteAccess> access;
    BYTE* data = nullptr; UINT32 capacity = 0;
    Imaging::BitmapPlaneDescription plane{};
    bool copied = SUCCEEDED(bitmap->LockBuffer(Imaging::BitmapBufferAccessMode_Write, &buffer)) && SUCCEEDED(buffer->GetPlaneDescription(0, &plane)) &&
        SUCCEEDED(buffer.As(&memory)) && SUCCEEDED(memory->CreateReference(&reference)) && SUCCEEDED(reference.As(&access)) &&
        SUCCEEDED(access->GetBuffer(&data, &capacity)) && data &&
        static_cast<UINT32>(plane.StartIndex + plane.Stride * (h - 1) + w * 4) <= capacity;
    if (copied) for (int y = 0; y < h; ++y) std::memcpy(data + plane.StartIndex + y * plane.Stride, rows.data() + static_cast<std::size_t>(y) * w * 4, static_cast<std::size_t>(w) * 4);
    // The buffer must be closed before the bitmap is read.
    ComPtr<Foundation::IClosable> closable;
    if (reference && SUCCEEDED(reference.As(&closable))) closable->Close();
    if (buffer && SUCCEEDED(buffer.As(&closable))) closable->Close();
    return copied ? bitmap : nullptr;
}
bool openClipboard(HWND owner) {
    for (int i = 0; i < 8; ++i) { if (OpenClipboard(owner)) return true; Sleep(15); }
    return false;
}
}
OcrText readText(HBITMAP picture) {
    OcrText result;
    BITMAP info{};
    if (!picture || !GetObjectW(picture, sizeof(info), &info) || info.bmWidth <= 0 || info.bmHeight <= 0) return result;
    ComPtr<Ocr::IOcrEngineStatics> statics;
    ComPtr<Ocr::IOcrEngine> engine;
    if (FAILED(RoGetActivationFactory(HStringReference(RuntimeClass_Windows_Media_Ocr_OcrEngine).Get(), IID_PPV_ARGS(&statics))) ||
        FAILED(statics->TryCreateFromUserProfileLanguages(&engine)) || !engine) return result;
    result.engine = true;
    ComPtr<ABI::Windows::Globalization::ILanguage> language; HSTRING name = nullptr;
    if (SUCCEEDED(engine->get_RecognizerLanguage(&language)) && language && SUCCEEDED(language->get_DisplayName(&name))) { result.language = fromHString(name); WindowsDeleteString(name); }
    UINT32 largest = 0; statics->get_MaxImageDimension(&largest);
    int width = info.bmWidth, height = info.bmHeight, w = width, h = height;
    if (largest && static_cast<UINT32>(std::max(width, height)) > largest) {
        double scale = static_cast<double>(largest) / std::max(width, height);
        w = std::max(1, static_cast<int>(width * scale)); h = std::max(1, static_cast<int>(height * scale));
    }
    auto rows = pixels(picture, width, height, w, h);
    if (rows.empty()) return result;
    auto bitmap = softwareBitmap(rows, w, h);
    ComPtr<Foundation::IAsyncOperation<Ocr::OcrResult*>> operation;
    ComPtr<Ocr::IOcrResult> recognized;
    if (!bitmap || FAILED(engine->RecognizeAsync(bitmap.Get(), &operation)) || !waitFor(operation.Get(), recognized.GetAddressOf(), 30000) || !recognized) return result;
    ComPtr<Collections::IVectorView<Ocr::OcrLine*>> lines;
    if (FAILED(recognized->get_Lines(&lines)) || !lines) return result;
    unsigned count = 0; lines->get_Size(&count);
    for (unsigned i = 0; i < count; ++i) {
        ComPtr<Ocr::IOcrLine> line; HSTRING text = nullptr;
        if (FAILED(lines->GetAt(i, &line)) || FAILED(line->get_Text(&text))) continue;
        auto value = fromHString(text); WindowsDeleteString(text);
        if (value.empty()) continue;
        if (!result.text.empty()) result.text += L"\r\n";
        result.text += value; ++result.lines;
    }
    return result;
}
HBITMAP clipboardPicture(HWND owner) {
    if (!IsClipboardFormatAvailable(CF_BITMAP) || !openClipboard(owner)) return nullptr;
    HBITMAP copy = nullptr;
    if (auto shared = static_cast<HBITMAP>(GetClipboardData(CF_BITMAP))) copy = static_cast<HBITMAP>(CopyImage(shared, IMAGE_BITMAP, 0, 0, LR_CREATEDIBSECTION));
    CloseClipboard();
    return copy;
}
}
