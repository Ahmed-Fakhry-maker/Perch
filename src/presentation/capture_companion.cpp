#include "companions.h"
#include "card_stack.h"
#include "theme.h"
#include "../domain/clip_history.h"
#include "../platform/clipboard_access.h"
#include "../platform/ocr_reader.h"
#include "../platform/worker.h"
#include <mutex>

namespace dayapp {
namespace {
enum Feature { Snip = 1400, SnipText, PictureText };
constexpr UINT readMessage = WM_APP + 220;   // the worker has read a picture
constexpr std::uint64_t waitLength = 120000; // for a snip to reach the clipboard
// Windows' own snipping, and the text in a snip or a copied picture, read by Windows and copied.
class CaptureCompanion : public Companion {
    bool live_;
    std::unique_ptr<ClipboardAccess> clipboard_;
    HWND listener_ = nullptr; // its own, so clipboard history keeps its registration
    std::uint64_t waitingUntil_ = 0;
    std::mutex mutex_;
    std::unique_ptr<OcrText> read_;
    std::unique_ptr<Worker> worker_; // last, and made on first use
    static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM w, LPARAM l) {
        if (message == WM_NCCREATE)
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
        auto self = reinterpret_cast<CaptureCompanion*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (self && (message == WM_CLIPBOARDUPDATE || message == readMessage)) {
            try { if (message == WM_CLIPBOARDUPDATE) self->copied(); else self->answered(); }
            catch (const std::exception& error) { self->context_.host.extrasNotice(fromUtf8(error.what()), true); }
            return 0;
        }
        return DefWindowProcW(window, message, w, l);
    }
    HWND listener() {
        if (listener_) return listener_;
        WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc); wc.lpfnWndProc = procedure; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"Perch.Capture";
        if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return nullptr;
        listener_ = CreateWindowExW(0, wc.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, wc.hInstance, this);
        return listener_;
    }
    void notice(const wchar_t* text, bool error = false) { context_.host.extrasNotice(text, error); }
    bool snip() {
        auto result = reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", L"ms-screenclip:", nullptr, nullptr, SW_SHOWNORMAL));
        if (result > 32) return true;
        notice(L"Windows did not open its snipping tool. Press Windows+Shift+S.", true);
        return false;
    }
    void stopWaiting() {
        if (waitingUntil_ && listener_) RemoveClipboardFormatListener(listener_);
        waitingUntil_ = 0;
    }
    void copied() {
        if (!waitingUntil_) return;
        HBITMAP picture = clipboardPicture(listener_);
        if (!picture) return; // something else was copied; the snip may still come
        stopWaiting();
        read(picture);
    }
    void read(HBITMAP picture) {
        if (!worker_) worker_.reset(new Worker);
        HWND target = listener_;
        worker_->post([this, picture, target] {
            std::unique_ptr<OcrText> result(new OcrText(readText(picture)));
            DeleteObject(picture);
            { std::lock_guard<std::mutex> lock(mutex_); read_ = std::move(result); }
            PostMessageW(target, readMessage, 0, 0);
        });
        notice(L"Reading the text\u2026");
    }
    void answered() {
        std::unique_ptr<OcrText> result;
        { std::lock_guard<std::mutex> lock(mutex_); result = std::move(read_); }
        if (!result) return;
        if (!result->engine) { notice(L"Windows cannot read text in your languages yet. Add a language with text recognition in Settings, Time & Language.", true); return; }
        if (result->text.empty()) { notice(L"No text was found in that picture."); return; }
        if (!clipboard_->setText(listener_, result->text)) { notice(L"Another app is using the clipboard. Try again.", true); return; }
        Card card; card.key = L"capture:text"; card.heading = L"Text from the screen";
        card.title = clipPreview(result->text, 60);
        card.body = (result->lines == 1 ? std::wstring(L"One line") : number(result->lines) + L" lines") + L" copied" +
            (result->language.empty() ? L"" : L", read as " + result->language) + L". Paste with Ctrl+V.";
        card.actions = {L"OK"}; card.expiresAt = GetTickCount64() + 20000;
        context_.host.extrasCards().show(std::move(card));
    }
public:
    explicit CaptureCompanion(CompanionContext& context)
        : Companion(context), live_(context.options.controlSystem), clipboard_(makeClipboardAccess(context.options.controlSystem)) {}
    ~CaptureCompanion() override { stop(); }
    void features(std::vector<NotchFeature>& list) const override {
        list.push_back(feature(Snip, ui::Icon::Camera, NotchCategory::Files, L"Screenshot",
            L"snip snipping screen capture picture print grab region window \u0644\u0642\u0637\u0629 \u0627\u0644\u0634\u0627\u0634\u0629", L"Pick an area").tile(3, L"Screenshot"));
        list.push_back(feature(SnipText, ui::Icon::Scan, NotchCategory::Files, L"Copy text from the screen",
            L"ocr read recognize picture image scan extract screenshot snip \u0646\u0633\u062E \u0627\u0644\u0646\u0635 \u0645\u0646 \u0627\u0644\u0634\u0627\u0634\u0629", L"From the screen").tile(4, L"Copy text"));
        list.push_back(feature(PictureText, ui::Icon::ScanPicture, NotchCategory::Files, L"Copy text from a copied picture",
            L"ocr read recognize image clipboard picture screenshot extract \u0646\u0633\u062E \u0627\u0644\u0646\u0635 \u0645\u0646 \u0635\u0648\u0631\u0629"));
    }
    bool run(int id) override {
        if (id != Snip && id != SnipText && id != PictureText) return false;
        if (!live_) { notice(L"Tests do not open the snipping tool or read the clipboard."); return true; } // stand-in
        if (id == Snip) { snip(); return true; }
        if (id == PictureText) {
            HBITMAP picture = clipboardPicture(listener());
            if (!picture) { notice(L"Copy a picture first, such as a screenshot.", true); return true; }
            read(picture);
            return true;
        }
        if (!listener() || !AddClipboardFormatListener(listener_)) { notice(L"Perch could not wait for the snip.", true); return true; }
        waitingUntil_ = GetTickCount64() + waitLength;
        if (snip()) notice(L"Select the text on the screen. Perch copies what it reads.");
        else stopWaiting();
        return true;
    }
    void tick() override { if (waitingUntil_ && GetTickCount64() > waitingUntil_) stopWaiting(); }
    void stop() override {
        stopWaiting();
        worker_.reset();
        if (listener_) { DestroyWindow(listener_); listener_ = nullptr; }
    }
};
}
std::unique_ptr<Companion> makeCaptureCompanion(CompanionContext& context) { return std::unique_ptr<Companion>(new CaptureCompanion(context)); }
}
