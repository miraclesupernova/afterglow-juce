/// @file desktop_linux.cpp
/// Opening a page or a folder on Linux: xdg-open, started without a shell.
#include "afterglow/platform/desktop.hpp"

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <fcntl.h>
#include <string>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

namespace afterglow::platform {
namespace {

/// The first program called name in $PATH's folders that this user may run, or empty.
std::string programInPath(const std::string& name) {
    const char* path = std::getenv("PATH");
    const std::string folders = path != nullptr && *path != '\0' ? path : "/usr/bin:/bin";
    for (std::size_t at = 0; at <= folders.size();) {
        const std::size_t end = std::min(folders.find(':', at), folders.size());
        const std::string file = folders.substr(at, end - at) + "/" + name;
        struct stat st{};
        // Absolute only: an empty or relative entry would run what a project's folder holds.
        if (folders[at] == '/' && ::stat(file.c_str(), &st) == 0 && S_ISREG(st.st_mode) &&
            ::access(file.c_str(), X_OK) == 0) {
            return file;
        }
        at = end + 1;
    }
    return {};
}

/// xdg-open, else the browsers JUCE looks for.
std::string opener() {
    for (const char* name : {"xdg-open", "x-www-browser", "firefox", "google-chrome",
                             "chromium-browser", "chromium", "opera", "konqueror"}) {
        if (auto file = programInPath(name); !file.empty()) {
            return file;
        }
    }
    return {};
}

/// Gives this process, about to become the opener, an empty input, output and error, and none
/// of the host's other files: a browser that outlives the host would keep its audio device or
/// project open, and a pipe it holds would never end for whoever reads it. Only calls that
/// are safe after a vfork.
void dropFiles(unsigned limit) {
    const int none = ::open("/dev/null", O_RDWR);
    for (int fd = 0; fd < 3 && none >= 0; ++fd) {
        ::dup2(none, fd);
    }
#if defined(SYS_close_range)
    if (::syscall(SYS_close_range, 3U, ~0U, 0U) == 0) {
        return;
    }
#endif
    for (unsigned fd = 3; fd < limit; ++fd) {
        ::close(static_cast<int>(fd));
    }
}

/// Undoes an ignored SIGCHLD or SIGPIPE, which the opener's own shell script would inherit.
void defaultSignals() {
    struct sigaction standard{};
    standard.sa_handler = SIG_DFL;
    ::sigaction(SIGCHLD, &standard, nullptr);
    ::sigaction(SIGPIPE, &standard, nullptr);
}

/// Blocks every signal on this thread while it lives. The children below share this process's
/// memory until they are programs of their own: a handler of the host's must not run in one.
class NoSignals {
  public:
    NoSignals() noexcept {
        sigset_t all;
        ::sigfillset(&all);
        blocked_ = ::pthread_sigmask(SIG_SETMASK, &all, &before_) == 0;
    }
    ~NoSignals() {
        if (blocked_) {
            ::pthread_sigmask(SIG_SETMASK, &before_, nullptr);
        }
    }
    NoSignals(const NoSignals&) = delete;
    NoSignals& operator=(const NoSignals&) = delete;

  private:
    sigset_t before_{};
    bool blocked_ = false;
};

/// The opener, from the child that is to become it. Never returns.
[[noreturn]] void becomeOpener(char* const argv[], unsigned limit) {
    dropFiles(limit);
    sigset_t none;
    ::sigemptyset(&none);
    ::sigprocmask(SIG_SETMASK, &none, nullptr); // last: the opener takes signals as usual
    ::execv(argv[0], argv);
    ::_exit(127);
}

/// Starts argv as a child's child and ends: the system adopts the opener and collects it. Never
/// returns.
[[noreturn]] void startOpener(char* const argv[], unsigned limit) {
    ::setsid(); // not the host's group: closing its terminal doesn't end the browser
    defaultSignals();
    const pid_t started = ::vfork();
    if (started == 0) {
        becomeOpener(argv, limit);
    }
    ::_exit(started > 0 ? 0 : 1);
}

} // namespace

bool openWithDesktop(const std::string& target) {
    if (target.empty() || target.front() == '-') {
        return false;
    }
    // Everything that allocates comes before the vfork: another thread may hold the allocator's
    // lock.
    std::string program = opener();
    if (program.empty()) {
        return false;
    }
    std::string argument = target;
    char* const argv[] = {program.data(), argument.data(), nullptr};
    struct rlimit files{};
    const unsigned limit = ::getrlimit(RLIMIT_NOFILE, &files) == 0
                               ? static_cast<unsigned>(std::min<rlim_t>(files.rlim_cur, 65'536))
                               : 1'024U;
    const NoSignals quiet;
    // vfork, never fork: that copies the page tables of the whole host, a tenth of a second and
    // more for one with gigabytes of samples, on the thread that draws. These children only make
    // system calls, on what was made above, until they are other programs.
    const pid_t child = ::vfork();
    if (child == 0) {
        startOpener(argv, limit);
    }
    if (child < 0) {
        return false;
    }
    int status = 0;
    pid_t ended = 0;
    do {
        ended = ::waitpid(child, &status, 0);
    } while (ended < 0 && errno == EINTR);
    // No status (ECHILD): the host collects every child itself, or ignores SIGCHLD.
    return ended != child || (WIFEXITED(status) && WEXITSTATUS(status) == 0);
}

} // namespace afterglow::platform
