/// @file closable_thread.cpp
/// ClosableThread's life: waited for up to a limit, never killed.
#include "afterglow/platform/closable_thread.hpp"

#include <system_error>
#include <utility>

namespace afterglow::platform {

ClosableThread::~ClosableThread() {
    if (thread_.joinable()) {
        thread_.join();
    }
}

bool ClosableThread::start(std::function<void()> body) {
    auto over = std::make_shared<Over>();
    try {
        thread_ = std::thread([run = std::move(body), over]() mutable {
            lowerThisThread();
            try {
                run();
            } catch (...) { // the seller's code, or no memory: never through the host
            }
            run = nullptr; // what it owned goes here, before anyone is told it is over
            {
                const std::lock_guard<std::mutex> lock(over->m);
                over->yes = true;
            }
            over->changed.notify_all();
        });
    } catch (const std::system_error&) {
        return false;
    }
    over_ = std::move(over);
    return true;
}

bool ClosableThread::close(int ms) {
    if (!thread_.joinable()) {
        return true;
    }
    if (ended(ms)) {
        thread_.join(); // out of this binary's code altogether, which the body's end isn't yet
        return true;
    }
    (void)keepBinaryLoaded();
    thread_.detach();
    return false;
}

} // namespace afterglow::platform
