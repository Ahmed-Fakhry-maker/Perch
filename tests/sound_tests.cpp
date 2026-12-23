// Sound controls with the stand-in, which changes nothing in Windows, and the names of apps using
// the microphone or camera as Windows records them.
#include "../src/platform/audio_control.h"
#include <iostream>

using namespace dayapp;
namespace {
int checks = 0;
void expect(bool condition, const char* message) { ++checks; if (!condition) throw std::runtime_error(message); }
void names() {
    expect(appNameFromConsentKey(L"C:#Program Files#Zoom#bin#Zoom.exe") == L"Zoom", "A desktop app");
    expect(appNameFromConsentKey(L"C:#Users#me#AppData#Local#Discord#app-1.0.9#Discord.exe") == L"Discord", "Another");
    expect(appNameFromConsentKey(L"Microsoft.WindowsCamera_8wekyb3d8bbwe") == L"WindowsCamera", "A Store app");
    expect(appNameFromConsentKey(L"MSTeams_8wekyb3d8bbwe") == L"MSTeams", "Without a publisher prefix");
    expect(appNameFromConsentKey(L"C:#tools#recorder") == L"recorder" && appNameFromConsentKey(L"C:#") == L"An app" && appNameFromConsentKey(L"") == L"An app", "Odd keys");
}
// With a disposable key of its own, never Windows' record of apps.
void registryWatch() {
    auto path = L"Software\\Perch.WatchTests." + std::to_wstring(GetCurrentProcessId());
    HKEY key = nullptr, app = nullptr;
    expect(RegCreateKeyExW(HKEY_CURRENT_USER, path.c_str(), 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &key, nullptr) == ERROR_SUCCESS, "A disposable key");
    auto waitFor = [](RegistryWatch& watch) { for (int waited = 0; waited < 1000; waited += 10) { if (watch.changed()) return true; Sleep(10); } return false; };
    try {
        RegistryWatch watch(HKEY_CURRENT_USER, path);
        expect(watch.changed(), "Read at first");
        expect(!watch.changed() && !watch.changed(), "Then not while nothing changes");
        expect(RegCreateKeyExW(key, L"C:#Tools#Recorder.exe", 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &app, nullptr) == ERROR_SUCCESS, "An app's key");
        expect(waitFor(watch), "A new app is seen");
        expect(!watch.changed(), "Once");
        ULONGLONG stop = 0;
        RegSetValueExW(app, L"LastUsedTimeStop", 0, REG_QWORD, reinterpret_cast<const BYTE*>(&stop), sizeof(stop));
        expect(waitFor(watch) && !watch.changed(), "So is a change in it");
        RegistryWatch missing(HKEY_CURRENT_USER, path + L"\\Missing");
        expect(missing.changed() && missing.changed(), "Without the key, always read");
    } catch (...) {
        if (app) RegCloseKey(app);
        RegCloseKey(key); RegDeleteTreeW(HKEY_CURRENT_USER, path.c_str());
        throw;
    }
    RegCloseKey(app); RegCloseKey(key);
    expect(RegDeleteTreeW(HKEY_CURRENT_USER, path.c_str()) == ERROR_SUCCESS, "The disposable key is removed");
}
void standIn() {
    auto audio = makeAudioControl(false);
    expect(audio->available() && audio->volume() == 40 && !audio->muted(), "Starts at 40%");
    audio->setVolume(75); audio->setMuted(true);
    expect(audio->volume() == 75 && audio->muted(), "Remembers changes");
    audio->setVolume(150); expect(audio->volume() == 100, "At most 100%");
    audio->setVolume(-5); expect(audio->volume() == 0, "At least 0%");
    audio->setMicrophoneMuted(true); expect(audio->hasMicrophone() && audio->microphoneMuted(), "Microphone");
    auto outputs = audio->outputs();
    expect(outputs.size() == 2 && outputs[0].isDefault && !outputs[1].isDefault, "Two outputs, the first in use");
    audio->chooseOutput(outputs[1].id);
    outputs = audio->outputs();
    expect(!outputs[0].isDefault && outputs[1].isDefault && audio->canChooseOutput(), "Another output");
    expect(audio->usageMayHaveChanged() && audio->usageMayHaveChanged(), "The stand-in is read every time");
}
}
int main() {
    try {
        names(); registryWatch(); standIn();
        std::cout << "PASS: " << checks << " sound checks (app names, registry watch on a disposable key, stand-in sound; no volume, device or microphone changed).\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL after " << checks << " checks: " << e.what() << "\n";
        return 1;
    }
}
