#pragma once
#include "windows_util.h"
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>

namespace dayapp {
// One background thread for calls that can take a while, such as asking a monitor for its
// brightness. Jobs run in order. The thread joins COM's multithreaded apartment.
class Worker {
    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<std::function<void()>> jobs_;
    bool closed_ = false;
    std::thread thread_;
    void run() {
        HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        for (;;) {
            std::function<void()> job;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                wake_.wait(lock, [this] { return closed_ || !jobs_.empty(); });
                if (jobs_.empty()) break; // closed, and nothing left
                job = std::move(jobs_.front()); jobs_.pop_front();
            }
            try { job(); } catch (...) {}
        }
        if (SUCCEEDED(com)) CoUninitialize();
    }
public:
    Worker() : thread_([this] { run(); }) {}
    ~Worker() { shutdown(nullptr); }
    Worker(const Worker&) = delete;
    Worker& operator=(const Worker&) = delete;
    void post(std::function<void()> job) {
        { std::lock_guard<std::mutex> lock(mutex_); if (closed_) return; jobs_.push_back(std::move(job)); }
        wake_.notify_one();
    }
    // Replaces jobs not yet started, so a slider sends only its latest position.
    void replace(std::function<void()> job) {
        { std::lock_guard<std::mutex> lock(mutex_); if (closed_) return; jobs_.clear(); jobs_.push_back(std::move(job)); }
        wake_.notify_one();
    }
    // Drops waiting jobs, runs last on the thread (to release what was made there), then ends it.
    void shutdown(std::function<void()> last) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (closed_) return;
            jobs_.clear();
            if (last) jobs_.push_back(std::move(last));
            closed_ = true;
        }
        wake_.notify_one();
        if (thread_.joinable()) thread_.join();
    }
};
}
