#include "dock_window.h"
#include "responsive_layout.h"
#include "theme.h"
#include "motion.h"
#include "bird.h"
#include <dwmapi.h>
#include <windowsx.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

namespace dayapp {
namespace {
constexpr int iconSize = 40, bigIcon = 46, gap = 10, pad = 12, barHeight = 60, headroom = 34, margin = 8, narrowest = 240;
constexpr int previewWidth = 220, pictureHeight = 130, titleHeight = 28, previewPad = 10, previewGap = 8, mostPreviews = 4;
// The notch's colors, so the dock looks like part of it.
struct Colors {
    COLORREF bar, raised, text, muted, accent, edge, ink;
    bool contrast = false, dark = false, glass = false;
    Colors() {
        ui::Palette p; p.update();
        bar = p.canvas; raised = p.field; text = p.text; muted = p.muted; accent = p.accent; edge = p.edge; ink = p.accentText; contrast = p.highContrast; dark = p.dark; glass = p.glass;
    }
};
Gdiplus::Color argb(COLORREF c, BYTE alpha = 255) { return Gdiplus::Color(alpha, GetRValue(c), GetGValue(c), GetBValue(c)); }
void roundRect(Gdiplus::GraphicsPath& path, float x, float y, float w, float h, float r) {
    float d = std::min(2 * r, std::min(w, h));
    path.AddArc(x, y, d, d, 180, 90); path.AddArc(x + w - d, y, d, d, 270, 90);
    path.AddArc(x + w - d, y + h - d, d, d, 0, 90); path.AddArc(x, y + h - d, d, d, 90, 90);
    path.CloseFigure();
}
// The light along a glass edge: bright at the top, fading toward the bottom.
void glassRim(Gdiplus::Graphics& g, float x, float y, float w, float h, float r, bool dark, float width) {
    using namespace Gdiplus;
    GraphicsPath rim; roundRect(rim, x, y, w, h, r);
    LinearGradientBrush light(PointF(0, y - 1), PointF(0, y + h + 1), Color(dark ? 150 : 230, 255, 255, 255), Color(dark ? 18 : 70, 255, 255, 255));
    Pen pen(&light, width); g.DrawPath(&pen, &rim);
}
// An icon as a picture that keeps its soft edges. GDI+ alone drops the transparency of icons.
std::shared_ptr<Gdiplus::Bitmap> iconPicture(HICON icon) {
    ICONINFO info{};
    if (!GetIconInfo(icon, &info)) return nullptr;
    std::shared_ptr<Gdiplus::Bitmap> result;
    BITMAP bm{};
    if (info.hbmColor && GetObjectW(info.hbmColor, sizeof(bm), &bm) && bm.bmWidth > 0 && bm.bmHeight > 0) {
        int w = bm.bmWidth, h = bm.bmHeight;
        std::vector<DWORD> pixels(static_cast<std::size_t>(w) * h), mask(pixels.size());
        BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER); bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h;
        bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
        HDC dc = GetDC(nullptr);
        bool read = GetDIBits(dc, info.hbmColor, 0, h, pixels.data(), &bi, DIB_RGB_COLORS) != 0;
        bool alpha = read && std::any_of(pixels.begin(), pixels.end(), [](DWORD p) { return (p >> 24) != 0; });
        if (read && !alpha && info.hbmMask && GetDIBits(dc, info.hbmMask, 0, h, mask.data(), &bi, DIB_RGB_COLORS)) // older icons: a mask says what shows
            for (std::size_t i = 0; i < pixels.size(); ++i) pixels[i] = (pixels[i] & 0xFFFFFFu) | ((mask[i] & 0xFFFFFFu) ? 0u : 0xFF000000u);
        ReleaseDC(nullptr, dc);
        if (read) {
            result = std::make_shared<Gdiplus::Bitmap>(w, h, PixelFormat32bppARGB);
            Gdiplus::BitmapData data{}; Gdiplus::Rect all(0, 0, w, h);
            if (result->LockBits(&all, Gdiplus::ImageLockModeWrite, PixelFormat32bppARGB, &data) == Gdiplus::Ok) {
                for (int y = 0; y < h; ++y) memcpy(static_cast<BYTE*>(data.Scan0) + static_cast<std::ptrdiff_t>(y) * data.Stride, pixels.data() + static_cast<std::size_t>(y) * w, static_cast<std::size_t>(w) * 4);
                result->UnlockBits(&data);
            } else result.reset();
        }
    }
    if (info.hbmColor) DeleteObject(info.hbmColor);
    if (info.hbmMask) DeleteObject(info.hbmMask);
    return result;
}
bool bounds(HWND window, RECT& r) {
    return SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof(r))) || GetWindowRect(window, &r);
}
bool desktop(HWND window) {
    wchar_t kind[32]{}; GetClassNameW(window, kind, 32);
    return !wcscmp(kind, L"Progman") || !wcscmp(kind, L"WorkerW") || !wcscmp(kind, L"Shell_TrayWnd") || !wcscmp(kind, L"Shell_SecondaryTrayWnd");
}
MONITORINFO primary() { MONITORINFO info{sizeof(info)}; GetMonitorInfoW(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), &info); return info; }
std::wstring menuText(std::wstring text) {
    if (text.size() > 60) text = text.substr(0, 57) + L"\u2026";
    for (std::size_t at = 0; (at = text.find(L'&', at)) != std::wstring::npos; at += 2) text.insert(at, 1, L'&');
    return text;
}
}

DockWindow::DockWindow(WindowList& list, DockModel& model, const Options& options, Actions actions)
    : list_(list), model_(model), options_(options), actions_(std::move(actions)) {}
DockWindow::~DockWindow() {
    ui::Motion::shared().stop(this); ui::Motion::shared().stop(&lift_);
    closePreview();
    if (preview_) DestroyWindow(preview_);
    if (window_) { KillTimer(window_, Poll); KillTimer(window_, Hover); DestroyWindow(window_); }
}
void DockWindow::create() {
    static bool registered = [] {
        WNDCLASSEXW dock{sizeof(dock)}; dock.lpfnWndProc = dockProc; dock.hInstance = GetModuleHandleW(nullptr);
        dock.hCursor = LoadCursorW(nullptr, IDC_ARROW); dock.lpszClassName = L"Perch.Dock";
        WNDCLASSEXW preview = dock; preview.lpfnWndProc = previewProc; preview.lpszClassName = L"Perch.DockPreview";
        RegisterClassExW(&dock); RegisterClassExW(&preview);
        return true;
    }();
    (void)registered;
    window_ = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, L"Perch.Dock", L"Dock", WS_POPUP,
                              0, 0, 0, 0, nullptr, nullptr, GetModuleHandleW(nullptr), this);
    if (!window_) throw std::runtime_error("Could not create the dock.");
    preview_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, L"Perch.DockPreview", L"Window previews", WS_POPUP,
                               0, 0, 0, 0, window_, nullptr, GetModuleHandleW(nullptr), this);
    dpi_ = ui::windowDpi(window_);
    if (dpi_ <= 0) dpi_ = 96;
}
void DockWindow::show(bool on) {
    if (on == on_) return;
    on_ = on;
    if (!on) {
        closePreview();
        stopSlide();
        if (window_) { KillTimer(window_, Poll); ShowWindow(window_, SW_HIDE); }
        revealed_ = false; shown_ = 0;
        return;
    }
    if (!window_) create();
    refresh();
    reveal(!model_.items().empty());
    SetTimer(window_, Poll, 250, nullptr);
}
void DockWindow::position() {
    auto monitor = primary();
    int n = static_cast<int>(model_.items().size());
    int bar = px(pad * 2 + n * iconSize + std::max(0, n - 1) * gap), w = std::max(bar, px(narrowest)), h = px(headroom + barHeight);
    int x = (monitor.rcWork.left + monitor.rcWork.right) / 2 - w / 2, y = monitor.rcWork.bottom - px(margin) - h;
    place_ = {x, y, x + w, y + h};
    int left = (w - bar) / 2;
    slots_.clear();
    for (int i = 0; i < n; ++i) {
        int x0 = left + px(pad + i * (iconSize + gap));
        slots_.push_back({x0 - px(gap) / 2, px(headroom), x0 + px(iconSize) + px(gap) / 2, px(headroom + barHeight)});
    }
}
std::shared_ptr<Gdiplus::Bitmap> DockWindow::picture(const DockItem& item) {
    auto known = icons_.find(item.key);
    if (known != icons_.end()) return known->second;
    std::shared_ptr<Gdiplus::Bitmap> result;
    if (!item.path.empty()) {
        HICON icon = list_.icon(item.path, px(bigIcon));
        if (icon) { result = iconPicture(icon); DestroyIcon(icon); }
    }
    icons_[item.key] = result; // a program without an icon is not asked again
    return result;
}
void DockWindow::followHover(int n) {
    lift_.resize(static_cast<std::size_t>(std::max(0, n)), 0.);
    if (hover_ >= 0) tagItem_ = hover_;
    auto goals = [this](double& tag) {
        int count = static_cast<int>(lift_.size());
        tag = !dragging_ && hover_ >= 0 && hover_ < count && previewItem_ < 0 ? 1. : 0.;
        std::vector<double> lift(lift_.size(), 0.);
        if (!dragging_ && hover_ >= 0 && hover_ < count) lift[static_cast<std::size_t>(hover_)] = 1.;
        return lift;
    };
    double tag = 0; auto lift = goals(tag);
    if (!ui::motionEnabled() || !revealed_) { lift_ = lift; tag_ = tag; return; }
    if ((lift == lift_ && tag == tag_) || ui::Motion::shared().running(&lift_)) return;
    hoverClock_ = ui::motionTime();
    ui::Motion::shared().run(&lift_, [this, goals] {
        double now = ui::motionTime(), change = std::min(1., (now - hoverClock_) / 120), tag = 0; hoverClock_ = now;
        auto lift = goals(tag);
        auto toward = [change](double& value, double goal) { value = goal > value ? std::min(goal, value + change) : std::max(goal, value - change); };
        for (std::size_t i = 0; i < lift_.size(); ++i) toward(lift_[i], lift[i]);
        toward(tag_, tag);
        if (window_ && revealed_) draw();
        return !(lift == lift_ && tag == tag_);
    });
}
void DockWindow::draw() {
    int w = place_.right - place_.left, h = place_.bottom - place_.top;
    if (!window_ || w <= 0 || h <= 0) return;
    BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER); bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HDC screen = GetDC(nullptr), memory = CreateCompatibleDC(screen);
    HBITMAP surface = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!surface) { DeleteDC(memory); ReleaseDC(nullptr, screen); return; }
    HGDIOBJ old = SelectObject(memory, surface);
    Colors c;
    DockLook look = dockLook(c.glass, c.contrast);
    if (look.blur != blurred_) blurred_ = ui::blurBehind(window_, look.blur) && look.blur;
    if (look.blur && !blurred_) look = dockLook(false, c.contrast); // Windows would not blur
    RECT barBox{}, tagBox{};
    {
        using namespace Gdiplus;
        Bitmap canvas(w, h, w * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(bits));
        Graphics g(&canvas);
        g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetPixelOffsetMode(PixelOffsetModeHalf);
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic); g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        const auto& items = model_.items();
        int n = static_cast<int>(items.size());
        followHover(n);
        float barWidth = static_cast<float>(px(pad * 2 + n * iconSize + std::max(0, n - 1) * gap)), left = (w - barWidth) / 2;
        float top = static_cast<float>(px(headroom)), height = static_cast<float>(px(barHeight)), radius = static_cast<float>(px(18)), line = static_cast<float>(std::max(1, px(1)));
        barBox = {static_cast<LONG>(left), px(headroom), static_cast<LONG>(left + barWidth + .5f), px(headroom + barHeight)};
        GraphicsPath bar; roundRect(bar, left + .5f, top + .5f, barWidth - 1, height - 1.f, radius);
        SolidBrush fill(look.glass ? Color(look.fill, 0, 0, 0) : argb(c.bar, look.fill)); g.FillPath(&fill, &bar);
        if (look.glass) { // a sheen over the upper half, and light along the rim
            LinearGradientBrush sheen(PointF(0, top - 1), PointF(0, top + height * .55f + 1), Color(c.dark ? 40 : 110, 255, 255, 255), Color(0, 255, 255, 255));
            g.SetClip(&bar); g.FillRectangle(&sheen, left, top, barWidth, height * .55f); g.ResetClip();
            glassRim(g, left + .5f + line, top + .5f + line, barWidth - 1 - 2 * line, height - 1.f - 2 * line, radius - line, c.dark, line);
        }
        Pen edge(look.glass ? Color(c.dark ? 110 : 45, 0, 0, 0) : argb(c.edge, c.contrast ? 255 : 120), line); g.DrawPath(&edge, &bar);
        birdBox_ = RECT{};
        if (bird_) { // on the bar's top edge, at its left end: its perch is the bar
            float size = static_cast<float>(px(28)), bx = left + px(14), by = top - size * .92f + px(1);
            birdBox_ = {static_cast<LONG>(bx), static_cast<LONG>(by - px(4)), static_cast<LONG>(bx + size + .5f), static_cast<LONG>(top + px(3))};
            if (!birdDragging_) drawBird(g, bx, by, size, static_cast<BirdMood>(bird_), c.accent, c.ink, c.accent);
        }
        FontFamily family(L"Segoe UI");
        Font letter(&family, static_cast<REAL>(px(18)), FontStyleBold, UnitPixel), name(&family, static_cast<REAL>(px(12)), FontStyleRegular, UnitPixel);
        StringFormat centered; centered.SetAlignment(StringAlignmentCenter); centered.SetLineAlignment(StringAlignmentCenter);
        centered.SetTrimming(StringTrimmingEllipsisCharacter); centered.SetFormatFlags(StringFormatFlagsNoWrap);
        auto front = list_.foreground();
        // While a kept program is dragged, the others make room where it would land, and it follows the pointer.
        std::vector<int> order;
        for (int i = 0; i < n && i < static_cast<int>(slots_.size()); ++i) order.push_back(i);
        int keptCount = std::min(kept(), static_cast<int>(order.size()));
        bool dragged = dragging_ && pressed_ >= 0 && pressed_ < keptCount && dropAt_ >= 0 && dropAt_ < keptCount;
        if (dragged) moveWithin(order, static_cast<std::size_t>(pressed_), static_cast<std::size_t>(dropAt_));
        auto drawItem = [&](const DockItem& item, float cx, double lift) {
            float rise = static_cast<float>(ui::easeOut(std::max(0., std::min(1., lift))));
            float size = px(iconSize) + (px(bigIcon) - px(iconSize)) * rise;
            float cy = px(headroom) + px(barHeight) / 2.f - px(3) - px(3) * rise;
            RectF box(cx - size / 2, cy - size / 2, size, size);
            if (look.glass) { // a soft shadow under it, so it sits on the glass
                SolidBrush shade(Color(c.dark ? 70 : 40, 0, 0, 0));
                g.FillEllipse(&shade, cx - size * .38f, box.GetBottom() - px(3), size * .76f, static_cast<REAL>(px(6)));
            }
            if (auto pic = picture(item)) g.DrawImage(pic.get(), box);
            else { // the first letter of its name on a tile
                GraphicsPath tile; roundRect(tile, box.X, box.Y, box.Width, box.Height, size / 4);
                SolidBrush tileFill(argb(c.raised)), ink(argb(c.accent));
                g.FillPath(&tileFill, &tile);
                std::wstring first = item.name.empty() ? L"?" : item.name.substr(0, 1);
                g.DrawString(first.c_str(), -1, &letter, box, &centered, &ink);
            }
            if (item.running()) {
                bool active = std::find(item.windows.begin(), item.windows.end(), front) != item.windows.end();
                float dw = static_cast<float>(px(active ? 14 : 5)), dh = static_cast<float>(px(4)), dy = static_cast<float>(px(headroom + barHeight - 9));
                GraphicsPath pill; roundRect(pill, cx - dw / 2, dy, dw, dh, dh / 2);
                SolidBrush dot(argb(active ? c.accent : c.muted)); g.FillPath(&dot, &pill);
            }
        };
        for (int place = 0; place < static_cast<int>(order.size()); ++place) {
            if (dragged && place == dropAt_) continue; // drawn last, above the others
            drawItem(items[order[place]], (slots_[place].left + slots_[place].right) / 2.f, lift_[static_cast<std::size_t>(order[place])]);
        }
        if (dragged) { // at the pointer, kept within the kept programs
            float first = (slots_[0].left + slots_[0].right) / 2.f, last = (slots_[keptCount - 1].left + slots_[keptCount - 1].right) / 2.f;
            drawItem(items[pressed_], std::max(first, std::min(last, static_cast<float>(dragAt_.x))), 1.);
        }
        int named = hover_ >= 0 ? hover_ : tagItem_;
        if (tag_ > 0 && named >= 0 && named < n && named < static_cast<int>(slots_.size())) { // its name, above it, rising a little as it fades in
            const auto& label = items[named].name; float shown = static_cast<float>(tag_);
            RectF measured; g.MeasureString(label.c_str(), -1, &name, PointF(0, 0), &measured);
            float lw = std::min(measured.Width + px(18), static_cast<REAL>(w)), lh = static_cast<float>(px(24));
            float cx = (slots_[named].left + slots_[named].right) / 2.f, lx = std::max(0.f, std::min(cx - lw / 2, w - lw));
            float ly = static_cast<float>(px(headroom - 30)) + px(4) * (1 - static_cast<float>(ui::easeOut(tag_)));
            GraphicsPath tag; roundRect(tag, lx, ly, lw, lh, static_cast<float>(px(8)));
            if (shown >= .5f) tagBox = {static_cast<LONG>(lx), static_cast<LONG>(ly), static_cast<LONG>(lx + lw + .5f), static_cast<LONG>(ly + lh + .5f)}; // blurred behind once mostly there
            SolidBrush tagFill(argb(c.raised, static_cast<BYTE>((c.contrast ? 255 : look.blur ? 200 : 245) * shown))), ink(argb(c.text, static_cast<BYTE>(255 * shown)));
            g.FillPath(&tagFill, &tag);
            if (look.glass && shown >= .5f) glassRim(g, lx + .5f, ly + .5f, lw - 1, lh - 1, static_cast<float>(px(8)), c.dark, line);
            g.DrawString(label.c_str(), -1, &name, RectF(lx + px(6), ly, lw - px(12), lh), &centered, &ink);
        }
    }
    // Windows blurs everything inside the window's region, so while it blurs the region is the bar and its name tag.
    if (blurred_) {
        HRGN shape = CreateRoundRectRgn(barBox.left, barBox.top, barBox.right + 1, barBox.bottom + 1, px(36), px(36));
        if (tagBox.right > tagBox.left) {
            HRGN tag = CreateRoundRectRgn(tagBox.left, tagBox.top, tagBox.right + 1, tagBox.bottom + 1, px(16), px(16));
            CombineRgn(shape, shape, tag, RGN_OR); DeleteObject(tag);
        }
        if (birdBox_.right > birdBox_.left) {
            HRGN perch = CreateRectRgn(birdBox_.left, birdBox_.top, birdBox_.right, birdBox_.bottom);
            CombineRgn(shape, shape, perch, RGN_OR); DeleteObject(perch);
        }
        if (!SetWindowRgn(window_, shape, FALSE)) DeleteObject(shape);
        shaped_ = true;
    } else if (shaped_) { SetWindowRgn(window_, nullptr, FALSE); shaped_ = false; }
    POINT origin{0, 0}, at{place_.left, place_.top + shift_}; SIZE size{w, h};
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(window_, screen, &at, &size, memory, &origin, 0, &blend, ULW_ALPHA);
    SelectObject(memory, old); DeleteObject(surface); DeleteDC(memory); ReleaseDC(nullptr, screen);
}
void DockWindow::refresh() {
    if (!window_) return;
    model_.update(list_.windows(), [&](const std::wstring& path) { return path.empty() ? std::wstring() : list_.name(path); });
    const auto& items = model_.items();
    for (auto i = icons_.begin(); i != icons_.end();)
        i = std::any_of(items.begin(), items.end(), [&](const DockItem& item) { return item.key == i->first; }) ? std::next(i) : icons_.erase(i);
    std::wstring text = L"Dock: ";
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (i) text += L", ";
        text += items[i].name;
        if (items[i].windows.size() > 1) text += L" (" + std::to_wstring(items[i].windows.size()) + L" windows)";
    }
    if (text != shownText_) { SetWindowTextW(window_, text.c_str()); shownText_ = text; }
    if (hover_ >= static_cast<int>(items.size())) hover_ = -1;
    position();
    if (items.empty()) reveal(false);
    else if (revealed_) draw();
    if (previewItem_ >= static_cast<int>(items.size()) || (previewItem_ >= 0 && items[previewItem_].windows.size() != thumbs_.size() && thumbs_.size() < static_cast<std::size_t>(mostPreviews))) closePreview();
}
int DockWindow::hit(POINT p) const {
    for (std::size_t i = 0; i < slots_.size(); ++i) if (PtInRect(&slots_[i], p)) return static_cast<int>(i);
    return -1;
}
int DockWindow::kept() const {
    const auto& items = model_.items();
    int n = 0;
    while (n < static_cast<int>(items.size()) && n < static_cast<int>(model_.pinned().size()) && items[n].pinned) ++n;
    return n;
}
int DockWindow::landing(long x) const {
    std::vector<long> middles;
    for (int i = 0; i < kept() && i < static_cast<int>(slots_.size()); ++i) middles.push_back((slots_[i].left + slots_[i].right) / 2);
    return middles.empty() ? -1 : static_cast<int>(dropPlace(middles, x));
}
// A press on a kept program becomes a drag once the pointer moves as far as Windows asks before dragging.
void DockWindow::drag(POINT p) {
    if (pressed_ < 0 || pressed_ >= kept()) return;
    if (!dragging_) {
        if (std::abs(p.x - pressAt_.x) < GetSystemMetrics(SM_CXDRAG) && std::abs(p.y - pressAt_.y) < GetSystemMetrics(SM_CYDRAG)) return;
        dragging_ = true;
        KillTimer(window_, Hover);
        closePreview();
        hover_ = -1;
    }
    dragAt_ = p;
    dropAt_ = landing(p.x);
    draw();
}
void DockWindow::endDrag(bool drop) {
    if (!dragging_) return;
    int from = pressed_, to = dropAt_;
    dragging_ = false; dropAt_ = -1; pressed_ = -1;
    if (GetCapture() == window_) ReleaseCapture();
    if (drop) move(from, to);
    if (revealed_) draw();
}
void DockWindow::move(int from, int to) {
    if (from < 0 || to < 0 || from == to || from >= kept() || to >= kept()) return;
    if (actions_.move) actions_.move(static_cast<std::size_t>(from), static_cast<std::size_t>(to));
    refresh();
}
void DockWindow::reveal(bool visible) {
    if (!window_ || (visible == revealed_ && (sliding_ || (IsWindowVisible(window_) != FALSE) == visible))) return;
    revealed_ = visible;
    if (!visible) { endDrag(false); closePreview(); hover_ = -1; }
    if (!ui::motionEnabled()) { // in place at once, or gone
        stopSlide(); shown_ = visible ? 1 : 0;
        if (visible) { draw(); SetWindowPos(window_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW); }
        else ShowWindow(window_, SW_HIDE);
        return;
    }
    // The bar slides all the way below the bottom edge of the screen.
    slideWay_ = std::max(1, static_cast<int>(primary().rcMonitor.bottom - place_.top - px(headroom)));
    if (visible && !IsWindowVisible(window_)) {
        shown_ = 0; shift_ = static_cast<int>(Slide::offset(0, slideWay_));
        draw();
        SetWindowPos(window_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
    slide_ = Slide{shown_, visible ? 1.0 : 0.0};
    slideStart_ = ui::motionTime(); sliding_ = true;
    ui::Motion::shared().run(this, [this] { return slideStep(); });
}
bool DockWindow::slideStep() {
    double elapsed = ui::motionTime() - slideStart_;
    shown_ = slide_.shown(elapsed);
    shift_ = static_cast<int>(Slide::offset(shown_, slideWay_));
    SetWindowPos(window_, nullptr, place_.left, place_.top + shift_, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    if (!slide_.done(elapsed)) return true;
    sliding_ = false;
    if (!revealed_) { ShowWindow(window_, SW_HIDE); shift_ = 0; }
    return false;
}
void DockWindow::stopSlide() {
    ui::Motion::shared().stop(this);
    sliding_ = false; shift_ = 0;
}
void DockWindow::poll() {
    if (!on_) return;
    if (++polls_ % 4 == 0) refresh(); // about once a second
    if (model_.items().empty()) return;
    auto monitor = primary();
    POINT cursor{}; GetCursorPos(&cursor);
    RECT bar = place_; bar.top += px(headroom);
    RECT shown{}; bool previewing = preview_ && IsWindowVisible(preview_) && GetWindowRect(preview_, &shown);
    auto now = GetTickCount64();
    Box screen{monitor.rcMonitor.left, monitor.rcMonitor.top, monitor.rcMonitor.right, monitor.rcMonitor.bottom};
    bool atEdge = onBottomEdge(cursor.x, cursor.y, screen);
    if (!atEdge) edgeSince_ = 0; else if (!edgeSince_) edgeSince_ = now;
    bool nearby = calledBack(atEdge, cursor.x, bar.left, bar.right, px(60), atEdge ? static_cast<unsigned long>(now - edgeSince_) : 0) ||
                (revealed_ && PtInRect(&bar, cursor)) || (previewing && PtInRect(&shown, cursor)) || birdPress_; // a dragged bird keeps the dock
    if (nearby) touchedAt_ = now;
    bool blocked = false, fullscreen = false;
    HWND front = reinterpret_cast<HWND>(list_.foreground());
    RECT r{};
    if (list_.real() && front && front != window_ && front != preview_ && IsWindow(front) && !IsIconic(front) && !desktop(front) &&
        MonitorFromWindow(front, MONITOR_DEFAULTTONULL) == MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY) && bounds(front, r)) {
        Box window{r.left, r.top, r.right, r.bottom}, dock{bar.left, bar.top, bar.right, bar.bottom};
        fullscreen = fullScreen(window, screen, IsZoomed(front) != FALSE);
        blocked = fullscreen || (options_.makeRoom && (IsZoomed(front) || overlaps(window, dock)));
    }
    if (fullscreen) { reveal(false); return; } // games and videos are never covered
    reveal(!blocked || nearby || now - touchedAt_ < 700);
    if (previewing && !nearby && now - touchedAt_ > 400) closePreview();
}
void DockWindow::click(int index) {
    if (index < 0 || index >= static_cast<int>(model_.items().size())) return;
    DockItem item = model_.items()[index]; // a copy: what follows may change the list
    if (!item.running()) { list_.launch(item.path); refresh(); return; }
    auto front = list_.foreground();
    if (item.windows.size() == 1) {
        if (front == item.windows[0]) list_.minimize(item.windows[0]); else list_.activate(item.windows[0]);
    } else if (options_.previews && list_.real()) {
        if (previewItem_ == index) closePreview(); else openPreview(index);
        return;
    } else { // the next of its windows, each click
        auto at = std::find(item.windows.begin(), item.windows.end(), front);
        list_.activate(at == item.windows.end() || at + 1 == item.windows.end() ? item.windows[0] : *(at + 1));
    }
    refresh();
}
void DockWindow::bird(int mood) {
    if (mood == bird_) return;
    bird_ = mood;
    if (!bird_) endBirdDrag(false);
    if (revealed_) draw();
}
// Let go in the highest third of the screen, the bird flies back to the notch. Anywhere else it stays.
void DockWindow::endBirdDrag(bool drop) {
    if (!birdPress_) return;
    bool dragged = birdDragging_;
    birdPress_ = birdDragging_ = false; // before letting go of the pointer, which reports a change of capture
    birdDrag_.end();
    if (GetCapture() == window_) ReleaseCapture();
    if (drop && dragged) {
        POINT at{}; GetCursorPos(&at);
        auto monitor = primary();
        if (birdLanding(at.y, monitor.rcMonitor.top, monitor.rcMonitor.bottom) == birdToNotch && actions_.bird) actions_.bird(birdToNotch);
    }
    if (revealed_) draw();
}
// The dock's empty part: its settings, and Exit, as the notch offers on a right-click.
void DockWindow::emptyMenu() {
    closePreview();
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, IdSettings, L"Dock settings");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, IdExit, L"Exit Perch");
    POINT at{}; GetCursorPos(&at);
    SetForegroundWindow(window_);
    int chosen = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_BOTTOMALIGN | TPM_CENTERALIGN | TPM_NONOTIFY, at.x, at.y, 0, window_, nullptr);
    PostMessageW(window_, WM_NULL, 0, 0);
    DestroyMenu(m);
    if (chosen == IdSettings && actions_.settings) actions_.settings();
    else if (chosen == IdExit && actions_.exit) actions_.exit();
}
void DockWindow::turn(int index, int delta) {
    if (index < 0 || index >= static_cast<int>(model_.items().size())) { wheel_ = 0; return; }
    wheel_ += delta;
    bool moved = false;
    while (std::abs(wheel_) >= WHEEL_DELTA) {
        int step = wheel_ < 0 ? 1 : -1; wheel_ += step * WHEEL_DELTA;
        const auto& windows = model_.items()[index].windows;
        if (windows.empty()) break;
        if (auto next = nextWindow(windows, list_.foreground(), step)) { list_.activate(next); moved = true; }
    }
    if (moved) { closePreview(); refresh(); }
}
void DockWindow::menu(int index) {
    if (index < 0 || index >= static_cast<int>(model_.items().size())) { emptyMenu(); return; }
    DockItem item = model_.items()[index]; // a copy: the list may change while the menu is open
    closePreview();
    HMENU m = CreatePopupMenu();
    int count = static_cast<int>(std::min<std::size_t>(item.windows.size(), 10));
    for (int i = 0; i < count; ++i) AppendMenuW(m, MF_STRING, IdWindow + i, menuText(list_.title(item.windows[i])).c_str());
    if (count) AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    if (!item.path.empty()) AppendMenuW(m, MF_STRING, IdNew, item.running() ? L"New window" : L"Open");
    if (!item.path.empty()) AppendMenuW(m, MF_STRING, item.pinned ? IdUnpin : IdPin, item.pinned ? L"Remove from the dock" : L"Keep in the dock");
    int places = kept(); // without a mouse to drag with, kept programs move one place at a time
    if (index < places && index > 0) AppendMenuW(m, MF_STRING, IdLeft, L"Move left");
    if (index < places && index + 1 < places) AppendMenuW(m, MF_STRING, IdRight, L"Move right");
    if (item.running()) AppendMenuW(m, MF_STRING, IdClose, item.windows.size() > 1 ? (L"Close all " + std::to_wstring(item.windows.size()) + L" windows").c_str() : L"Close window");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, IdSettings, L"Dock settings");
    POINT at{}; GetCursorPos(&at);
    SetForegroundWindow(window_); // so the menu closes when the pointer goes elsewhere
    int chosen = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_BOTTOMALIGN | TPM_CENTERALIGN | TPM_NONOTIFY, at.x, at.y, 0, window_, nullptr);
    PostMessageW(window_, WM_NULL, 0, 0);
    DestroyMenu(m);
    if (chosen >= IdWindow && chosen < IdWindow + count) list_.activate(item.windows[chosen - IdWindow]);
    else if (chosen == IdNew) list_.launch(item.path);
    else if (chosen == IdPin || chosen == IdUnpin) { if (actions_.pin) actions_.pin(item.path, chosen == IdPin); }
    else if (chosen == IdClose) { for (auto w : item.windows) list_.close(w); }
    else if (chosen == IdSettings) { if (actions_.settings) actions_.settings(); }
    else if (chosen == IdLeft || chosen == IdRight) { move(index, chosen == IdLeft ? index - 1 : index + 1); return; }
    if (chosen) refresh();
}
void DockWindow::openPreview(int index) {
    closePreview();
    const auto& items = model_.items();
    if (!options_.previews || !list_.real() || index < 0 || index >= static_cast<int>(items.size()) || !items[index].running()) return;
    previewItem_ = index;
    const auto& item = items[index];
    int count = static_cast<int>(std::min<std::size_t>(item.windows.size(), mostPreviews)), x = px(previewPad);
    for (int i = 0; i < count; ++i) {
        Thumb t; t.window = item.windows[i]; t.title = list_.title(t.window);
        HWND source = reinterpret_cast<HWND>(t.window);
        t.minimized = IsIconic(source) != FALSE;
        t.cell = {x, px(previewPad), x + px(previewWidth), px(previewPad + pictureHeight + titleHeight)};
        t.picture = {x + px(6), px(previewPad + 6), x + px(previewWidth - 6), px(previewPad + pictureHeight)};
        t.close = {t.cell.right - px(28), t.cell.bottom - px(titleHeight - 2), t.cell.right - px(4), t.cell.bottom - px(2)};
        HTHUMBNAIL thumbnail = nullptr;
        if (!t.minimized && SUCCEEDED(DwmRegisterThumbnail(preview_, source, &thumbnail))) {
            SIZE from{}; DwmQueryThumbnailSourceSize(thumbnail, &from);
            RECT to = t.picture;
            int boxW = to.right - to.left, boxH = to.bottom - to.top;
            if (from.cx > 0 && from.cy > 0) {
                double scale = std::min(static_cast<double>(boxW) / from.cx, static_cast<double>(boxH) / from.cy);
                int fw = static_cast<int>(from.cx * scale), fh = static_cast<int>(from.cy * scale);
                to.left += (boxW - fw) / 2; to.top += (boxH - fh) / 2; to.right = to.left + fw; to.bottom = to.top + fh;
            }
            DWM_THUMBNAIL_PROPERTIES p{};
            p.dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_VISIBLE | DWM_TNP_SOURCECLIENTAREAONLY | DWM_TNP_OPACITY;
            p.rcDestination = to; p.fVisible = TRUE; p.fSourceClientAreaOnly = FALSE; p.opacity = 255;
            DwmUpdateThumbnailProperties(thumbnail, &p);
            t.handle = thumbnail;
        }
        thumbs_.push_back(t);
        x += px(previewWidth + previewGap);
    }
    int w = x - px(previewGap) + px(previewPad), h = px(previewPad * 2 + pictureHeight + titleHeight);
    auto monitor = primary();
    int cx = place_.left + (slots_[index].left + slots_[index].right) / 2;
    int left = std::max<int>(monitor.rcWork.left + px(8), std::min<int>(cx - w / 2, monitor.rcWork.right - px(8) - w));
    int top = place_.top + px(headroom - 8) - h;
    SetWindowRgn(preview_, CreateRoundRectRgn(0, 0, w + 1, h + 1, px(16), px(16)), FALSE);
    SetWindowPos(preview_, HWND_TOPMOST, left, top, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(preview_, nullptr, TRUE);
    draw(); // without the name, which the previews show
}
void DockWindow::closePreview() {
    for (auto& t : thumbs_) if (t.handle) DwmUnregisterThumbnail(static_cast<HTHUMBNAIL>(t.handle));
    thumbs_.clear();
    bool was = previewItem_ >= 0;
    previewItem_ = thumbHover_ = -1;
    if (preview_) ShowWindow(preview_, SW_HIDE);
    if (was && revealed_) draw();
}
void DockWindow::drawPreview(HDC dc) {
    RECT all{}; GetClientRect(preview_, &all);
    using namespace Gdiplus;
    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    Colors c;
    SolidBrush back(argb(c.bar)); g.FillRectangle(&back, 0, 0, all.right, all.bottom);
    FontFamily family(L"Segoe UI");
    Font title(&family, static_cast<REAL>(px(12)), FontStyleRegular, UnitPixel);
    StringFormat line; line.SetLineAlignment(StringAlignmentCenter); line.SetTrimming(StringTrimmingEllipsisCharacter); line.SetFormatFlags(StringFormatFlagsNoWrap);
    StringFormat centered; centered.SetAlignment(StringAlignmentCenter); centered.SetLineAlignment(StringAlignmentCenter);
    for (int i = 0; i < static_cast<int>(thumbs_.size()); ++i) {
        const auto& t = thumbs_[i];
        if (i == thumbHover_) {
            GraphicsPath cell; roundRect(cell, static_cast<REAL>(t.cell.left), static_cast<REAL>(t.cell.top), static_cast<REAL>(t.cell.right - t.cell.left), static_cast<REAL>(t.cell.bottom - t.cell.top), static_cast<REAL>(px(10)));
            SolidBrush lit(argb(c.raised)); g.FillPath(&lit, &cell);
        }
        if (!t.handle) { // minimized windows have no live picture
            SolidBrush ink(argb(c.muted));
            RectF box(static_cast<REAL>(t.picture.left), static_cast<REAL>(t.picture.top), static_cast<REAL>(t.picture.right - t.picture.left), static_cast<REAL>(t.picture.bottom - t.picture.top));
            g.DrawString(t.minimized ? L"Minimized" : L"No preview", -1, &title, box, &centered, &ink);
        }
        SolidBrush ink(argb(c.text)), soft(argb(i == thumbHover_ ? c.text : c.muted));
        RectF text(static_cast<REAL>(t.cell.left + px(8)), static_cast<REAL>(t.cell.bottom - px(titleHeight)), static_cast<REAL>(t.close.left - t.cell.left - px(10)), static_cast<REAL>(px(titleHeight)));
        g.DrawString(t.title.c_str(), -1, &title, text, &line, &ink);
        Pen cross(argb(i == thumbHover_ ? c.text : c.muted), static_cast<REAL>(std::max(1, px(1)) * 1.5f));
        float mx = (t.close.left + t.close.right) / 2.f, my = (t.close.top + t.close.bottom) / 2.f, d = static_cast<float>(px(4));
        g.DrawLine(&cross, mx - d, my - d, mx + d, my + d); g.DrawLine(&cross, mx - d, my + d, mx + d, my - d);
        (void)soft;
    }
}
LRESULT CALLBACK DockWindow::dockProc(HWND hwnd, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_NCCREATE) SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
    auto self = reinterpret_cast<DockWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (self && self->window_ == hwnd) {
        try { return self->dockMessage(message, w, l); } catch (...) { return 0; }
    }
    return DefWindowProcW(hwnd, message, w, l);
}
LRESULT CALLBACK DockWindow::previewProc(HWND hwnd, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_NCCREATE) SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
    auto self = reinterpret_cast<DockWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (self && self->preview_ == hwnd) {
        try { return self->previewMessage(message, w, l); } catch (...) { return 0; }
    }
    return DefWindowProcW(hwnd, message, w, l);
}
LRESULT DockWindow::dockMessage(UINT message, WPARAM w, LPARAM l) {
    static const UINT taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    if (message == taskbarCreated && taskbarCreated) { if (actions_.taskbarCreated) actions_.taskbarCreated(); return 0; }
    switch (message) {
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_TIMER:
        if (w == Poll) poll();
        else if (w == Hover) { KillTimer(window_, Hover); if (!dragging_ && hover_ >= 0 && previewItem_ < 0) openPreview(hover_); }
        return 0;
    case WM_MOUSEMOVE: {
        if (!tracking_) { TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window_, 0}; tracking_ = TrackMouseEvent(&track) != FALSE; }
        POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        if (birdPress_) { // the bird follows the pointer once it moves far enough to be a drag
            if (!birdDragging_ && (std::abs(p.x - birdAt_.x) > GetSystemMetrics(SM_CXDRAG) || std::abs(p.y - birdAt_.y) > GetSystemMetrics(SM_CYDRAG))) {
                birdDragging_ = true; closePreview(); birdDrag_.begin(static_cast<BirdMood>(bird_), dpi_); draw();
            }
            if (birdDragging_) { POINT at{}; GetCursorPos(&at); birdDrag_.follow(at); }
            return 0;
        }
        if (pressed_ >= 0 && (w & MK_LBUTTON)) drag(p);
        if (dragging_) return 0;
        int now = hit(p);
        if (now != hover_) {
            hover_ = now;
            if (previewItem_ >= 0 && now >= 0 && now != previewItem_) openPreview(now); // moving along, previews follow at once
            else if (now >= 0 && previewItem_ < 0 && options_.previews && list_.real() && model_.items()[now].running()) SetTimer(window_, Hover, 450, nullptr);
            draw();
        }
        return 0;
    }
    case WM_MOUSELEAVE: tracking_ = false; KillTimer(window_, Hover); if (hover_ >= 0 && !dragging_) { hover_ = -1; draw(); } return 0;
    case WM_LBUTTONDOWN:
        if (bird_ && PtInRect(&birdBox_, POINT{GET_X_LPARAM(l), GET_Y_LPARAM(l)})) {
            birdPress_ = true; birdAt_ = POINT{GET_X_LPARAM(l), GET_Y_LPARAM(l)}; SetCapture(window_); return 0;
        }
        pressAt_ = POINT{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        pressed_ = hit(pressAt_);
        if (pressed_ >= 0 && pressed_ < kept()) SetCapture(window_); // the drag goes on when the pointer leaves the dock
        return 0;
    case WM_LBUTTONUP: {
        if (birdPress_) { endBirdDrag(true); return 0; }
        if (dragging_) { endDrag(true); return 0; }
        if (GetCapture() == window_) ReleaseCapture();
        int at = hit(POINT{GET_X_LPARAM(l), GET_Y_LPARAM(l)}); if (at >= 0 && at == pressed_) click(at); pressed_ = -1; return 0;
    }
    case WM_CAPTURECHANGED: if (reinterpret_cast<HWND>(l) != window_) { endDrag(false); endBirdDrag(false); } return 0; // another window took the pointer: nothing moves
    case WM_MBUTTONUP: { int at = hit(POINT{GET_X_LPARAM(l), GET_Y_LPARAM(l)}); if (at >= 0) { list_.launch(model_.items()[at].path); refresh(); } return 0; }
    case WM_RBUTTONUP: menu(hit(POINT{GET_X_LPARAM(l), GET_Y_LPARAM(l)})); return 0;
    case WM_MOUSEWHEEL: { // a program's windows, one after another
        POINT at{GET_X_LPARAM(l), GET_Y_LPARAM(l)}; ScreenToClient(window_, &at);
        turn(hit(at), GET_WHEEL_DELTA_WPARAM(w));
        return 0;
    }
    case WM_DPICHANGED: dpi_ = HIWORD(w); icons_.clear(); position(); if (revealed_) draw(); return 0;
    case WM_DISPLAYCHANGE: case WM_SETTINGCHANGE: position(); if (revealed_) draw(); return 0;
    }
    return DefWindowProcW(window_, message, w, l);
}
LRESULT DockWindow::previewMessage(UINT message, WPARAM w, LPARAM l) {
    switch (message) {
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: { PAINTSTRUCT paint; HDC dc = BeginPaint(preview_, &paint); drawPreview(dc); EndPaint(preview_, &paint); return 0; }
    case WM_MOUSEMOVE: {
        if (!previewTracking_) { TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, preview_, 0}; previewTracking_ = TrackMouseEvent(&track) != FALSE; }
        POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)}; int now = -1;
        for (int i = 0; i < static_cast<int>(thumbs_.size()); ++i) if (PtInRect(&thumbs_[i].cell, p)) now = i;
        if (now != thumbHover_) { thumbHover_ = now; InvalidateRect(preview_, nullptr, FALSE); }
        return 0;
    }
    case WM_MOUSELEAVE: previewTracking_ = false; if (thumbHover_ >= 0) { thumbHover_ = -1; InvalidateRect(preview_, nullptr, FALSE); } return 0;
    case WM_LBUTTONUP: {
        POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        for (const auto& t : thumbs_) {
            if (PtInRect(&t.close, p)) { auto window = t.window; closePreview(); list_.close(window); return 0; }
            if (PtInRect(&t.cell, p)) { auto window = t.window; closePreview(); list_.activate(window); refresh(); return 0; }
        }
        return 0;
    }
    }
    return DefWindowProcW(preview_, message, w, l);
}
}
