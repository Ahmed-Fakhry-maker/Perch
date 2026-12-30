#include "extras.h"
#include "companion.h"
#include "companions.h"

namespace dayapp {
struct Extras::Impl {
    CompanionContext context;
    std::vector<std::unique_ptr<Companion>> parts;
    Impl(ExtrasHost& host, const std::wstring& directory, PrayerWindow& prayers, ExtrasOptions options)
        : context{host, directory, options, prayers, ExtrasStore(directory), nullptr} {
        parts.push_back(makePrayerCompanion(context));
        parts.push_back(makeTimersCompanion(context));
        parts.push_back(makeSystemCompanion(context));
        parts.push_back(makeSoundCompanion(context));
        parts.push_back(makeQuickCompanion(context));
        parts.push_back(makeClipboardCompanion(context));
        parts.push_back(makeDownloadsCompanion(context));
        parts.push_back(makeCaptureCompanion(context));
        parts.push_back(makeWeatherCompanion(context));
        parts.push_back(makeLyricsCompanion(context));
        parts.push_back(makeDockCompanion(context));
        parts.push_back(makeBirdCompanion(context));
    }
    ~Impl() { if (context.messages) DestroyWindow(context.messages); }
    // Windows tells top-level windows about power, the clipboard and devices. This one is never shown.
    static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM w, LPARAM l) {
        auto self = reinterpret_cast<Impl*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (message == WM_NCCREATE) {
            self = static_cast<Impl*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        }
        if (self && message != WM_NCCREATE && message != WM_CREATE) {
            for (auto& part : self->parts) {
                LRESULT result = 0;
                try { if (part->message(message, w, l, result)) return result; }
                catch (const std::exception& error) { self->context.host.extrasNotice(fromUtf8(error.what()), true); return 0; }
            }
        }
        if (message == WM_NCDESTROY && self) self->context.messages = nullptr;
        return DefWindowProcW(window, message, w, l);
    }
    void createMessages() {
        WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc); wc.lpfnWndProc = procedure; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"Perch.Companion";
        if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return;
        context.messages = CreateWindowExW(WS_EX_TOOLWINDOW, wc.lpszClassName, L"Perch companion", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, wc.hInstance, this);
    }
};

Extras::Extras(ExtrasHost& host, const std::wstring& directory, PrayerWindow& prayers, ExtrasOptions options)
    : impl_(new Impl(host, directory, prayers, options)) {}
Extras::~Extras() = default;
void Extras::start() {
    impl_->createMessages();
    for (auto& part : impl_->parts) {
        try { part->start(); } catch (const std::exception& error) { impl_->context.host.extrasNotice(fromUtf8(error.what()), true); }
    }
}
void Extras::features(std::vector<NotchFeature>& list) const { for (auto& part : impl_->parts) part->features(list); }
bool Extras::run(int id, POINT) {
    for (auto& part : impl_->parts) if (part->run(id)) return true;
    return false;
}
void Extras::open(int id) { for (auto& part : impl_->parts) if (part->open(id)) return; }
void Extras::tick() {
    for (auto& part : impl_->parts) {
        try { part->tick(); } catch (const std::exception& error) { impl_->context.host.extrasNotice(fromUtf8(error.what()), true); }
    }
}
void Extras::snapshot(NotchSnapshot& snapshot) {
    for (auto& part : impl_->parts) part->snapshot(snapshot);
    for (auto& part : impl_->parts) part->seen(snapshot);
}
bool Extras::translate(MSG& message) {
    for (auto& part : impl_->parts) if (part->translate(message)) return true;
    return false;
}
std::vector<std::wstring> Extras::running() const {
    std::vector<std::wstring> all;
    for (auto& part : impl_->parts) for (auto& one : part->running()) all.push_back(one);
    return all;
}
void Extras::stop() {
    for (auto& part : impl_->parts) { try { part->stop(); } catch (...) {} }
    if (impl_->context.messages) DestroyWindow(impl_->context.messages);
}
}
