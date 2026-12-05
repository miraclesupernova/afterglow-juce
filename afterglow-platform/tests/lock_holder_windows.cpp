// LockHolder on Windows: this test binary started again with kLockHolderFlag, its report
// coming back through a pipe on its stdout (child_windows.hpp).
#include "afterglow/platform/file_lock.hpp"
#include "child_windows.hpp"
#include "lock_holder.hpp"

#include <string>

int lockHolderMain() {
    const auto args = wideArguments(); // exe, flag, path, holdMs
    if (args.size() != 4) {
        return 2;
    }
    const int holdMs = std::stoi(args[3]);
    afterglow::platform::FileLock held(args[2]);
    const char ok = held.acquire(1000) ? '1' : '0';
    DWORD written = 0;
    ::WriteFile(::GetStdHandle(STD_OUTPUT_HANDLE), &ok, 1, &written, nullptr);
    ::Sleep(holdMs < 0 ? INFINITE : static_cast<DWORD>(holdMs));
    // Ends at once, the lock still held (no destructor runs): the system releases it.
    ::TerminateProcess(::GetCurrentProcess(), 0);
    return 0;
}

struct LockHolder::Impl {
    Child child;
};

LockHolder::LockHolder(const std::string& path, int holdMs) : impl_(std::make_unique<Impl>()) {
    impl_->child =
        startSelf({widen(kLockHolderFlag), widen(path), std::to_wstring(holdMs)}, nullptr);
}

LockHolder::~LockHolder() {
    kill();
    if (impl_->child.output != nullptr) {
        ::CloseHandle(impl_->child.output);
    }
}

bool LockHolder::holds() {
    char ok = 0;
    DWORD n = 0;
    return impl_->child.output != nullptr &&
           ::ReadFile(impl_->child.output, &ok, 1, &n, nullptr) != 0 && n == 1 && ok == '1';
}

void LockHolder::kill() {
    if (impl_->child.process != nullptr) {
        ::TerminateProcess(impl_->child.process, 1);
        wait();
    }
}

void LockHolder::wait() {
    if (impl_->child.process != nullptr) {
        ::WaitForSingleObject(impl_->child.process, INFINITE);
        ::CloseHandle(impl_->child.process);
        impl_->child.process = nullptr;
    }
}
