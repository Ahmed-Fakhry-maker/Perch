#include "bird_window.h"
#include "bird.h"

namespace dayapp {
using ui::Canvas; using ui::Icon; using ui::Type;
namespace {
struct Mood { BirdMood mood; const wchar_t* name; const wchar_t* when; };
const Mood list[] = {
    {BirdMood::Perched, L"Perched", L"Nothing is going on"},
    {BirdMood::Listening, L"Listening", L"Music or a video plays"},
    {BirdMood::Alert, L"Alert", L"Something is due or needs you now"},
    {BirdMood::Cheering, L"Cheering", L"You finished a task"},
    {BirdMood::Asleep, L"Asleep", L"At night, or after 20 minutes away"},
};
}
BirdWindow::BirdWindow(Options& options, std::function<void(int)> changed)
    : Board(L"Perch.Bird", L"Perch bird"), options_(options), changed_(std::move(changed)) {}
void BirdWindow::make() {
    on_ = parts.toggle(On, Icon::NotchBird, L"Bird on the notch", options_.on);
    sleeps_ = parts.toggle(Sleeps, Icon::ClearNight, L"Let it sleep", options_.sleeps); parts.tip(sleeps_, L"At night, and while you are away");
    dock_ = parts.toggle(OnDock, Icon::BirdDock, L"Sit on the dock", options_.onDock); parts.tip(dock_, L"At the left of the dock, while it shows. You can also drag the bird between the notch and the dock");
    about_ = parts.picture(L"Perch's bird sits at the left of the closed notch, or on the dock, and reacts to what Perch shows. Everything it reacts to is shown in words too.", [this](Canvas& c) {
        c.card(); float size = static_cast<float>(px(40));
        drawBird(c.dc, static_cast<float>(px(14)), static_cast<float>(px(26)), size, BirdMood::Perched, c.accent(), c.p.accentText, c.accent());
        c.text(L"A small companion", 66, 13, c.width - 12, Type::Body, c.text());
        c.lines(L"It reacts to what Perch shows, in words too.", 66, 42, c.width - 12, 2, 18, Type::Small, c.muted());
    });
    for (int i = 0; i < moods; ++i) mood_[i] = parts.picture(std::wstring(list[i].name) + L": " + list[i].when, [this, i](Canvas& c) { // each mood, on or off, so it can be known before turning it on
        c.card(); drawBird(c.dc, static_cast<float>(px(12)), static_cast<float>(px(9)), static_cast<float>(px(32)), list[i].mood, c.accent(), c.p.accentText, c.accent());
        c.text(list[i].name, 54, 17, c.width - 6, Type::SmallStrong, c.text()); c.lines(list[i].when, 12, 51, c.width - 8, 2, 17, Type::Small, c.muted());
    });
}
void BirdWindow::compose(int from) {
    if (from) { for (int i = 0; i < moods; ++i) put(mood_[i], 145.6 * i, 0, 137.6, 96); return; }
    put(on_, 0, 0, 234.67, 44); put(sleeps_, 0, 52, 234.67, 44); put(dock_, 242.67, 0, 234.67, 44); put(about_, 485.33, 0, 234.67, 96);
}
void BirdWindow::update() {
    if (!window_) return;
    parts.turn(on_, options_.on); parts.turn(sleeps_, options_.sleeps); parts.turn(dock_, options_.onDock);
    for (HWND part : {sleeps_, dock_}) if ((IsWindowEnabled(part) != FALSE) != options_.on) EnableWindow(part, options_.on);
}
void BirdWindow::command(int id, int code) {
    if (code != BN_CLICKED) return;
    if (id == On) options_.on = ui::Parts::on(on_); else if (id == Sleeps) options_.sleeps = ui::Parts::on(sleeps_);
    else if (id == OnDock) options_.onDock = ui::Parts::on(dock_); else return;
    changed_(id); update();
}
}
