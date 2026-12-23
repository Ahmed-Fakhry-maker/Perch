#include "companions.h"
#include "clipboard_window.h"
#include "theme.h"
#include "../platform/clipboard_access.h"

namespace dayapp {
namespace {
enum Feature { OpenClipboard = 1200, ToggleHistory, ClearHistory };
class ClipboardCompanion : public Companion {
    std::unique_ptr<ClipboardAccess> access_;
    ClipHistory history_;
    bool on_ = false, listening_ = false;
    ClipboardWindow window_;
public:
    explicit ClipboardCompanion(CompanionContext& context)
        : Companion(context), access_(makeClipboardAccess(context.options.controlSystem)),
          window_(history_, on_, {[this](bool on) { turn(on); },
                                  [this](const std::wstring& text) { copy(text); },
                                  [this] { context_.host.extrasChanged(); }}) {}
    void start() override { on_ = context_.store.flag(L"ClipboardHistory", false); listen(on_); }
    void listen(bool on) {
        if (on == listening_ || !context_.messages) return;
        if (access_->listen(context_.messages, on)) listening_ = on;
    }
    void turn(bool on) {
        on_ = on;
        context_.store.set(L"ClipboardHistory", on ? 1 : 0);
        if (!on) history_.forget(); // nothing copied stays behind once it is off
        listen(on);
        window_.update();
        window_.report(on ? L"Text you copy from now on is kept here until Perch closes." : L"The history is off, and what it kept is gone.", false);
        context_.host.extrasChanged();
    }
    void copy(const std::wstring& text) {
        if (!access_->setText(context_.messages, text)) { window_.report(L"Another app is using the clipboard. Try again.", true); return; }
        history_.add(text, GetTickCount64());
        window_.update();
        window_.report(L"Copied. Paste it with Ctrl+V.", false);
    }
    std::wstring state() const {
        if (!on_) return L"Off";
        auto n = history_.items().size();
        return n ? number(n) + (n == 1 ? L" text" : L" texts") : L"On";
    }
    void features(std::vector<NotchFeature>& list) const override {
        list.push_back(feature(OpenClipboard, ui::Icon::Clipboard, NotchCategory::Files, L"Clipboard history",
            L"copy paste copied clips text pasteboard recent \u0627\u0644\u062D\u0627\u0641\u0638\u0629 \u0646\u0633\u062E \u0644\u0635\u0642", state()).tile(2, L"Clipboard", true));
        list.push_back(feature(ToggleHistory, ui::Icon::KeepClipboard, NotchCategory::Settings, L"Keep clipboard history",
            L"copy paste remember turn on off \u0627\u0644\u062D\u0627\u0641\u0638\u0629", onOff(on_)));
        list.push_back(feature(ClearHistory, ui::Icon::Trash, NotchCategory::Files, L"Clear clipboard history",
            L"forget delete copied text remove \u0645\u0633\u062D \u0627\u0644\u062D\u0627\u0641\u0638\u0629"));
    }
    bool run(int id) override {
        switch (id) {
        case OpenClipboard: context_.show(window_, OpenClipboard); return true;
        case ToggleHistory:
            turn(!on_);
            context_.host.extrasNotice(on_ ? L"Perch keeps text you copy until it closes." : L"Clipboard history is off, and what it kept is gone.", false);
            return true;
        case ClearHistory:
            history_.clear(); window_.update(); context_.host.extrasChanged();
            context_.host.extrasNotice(L"Clipboard history is cleared. Pinned text stays.", false);
            return true;
        }
        return false;
    }
    bool message(UINT message, WPARAM, LPARAM, LRESULT& result) override {
        if (message != WM_CLIPBOARDUPDATE) return false;
        result = 0;
        if (!on_) return true;
        bool skipped = false;
        auto text = access_->text(context_.messages, skipped);
        if (!skipped && history_.add(text, GetTickCount64())) {
            if (window_.visible()) window_.update();
            context_.host.extrasChanged();
        }
        return true;
    }
    bool translate(MSG& message) override { return window_.translate(message); }
    void stop() override { listen(false); history_.forget(); }
};
}
std::unique_ptr<Companion> makeClipboardCompanion(CompanionContext& context) { return std::unique_ptr<Companion>(new ClipboardCompanion(context)); }
}
