/// @file closable_thread_posix.cpp
/// ClosableThread on macOS and Linux.
#include "afterglow/platform/closable_thread.hpp"

#include <chrono>
#include <dlfcn.h>
#if defined(__APPLE__)
#include <pthread/qos.h>
#endif

namespace afterglow::platform {

void ClosableThread::lowerThisThread() noexcept {
#if defined(__APPLE__)
    ::pthread_set_qos_class_self_np(QOS_CLASS_UTILITY, 0);
#endif // Linux: an ordinary thread's priority is all an ordinary program may set
}

bool ClosableThread::ended(int ms) {
    std::unique_lock<std::mutex> lock(over_->m);
    return over_->changed.wait_for(lock, std::chrono::milliseconds(ms),
                                   [this] { return over_->yes; });
}

bool keepBinaryLoaded() noexcept {
    static const char here = 0;
    Dl_info own{};
    return ::dladdr(&here, &own) != 0 && own.dli_fname != nullptr &&
           ::dlopen(own.dli_fname, RTLD_LAZY | RTLD_NOLOAD | RTLD_NODELETE) != nullptr;
}

} // namespace afterglow::platform
