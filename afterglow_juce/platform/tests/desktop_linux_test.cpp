// Opening a page on Linux: no shell reads the address, and the host keeps no trace of the
// program. Empty elsewhere.
#if !defined(_WIN32) && !defined(__APPLE__)
#include "afterglow/platform/desktop.hpp"
#include "temp_dir.hpp"

#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <fcntl.h>
#include <fstream>
#include <iterator>
#include <sys/stat.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

using afterglow::platform::openWithDesktop;

namespace {

/// A folder with an xdg-open of the test's own, first in $PATH while this lives. In bash: dash
/// unblocks every signal as it starts, and would hide what it was given.
class FakeDesktop {
  public:
    explicit FakeDesktop(const std::string& script) {
        const std::string file = dir_.path() + "/xdg-open";
        std::ofstream(file) << "#!/usr/bin/env bash\ncd '" << dir_.path() << "'\n"
                            << script << "\n";
        REQUIRE(::chmod(file.c_str(), 0700) == 0);
        ::setenv("PATH", (dir_.path() + ":" + before_).c_str(), 1);
    }
    ~FakeDesktop() { ::setenv("PATH", before_.c_str(), 1); }
    std::string at(const std::string& name) const { return dir_.path() + "/" + name; }
    /// What the script wrote to name, once it is there.
    std::string wrote(const std::string& name) const {
        for (int i = 0; i < 1'000 && ::access(at(name).c_str(), F_OK) != 0; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        std::ifstream in(at(name));
        return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    }

  private:
    TempDir dir_;
    std::string before_ = std::getenv("PATH") != nullptr ? std::getenv("PATH") : "/usr/bin:/bin";
};

} // namespace

TEST_CASE("desktop: the address is one argument, whatever it holds", "[desktop]") {
    const FakeDesktop desktop("printf '%s|%s' \"$#\" \"$1\" > got.new; mv got.new got");
    const std::string url = "https://p.example/$(touch " + desktop.at("ran") + ")`touch " +
                            desktop.at("ran") + "`\";touch " + desktop.at("ran") + ";\" 'x' \\";
    REQUIRE(openWithDesktop(url));
    CHECK(desktop.wrote("got") == "1|" + url);
    CHECK(::access(desktop.at("ran").c_str(), F_OK) != 0);
}

TEST_CASE("desktop: the program gets none of the host's files, signals or waiting", "[desktop]") {
    const FakeDesktop desktop("ls -l /proc/$$/fd > fds.new; grep -E '^Sig(Blk|Ign)' "
                              "/proc/self/status > signals; mv fds.new fds; sleep 2; : > ended");
    const std::string secret = desktop.at("host's own");
    const int low = ::open(secret.c_str(), O_CREAT | O_RDWR, 0600); // inheritable
    REQUIRE(low >= 0);
    const int high = ::fcntl(low, F_DUPFD, 500);
    REQUIRE(high >= 500);
    sigset_t all, before;
    ::sigfillset(&all);
    REQUIRE(::pthread_sigmask(SIG_SETMASK, &all, &before) == 0);
    void (*const pipeBefore)(int) = std::signal(SIGPIPE, SIG_IGN);
    const auto start = std::chrono::steady_clock::now();
    const bool opened = openWithDesktop("https://p.example/");
    const auto took = std::chrono::steady_clock::now() - start;
    std::signal(SIGPIPE, pipeBefore);
    ::pthread_sigmask(SIG_SETMASK, &before, nullptr);
    CHECK(opened);
    const std::string fds = desktop.wrote("fds");
    INFO(fds);
    CHECK(fds.find("/dev/null") != std::string::npos);
    CHECK(fds.find("host's own") == std::string::npos);
    const std::string signals = desktop.wrote("signals");
    INFO(signals);
    CHECK(signals.find("SigBlk:\t0000000000000000") != std::string::npos);
    const auto ignored = signals.find("SigIgn:\t");
    REQUIRE(ignored != std::string::npos);
    CHECK((std::stoull(signals.substr(ignored + 8, 16), nullptr, 16) >> (SIGPIPE - 1)) % 2 == 0);
    // Back while the program still ran, and it is not ours to collect.
    CHECK(took < std::chrono::seconds(2));
    CHECK(::waitpid(-1, nullptr, WNOHANG) == -1);
    CHECK(errno == ECHILD);
    desktop.wrote("ended"); // before its folder goes
    ::close(low);
    ::close(high);
}

TEST_CASE("desktop: a host that ignores SIGCHLD opens it too", "[desktop]") {
    const FakeDesktop desktop(": > got");
    void (*const before)(int) = std::signal(SIGCHLD, SIG_IGN);
    CHECK(openWithDesktop("https://p.example/"));
    std::signal(SIGCHLD, before);
    desktop.wrote("got");
    CHECK(::access(desktop.at("got").c_str(), F_OK) == 0);
}

TEST_CASE("desktop: no address, an option, or no program opens nothing", "[desktop]") {
    const FakeDesktop desktop(": > got");
    CHECK_FALSE(openWithDesktop(""));
    CHECK_FALSE(openWithDesktop("--version"));
    const std::string path = std::getenv("PATH");
    ::setenv("PATH", "/nowhere:.:", 1);
    CHECK_FALSE(openWithDesktop("https://p.example/"));
    ::setenv("PATH", path.c_str(), 1);
    CHECK(::access(desktop.at("got").c_str(), F_OK) != 0);
}
#endif
