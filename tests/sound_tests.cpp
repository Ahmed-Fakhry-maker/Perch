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
}
}
int main() {
    try {
        names(); standIn();
        std::cout << "PASS: " << checks << " sound checks (app names, stand-in sound; no volume, device or microphone changed).\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL after " << checks << " checks: " << e.what() << "\n";
        return 1;
    }
}
