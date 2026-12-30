// JuceTransport on Linux, against what a host's process and network do to libcurl: name servers
// that don't answer, and SIGPIPE. Empty elsewhere.
#include "juce_harness.hpp"

#include <catch2/catch_test_macros.hpp>

#if JUCE_LINUX || JUCE_BSD
#include <cerrno>
#include <csignal>
#include <dlfcn.h>
#include <netdb.h>
#include <thread>
#include <unistd.h>

using afterglow::HttpRequest;
using afterglow::juce_adapter::JuceTransport;

namespace {
constexpr int kLookupMs = 6'000;
std::atomic<int> lookupsBegun{0}, lookupsEnded{0};
} // namespace

/// libcurl's lookups come here: one of a host in ".hangs" takes kLookupMs and fails, as with
/// name servers that don't answer.
extern "C" int getaddrinfo(const char* node, const char* service, const addrinfo* hints,
                           addrinfo** result) {
    if (node != nullptr && juce::String(node).endsWith(".hangs")) {
        ++lookupsBegun;
        std::this_thread::sleep_for(std::chrono::milliseconds(kLookupMs));
        ++lookupsEnded;
        return EAI_AGAIN;
    }
    using Real = int (*)(const char*, const char*, const addrinfo*, addrinfo**);
    static const auto real = reinterpret_cast<Real>(dlsym(RTLD_NEXT, "getaddrinfo"));
    return real(node, service, hints, result);
}

namespace {

HttpRequest request() {
    HttpRequest r;
    r.method = "POST";
    r.path = "/ok";
    r.body = "{}";
    return r;
}

/// Waits until every lookup has ended, and what it left behind with it.
void lookupsEnd() {
    for (int i = 0; i < 1'500 && lookupsEnded < lookupsBegun; ++i) {
        juce::Thread::sleep(10);
    }
    CHECK(lookupsEnded == lookupsBegun);
    juce::Thread::sleep(300);
}

sigset_t onlySigpipe() {
    sigset_t s;
    sigemptyset(&s);
    sigaddset(&s, SIGPIPE);
    return s;
}

bool sigpipePending() {
    sigset_t s;
    sigemptyset(&s);
    return sigpending(&s) == 0 && sigismember(&s, SIGPIPE) == 1;
}

/// Answers one GET with a small whole body.
class OneAnswer final : public juce::Thread {
  public:
    OneAnswer() : juce::Thread("one answer") {
        REQUIRE(socket_.createListener(0, "127.0.0.1"));
        startThread();
    }
    ~OneAnswer() override {
        signalThreadShouldExit();
        socket_.close();
        stopThread(4'000);
    }
    juce::String url() const {
        return "http://127.0.0.1:" + juce::String(socket_.getBoundPort()) + "/";
    }

  private:
    void run() override {
        const std::unique_ptr<juce::StreamingSocket> c(socket_.waitForNextConnection());
        char in[4096];
        if (c != nullptr && c->waitUntilReady(true, 2'000) == 1 && c->read(in, 4096, false) > 0) {
            const juce::String out = "HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nok";
            c->write(out.toRawUTF8(), out.length());
        }
    }
    juce::StreamingSocket socket_;
};

} // namespace

TEST_CASE("transport: a cancel doesn't wait for a name server", "[transport][linux]") {
    const int begun = lookupsBegun;
    std::uint32_t took = 0;
    {
        // All of it gone before the lookup ends: the transport, the request and the sink.
        auto t = std::make_unique<JuceTransport>("https://api.hangs");
        std::atomic<int> status{-1};
        std::thread sender([&] { status = t->send(request()).status; });
        while (lookupsBegun == begun) {
            juce::Thread::sleep(5);
        }
        const auto t0 = juce::Time::getMillisecondCounter();
        t->cancel();
        sender.join();
        t.reset();
        took = juce::Time::getMillisecondCounter() - t0;
        CHECK(status == 0);
    }
    CHECK(took < 3'500); // well before the lookup ends
    CHECK(lookupsEnded < lookupsBegun);
    lookupsEnd();
}

TEST_CASE("transport: neither a deadline nor a fetch's cancel waits for a name server",
          "[transport][linux]") {
    JuceTransport t("https://api.hangs");
    t.setDeadlineMs(500);
    const auto t0 = juce::Time::getMillisecondCounter();
    CHECK(t.send(request()).status == 0);
    CHECK(juce::Time::getMillisecondCounter() - t0 < 4'000);

    const int begun = lookupsBegun;
    std::atomic<int> status{-1};
    std::thread fetcher([&] {
        auto pieces = std::make_unique<int>(0);
        status = t.fetch(
            "https://files.hangs/a",
            [&](const std::uint8_t*, std::size_t) {
                ++*pieces;
                return true;
            },
            60'000);
    });
    while (lookupsBegun == begun) {
        juce::Thread::sleep(5);
    }
    const auto t1 = juce::Time::getMillisecondCounter();
    t.cancel();
    fetcher.join();
    CHECK(juce::Time::getMillisecondCounter() - t1 < 3'500);
    CHECK(status == 0);
    lookupsEnd();
}

// The sink runs where libcurl does: a write to a closed pipe there is what the TLS library does
// when the other side has hung up. With the host's SIGPIPE at its default, it ends the process.
TEST_CASE("transport: a SIGPIPE under libcurl doesn't end the host", "[transport][linux]") {
    struct sigaction before{};
    REQUIRE(sigaction(SIGPIPE, nullptr, &before) == 0);
    REQUIRE(before.sa_handler == SIG_DFL); // or this proves nothing
    int ends[2]{};
    REQUIRE(::pipe(ends) == 0);
    ::close(ends[0]);
    int refused = 0;
    const auto sink = [&](const std::uint8_t*, std::size_t) {
        refused += ::write(ends[1], "x", 1) == -1 && errno == EPIPE ? 1 : 0;
        return true;
    };
    JuceTransport t("https://api.example");
    {
        const OneAnswer server;
        CHECK(t.fetch(server.url(), sink, 5'000) == 200);
    }
    CHECK(refused == 1);
    CHECK_FALSE(sigpipePending());
    sigset_t mask;
    REQUIRE(pthread_sigmask(SIG_SETMASK, nullptr, &mask) == 0);
    CHECK(sigismember(&mask, SIGPIPE) == 0); // as it was

    // One the host blocked, and has waiting, is still there for it.
    const sigset_t pipe = onlySigpipe();
    REQUIRE(pthread_sigmask(SIG_BLOCK, &pipe, nullptr) == 0);
    pthread_kill(pthread_self(), SIGPIPE);
    REQUIRE(sigpipePending());
    {
        const OneAnswer server;
        CHECK(t.fetch(server.url(), sink, 5'000) == 200);
    }
    CHECK(sigpipePending());
    const timespec now{};
    sigtimedwait(&pipe, nullptr, &now);
    pthread_sigmask(SIG_UNBLOCK, &pipe, nullptr);
    ::close(ends[1]);
}
#endif
