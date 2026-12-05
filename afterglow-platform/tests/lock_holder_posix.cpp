// LockHolder on macOS and Linux: a forked child.
#include "afterglow/platform/file_lock.hpp"
#include "lock_holder.hpp"

#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

struct LockHolder::Impl {
    pid_t pid = -1;
    int ready = -1;
};

LockHolder::LockHolder(const std::string& path, int holdMs) : impl_(std::make_unique<Impl>()) {
    int ready[2];
    if (::pipe(ready) != 0) {
        return;
    }
    const pid_t child = ::fork();
    if (child == 0) {
        ::close(ready[0]);
        afterglow::platform::FileLock held(path);
        const char ok = held.acquire(1000) ? '1' : '0';
        (void)::write(ready[1], &ok, 1);
        if (holdMs < 0) {
            for (;;) {
                ::pause();
            }
        }
        ::usleep(static_cast<useconds_t>(holdMs) * 1000);
        ::_exit(0); // releases by exiting
    }
    ::close(ready[1]);
    if (child < 0) {
        ::close(ready[0]);
        return;
    }
    impl_->pid = child;
    impl_->ready = ready[0];
}

LockHolder::~LockHolder() {
    kill();
    if (impl_->ready >= 0) {
        ::close(impl_->ready);
    }
}

bool LockHolder::holds() {
    char ok = 0;
    return impl_->ready >= 0 && ::read(impl_->ready, &ok, 1) == 1 && ok == '1';
}

void LockHolder::kill() {
    if (impl_->pid > 0) {
        ::kill(impl_->pid, SIGKILL);
        wait();
    }
}

void LockHolder::wait() {
    if (impl_->pid > 0) {
        ::waitpid(impl_->pid, nullptr, 0);
        impl_->pid = -1;
    }
}
