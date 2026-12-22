// The background worker, and the stand-in screens and radios. Nothing here changes Windows.
#include "../src/platform/worker.h"
#include "../src/platform/quick_controls.h"
#include <atomic>
#include <iostream>

using namespace dayapp;
namespace {
int checks = 0;
void expect(bool ok, const char* message) { ++checks; if (!ok) throw std::runtime_error(message); }
struct Signal {
    HANDLE event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    ~Signal() { CloseHandle(event); }
    void set() const { SetEvent(event); }
    bool wait(DWORD ms = 5000) const { return WaitForSingleObject(event, ms) == WAIT_OBJECT_0; }
};
void worker() {
    std::vector<int> order; std::mutex mutex;
    {
        Worker w; Signal done;
        for (int i = 0; i < 5; ++i) w.post([&, i] { std::lock_guard<std::mutex> lock(mutex); order.push_back(i); });
        w.post([&] { done.set(); });
        expect(done.wait(), "Jobs run");
    }
    expect(order == std::vector<int>({0, 1, 2, 3, 4}), "in the order they were posted");
    {
        Worker w; Signal gate, done; std::atomic<int> ran{0};
        w.post([&] { gate.wait(); });
        w.post([&] { ran += 1; });
        w.post([&] { ran += 10; });
        w.replace([&] { ran += 100; });
        w.post([&] { done.set(); });
        gate.set();
        expect(done.wait() && ran == 100, "A replacement drops the jobs not yet started");
    }
    {
        Worker w; Signal gate, started; std::atomic<int> dropped{0}; std::atomic<DWORD> jobThread{0}, lastThread{0};
        HRESULT apartment = E_FAIL;
        w.post([&] {
            started.set();
            jobThread = GetCurrentThreadId();
            apartment = CoInitializeEx(nullptr, COINIT_MULTITHREADED); // already joined: S_FALSE
            if (SUCCEEDED(apartment)) CoUninitialize();
            gate.wait();
        });
        w.post([&] { dropped = 1; });
        expect(started.wait(), "The first job starts");
        std::thread opener([&] { Sleep(100); gate.set(); });
        w.shutdown([&] { lastThread = GetCurrentThreadId(); });
        opener.join();
        expect(apartment == S_FALSE, "Jobs run in COM's multithreaded apartment");
        expect(dropped == 0, "Stopping drops the jobs still waiting");
        expect(lastThread != 0 && lastThread == jobThread, "and runs the last one on the worker's thread");
        w.post([&] { dropped = 2; });
        w.shutdown(nullptr);
        expect(dropped == 0, "Nothing runs once it has stopped");
    }
}
void standIn() {
    auto controls = makeQuickControls(false);
    auto displays = controls->displays();
    expect(displays.size() == 2 && displays[0].builtIn && displays[0].brightness == 70 && !displays[1].builtIn, "Two stand-in screens");
    controls->setBrightness(displays[1], 140);
    controls->setBrightness(displays[0], 35);
    displays = controls->displays();
    expect(displays[1].brightness == 100 && displays[0].brightness == 35, "Brightness is kept between 0 and 100, per screen");
    QuickState state; state.radios = controls->radios();
    expect(state.radio(RadioKind::WiFi) && state.radio(RadioKind::WiFi)->on, "Wi-Fi starts on");
    expect(state.radio(RadioKind::Bluetooth) && !state.radio(RadioKind::Bluetooth)->on, "Bluetooth starts off");
    int signal = 0;
    expect(controls->wifiNetwork(signal) == L"Stand-in network" && signal == 80, "Connected");
    controls->setRadio(RadioKind::WiFi, false);
    controls->setRadio(RadioKind::Bluetooth, true);
    state.radios = controls->radios();
    expect(!state.radio(RadioKind::WiFi)->on && state.radio(RadioKind::Bluetooth)->on, "Radios turn on and off");
    expect(controls->wifiNetwork(signal).empty() && signal == 0, "No network with Wi-Fi off");
    QuickState none;
    expect(none.radio(RadioKind::WiFi) == nullptr, "No radio until one is listed");
}
}
int main() {
    try {
        worker();
        standIn();
        std::cout << "PASS: " << checks << " checks (background worker, stand-in brightness and radios; nothing changed in Windows).\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL after " << checks << ": " << error.what() << "\n";
        return 1;
    }
}
