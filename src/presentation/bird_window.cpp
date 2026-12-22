#include "bird_window.h"
#include "bird.h"

namespace dayapp {
namespace {
struct Mood { BirdMood mood; const wchar_t* name; const wchar_t* when; };
const Mood moods[] = {
    {BirdMood::Perched, L"Perched", L"Nothing is going on"},
    {BirdMood::Listening, L"Listening", L"Music or a video plays"},
    {BirdMood::Alert, L"Alert", L"A task is due or the power is about to go"},
    {BirdMood::Cheering, L"Cheering", L"You finished a task"},
    {BirdMood::Asleep, L"Asleep", L"At night, or after 20 minutes away"},
};
}
BirdWindow::BirdWindow(Options& options, std::function<void(int)> changed)
    : Panel(L"Perch.Bird", L"Perch bird"), options_(options), changed_(std::move(changed)) {}

void BirdWindow::build() {
    title_ = label(L"Perch bird", Font::Title);
    on_ = check(L"Show Perch's bird on the closed notch", On, options_.on);
    about_ = label(L"The bird from Perch's logo sits at the left of the closed notch and reacts to what the notch shows. Everything it reacts to is shown in words too.", Font::Small);
    std::wstring name;
    for (const auto& m : moods) name += std::wstring(m.name) + L": " + m.when + L". ";
    moods_ = art(Moods, name); // for screen readers
    sleeps_ = check(L"Let it sleep at night and while I am away", Sleeps, options_.sleeps);
    status_ = label(L"", Font::Small);
    useStatus(status_);
}
int BirdWindow::arrange(int width) {
    int y = 8;
    place(title_, 0, y, width, 32); y += 42;
    place(on_, 0, y, width, 32); y += 36;
    place(about_, 0, y, width, 58); y += 66;
    int rows = static_cast<int>(sizeof(moods) / sizeof(moods[0]));
    place(moods_, 0, y, width, rows * 52 + 12); y += rows * 52 + 20;
    place(sleeps_, 0, y, width, 32); y += 40;
    place(status_, 0, y, width, 40);
    return y + 44;
}
void BirdWindow::update() {
    if (!window_) return;
    setChecked(on_, options_.on); setChecked(sleeps_, options_.sleeps);
    EnableWindow(sleeps_, options_.on);
    redraw(moods_);
}
bool BirdWindow::draw(const DRAWITEMSTRUCT& item) {
    if (item.CtlID != Moods) return false;
    HDC dc = item.hDC; RECT r = item.rcItem;
    ui::fill(dc, r, palette.canvas);
    ui::rounded(dc, r, static_cast<float>(px(10)), palette.surface, palette.line);
    int row = px(52), top = r.top + px(6);
    int i = 0;
    for (const auto& m : moods) {
        RECT line{r.left + px(14), top + i * row, r.right - px(14), top + (i + 1) * row};
        float size = static_cast<float>(px(36));
        drawBird(dc, static_cast<float>(line.left), static_cast<float>((line.top + line.bottom) / 2) - size / 2, size,
                 m.mood, palette.accent, palette.accentText, palette.accent); // each mood, on or off, so it can be known before turning it on
        RECT name = line; name.left += px(54); name.right = name.left + px(104);
        ui::label(dc, m.name, name, font(Font::Strong), palette.text);
        RECT when = line; when.left = name.right + px(6);
        ui::label(dc, m.when, when, font(Font::Small), palette.muted);
        ++i;
    }
    return true;
}
void BirdWindow::command(int id, int code) {
    if (code != BN_CLICKED) return;
    if (id == On) options_.on = checked(on_);
    else if (id == Sleeps) options_.sleeps = checked(sleeps_);
    else return;
    changed_(id);
    update();
}
}
