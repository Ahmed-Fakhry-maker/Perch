#pragma once
#include "../application/media_clock.h"
#include <memory>

namespace dayapp {
// Reads the media controls that Windows shares between apps (Windows 10 version 1809 or later).
// One worker, started by the first request, does the waiting. It sleeps between requests.
class MediaSession {
    struct Impl;
    std::unique_ptr<Impl> impl_;
public:
    MediaSession();
    ~MediaSession();
    void request();             // asks for a newer sample without waiting for it
    void toggle();              // plays or pauses what the latest sample describes
    MediaSample latest() const;
};
}
