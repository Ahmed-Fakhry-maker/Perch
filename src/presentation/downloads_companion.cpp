#include "companions.h"
#include "card_stack.h"
#include "theme.h"
#include "../domain/system_readings.h"
#include "../platform/folder_watch.h"
#include <shlobj.h>

namespace dayapp {
namespace {
enum Feature { ToggleDownloads = 1300, OpenDownloads };
constexpr std::uint64_t cardLength = 120000;
std::wstring downloadsFolder() {
    PWSTR path = nullptr; std::wstring result;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Downloads, KF_FLAG_DEFAULT, nullptr, &path)) && path) result = path;
    CoTaskMemFree(path);
    return result;
}
// A card when a download finishes, with ways to open it, find it or keep it on the shelf.
class DownloadsCompanion : public Companion {
    FolderWatch watch_;
    bool on_ = false, live_;
    std::uint64_t retryAt_ = 0;
public:
    explicit DownloadsCompanion(CompanionContext& context) : Companion(context), live_(context.options.controlSystem) {}
    // Tests watch a folder of their own inside the disposable data folder.
    std::wstring folder() const { return live_ ? downloadsFolder() : context_.directory + L"\\Downloads"; }
    void start() override { on_ = context_.store.flag(L"DownloadNotices", false); if (on_) begin(); }
    bool begin() { auto f = folder(); return !f.empty() && watch_.start(f, GetTickCount64()); }
    void features(std::vector<NotchFeature>& list) const override {
        list.push_back(feature(ToggleDownloads, ui::Icon::Download, NotchCategory::Settings, L"Download notices",
            L"downloads downloaded finished file browser card tell \u0627\u0644\u062A\u0646\u0632\u064A\u0644\u0627\u062A \u062A\u0646\u0632\u064A\u0644", onOff(on_)));
        list.push_back(feature(OpenDownloads, ui::Icon::DownloadsFolder, NotchCategory::Files, L"Downloads folder",
            L"open downloads files explorer \u0645\u062C\u0644\u062F \u0627\u0644\u062A\u0646\u0632\u064A\u0644\u0627\u062A", L"Open the folder").tile(5, L"Downloads"));
    }
    bool run(int id) override {
        if (id == ToggleDownloads) {
            on_ = !on_;
            context_.store.set(L"DownloadNotices", on_ ? 1 : 0);
            if (!on_) watch_.stop();
            if (on_ && !begin()) context_.host.extrasNotice(L"Perch could not watch the Downloads folder. It tries again in a minute.", true);
            else context_.host.extrasNotice(on_ ? L"A card tells you when a download finishes." : L"No more cards about downloads.", false);
            context_.host.extrasChanged();
            return true;
        }
        if (id == OpenDownloads) { reveal(folder(), false); return true; }
        return false;
    }
    void tick() override {
        if (!on_) return;
        auto now = GetTickCount64();
        if (!watch_.watching()) { if (now >= retryAt_) { retryAt_ = now + 60000; begin(); } return; }
        auto arrived = watch_.poll(now);
        if (arrived.empty()) return;
        if (arrived.size() > 3) {
            // Many at once, such as an archive unpacked here: one card for all.
            Card card; card.key = L"downloads"; card.heading = L"Downloads";
            card.title = number(arrived.size()) + L" new files"; card.body = L"In " + watch_.folder() + L".";
            card.actions = {L"Show folder", L"OK"}; card.expiresAt = now + cardLength;
            card.chosen = [this](int action) { if (action == 0) reveal(watch_.folder(), false); };
            context_.host.extrasCards().show(std::move(card));
            return;
        }
        for (const auto& a : arrived) {
            Card card; card.key = L"download:" + a.name; card.heading = L"Downloads"; card.title = a.name;
            card.body = sizeText(static_cast<double>(a.size)) + L", finished downloading.";
            card.actions = {L"Open", L"Show in folder", L"Keep on shelf"}; card.expiresAt = now + cardLength;
            auto path = a.path;
            card.chosen = [this, path](int action) {
                if (action == 0) reveal(path, true);
                else if (action == 1) reveal(path, false);
                else if (action == 2) context_.host.extrasShelve({path});
            };
            context_.host.extrasCards().show(std::move(card));
        }
    }
    // Opens a file, or shows it selected in its folder. Tests only say so.
    void reveal(const std::wstring& path, bool open) {
        if (!live_) { context_.host.extrasNotice((open ? L"Would open " : L"Would show ") + path, false); return; }
        if (open) {
            auto result = reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL));
            if (result <= 32) context_.host.extrasNotice(L"Windows could not open it.", true);
            return;
        }
        PIDLIST_ABSOLUTE item = ILCreateFromPathW(path.c_str());
        HRESULT shown = item ? SHOpenFolderAndSelectItems(item, 0, nullptr, 0) : E_FAIL;
        if (item) ILFree(item);
        if (FAILED(shown)) context_.host.extrasNotice(L"Windows could not show it. It may have been moved.", true);
    }
    void stop() override { watch_.stop(); }
};
}
std::unique_ptr<Companion> makeDownloadsCompanion(CompanionContext& context) { return std::unique_ptr<Companion>(new DownloadsCompanion(context)); }
}
