// JuceTransport against a local HTTP server: what it sends, statuses, no redirects, the body
// cap, and cancel() from another thread.
#include "juce_harness.hpp"

#include <catch2/catch_test_macros.hpp>
#include <csignal>
#include <mutex>
#include <thread>
#if JUCE_MAC
#include <sys/socket.h>
#endif

using afterglow::HttpRequest;
using afterglow::juce_adapter::JuceTransport;

namespace {

juce::MemoryBlock fileBytes();

/// One connection at a time; answers by path. Keeps the last request's head and body.
class Server final : public juce::Thread {
  public:
    Server() : juce::Thread("test http") {
        REQUIRE(socket_.createListener(0, "127.0.0.1"));
        startThread();
    }
    ~Server() override {
        signalThreadShouldExit();
        socket_.close();
        stopThread(2'000);
    }
    juce::String base() const { return "http://127.0.0.1:" + juce::String(socket_.getBoundPort()); }
    juce::String lastHead() {
        const std::lock_guard<std::mutex> l(m_);
        return head_;
    }
    int served() const { return served_.load(); }
    /// The bytes the last /file answer got out, once it has ended; -1 until then.
    std::int64_t fileSent() const { return fileSent_.load(); }
    juce::String lastBody() {
        const std::lock_guard<std::mutex> l(m_);
        return body_;
    }

  private:
    void run() override {
        // This server writes on after a client hung up. SIGPIPE is kept from it alone: the client
        // must do without, as in a host that leaves the signal to end the process.
#if JUCE_LINUX || JUCE_BSD
        sigset_t pipe;
        sigemptyset(&pipe);
        sigaddset(&pipe, SIGPIPE);
        pthread_sigmask(SIG_BLOCK, &pipe, nullptr);
#endif
        while (!threadShouldExit()) {
            std::unique_ptr<juce::StreamingSocket> c(socket_.waitForNextConnection());
            if (c != nullptr) {
#if JUCE_MAC // where the signal goes to the process, not to the thread that wrote
                const int on = 1;
                ::setsockopt(c->getRawSocketHandle(), SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
#endif
                serve(*c);
            }
        }
    }
    void serve(juce::StreamingSocket& c) {
        juce::String in;
        char buf[4096];
        while (!in.contains("\r\n\r\n")) {
            if (c.waitUntilReady(true, 2'000) != 1) {
                return;
            }
            const int n = c.read(buf, sizeof buf, false);
            if (n <= 0) {
                return;
            }
            in += juce::String::fromUTF8(buf, n);
        }
        const auto head = in.upToFirstOccurrenceOf("\r\n\r\n", false, false);
        juce::String body = in.fromFirstOccurrenceOf("\r\n\r\n", false, false);
        const int length = head.fromFirstOccurrenceOf("Content-Length: ", false, true)
                               .upToFirstOccurrenceOf("\r\n", false, false)
                               .getIntValue();
        while (body.getNumBytesAsUTF8() < static_cast<size_t>(length)) {
            if (c.waitUntilReady(true, 2'000) != 1) {
                break;
            }
            const int n = c.read(buf, sizeof buf, false);
            if (n <= 0) {
                break;
            }
            body += juce::String::fromUTF8(buf, n);
        }
        {
            const std::lock_guard<std::mutex> l(m_);
            head_ = head;
            body_ = body;
        }
        ++served_;
        const auto path =
            head.fromFirstOccurrenceOf(" ", false, false).upToFirstOccurrenceOf(" ", false, false);
        juce::String status = "200 OK", extra, out = "{\"ok\":true}";
        if (path == "/denied") {
            status = "401 Unauthorized";
            out = R"({"error":{"code":"DEVICE_CREDENTIAL_INVALID"}})";
        } else if (path == "/redirect") {
            status = "302 Found";
            extra = "Location: " + base() + "/ok\r\n";
            out = "";
        } else if (path == "/busy") {
            status = "503 Service Unavailable";
            extra = "retry-after: 120\r\n"; // a header's name in any case
        } else if (path == "/big") {
            out = juce::String::repeatedString("x", JuceTransport::kMaxBodyBytes + 1);
        } else if (path == "/cut") {
            // The connection lost mid-body: half the length the head promises, then closed.
            // JUCE on macOS reads this without an error, on every version tested.
            const juce::String cut = "HTTP/1.1 200 OK\r\nContent-Length: 20000\r\n"
                                     "Connection: close\r\n\r\n" +
                                     juce::String::repeatedString("x", 10'000);
            c.write(cut.toRawUTF8(), static_cast<int>(cut.getNumBytesAsUTF8()));
            return;
        } else if (path == "/gzip") {
            // An encoded answer, as a CDN in front of the API would send: its Content-Length
            // counts the compressed bytes, and NSURLSession decodes them on the way. The length
            // check must not drop it.
            juce::MemoryOutputStream packed;
            {
                juce::GZIPCompressorOutputStream gz(
                    packed, 9, juce::GZIPCompressorOutputStream::windowBitsGZIP);
                const juce::String json =
                    "{\"ok\":true,\"pad\":\"" + juce::String::repeatedString("x", 2'000) + "\"}";
                gz.write(json.toRawUTF8(), json.getNumBytesAsUTF8());
            }
            const juce::String start = "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n"
                                       "Content-Encoding: gzip\r\nContent-Length: " +
                                       juce::String(packed.getDataSize()) +
                                       "\r\nConnection: close\r\n\r\n";
            c.write(start.toRawUTF8(), static_cast<int>(start.getNumBytesAsUTF8()));
            c.write(packed.getData(), static_cast<int>(packed.getDataSize()));
            return;
        } else if (path == "/file" || path == "/stall") {
            // An installer: binary, larger than any API answer. /stall sends a little, then
            // nothing, holding the connection open.
            const juce::MemoryBlock bytes = fileBytes();
            const juce::String start =
                "HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\n"
                "Content-Length: " +
                juce::String(bytes.getSize()) + "\r\nConnection: close\r\n\r\n";
            c.write(start.toRawUTF8(), static_cast<int>(start.getNumBytesAsUTF8()));
            if (path == "/file") {
                fileSent_ = sendInPieces(c, bytes);
                return;
            }
            c.write(bytes.getData(), 1'000);
            for (int i = 0; i < 50 && !threadShouldExit(); ++i) {
                juce::Thread::sleep(100);
            }
            return;
        } else if (path == "/pause") {
            // Half a body, a pause longer than a request's timeout, then the rest.
            const juce::String start = "HTTP/1.1 200 OK\r\nContent-Length: 2000\r\n"
                                       "Connection: close\r\n\r\n" +
                                       juce::String::repeatedString("p", 1'000);
            c.write(start.toRawUTF8(), static_cast<int>(start.getNumBytesAsUTF8()));
            for (int i = 0; i < 12 && !threadShouldExit(); ++i) {
                juce::Thread::sleep(100);
            }
            const juce::String rest = juce::String::repeatedString("p", 1'000);
            c.write(rest.toRawUTF8(), static_cast<int>(rest.getNumBytesAsUTF8()));
            return;
        } else if (path == "/slow") {
            // Wakes when the server stops: its destructor gives the thread 2 seconds, and a
            // thread killed mid-sleep aborts the process on Linux.
            for (int i = 0; i < 50 && !threadShouldExit(); ++i) {
                juce::Thread::sleep(100);
            }
        } else if (path == "/trickle") {
            // A byte at a time, each within any per-wait timeout, for as long as it likes.
            const juce::String start = "HTTP/1.1 200 OK\r\nContent-Length: 100000\r\n\r\n";
            c.write(start.toRawUTF8(), static_cast<int>(start.getNumBytesAsUTF8()));
            for (int i = 0; i < 100 && !threadShouldExit(); ++i) {
                juce::Thread::sleep(100);
                if (c.write("x", 1) != 1) {
                    return;
                }
            }
            return;
        }
        const auto reply = "HTTP/1.1 " + status + "\r\nContent-Type: application/json\r\n" + extra +
                           "Content-Length: " + juce::String(out.getNumBytesAsUTF8()) +
                           "\r\nConnection: close\r\n\r\n" + out;
        c.write(reply.toRawUTF8(), static_cast<int>(reply.getNumBytesAsUTF8()));
    }

    /// Sends bytes in pieces, each its own write after a pause, so the client reads several
    /// rather than one and a client that stops reading is seen to hang up before the end, as
    /// a CDN would see it. Returns the bytes the client took.
    std::int64_t sendInPieces(juce::StreamingSocket& c, const juce::MemoryBlock& bytes) {
        const auto* at = static_cast<const char*>(bytes.getData());
        std::size_t sent = 0;
        while (sent < bytes.getSize() && !threadShouldExit()) {
            juce::Thread::sleep(20);
            // A socket write may take only part: wait until it can take more.
            if (c.waitUntilReady(false, 2'000) != 1) {
                break;
            }
            const int n = c.write(
                at + sent, static_cast<int>(std::min<std::size_t>(16'384, bytes.getSize() - sent)));
            if (n <= 0) {
                break; // the client hung up
            }
            sent += static_cast<std::size_t>(n);
        }
        return static_cast<std::int64_t>(sent);
    }

    juce::StreamingSocket socket_;
    std::mutex m_;
    juce::String head_, body_;
    std::atomic<int> served_{0};
    std::atomic<std::int64_t> fileSent_{-1};
};

/// What /file serves: 200,000 bytes that are not text.
juce::MemoryBlock fileBytes() {
    juce::MemoryBlock b(200'000);
    for (std::size_t i = 0; i < b.getSize(); ++i) {
        b[i] = static_cast<char>(i % 251);
    }
    return b;
}

HttpRequest post(const std::string& path) {
    HttpRequest r;
    r.method = "POST";
    r.path = path;
    r.body = R"({"product_id":"prd_1"})";
    r.headers = {{"Authorization", "Bearer agpk_test_x"}, {"Content-Type", "application/json"}};
    return r;
}

} // namespace

TEST_CASE("transport: the request as sent, and its answer", "[transport]") {
    Server s;
    JuceTransport t(s.base());
    const auto r = t.send(post("/ok"));
    CHECK(r.status == 200);
    CHECK(r.body == "{\"ok\":true}");
    CHECK(s.lastHead().startsWith("POST /ok HTTP/1.1"));
    CHECK(s.lastHead().contains("Authorization: Bearer agpk_test_x"));
    CHECK(s.lastBody() == R"({"product_id":"prd_1"})");
}

TEST_CASE("transport: an answer's Retry-After comes with it", "[transport]") {
    Server s;
    JuceTransport t(s.base());
    HttpRequest r;
    r.method = "POST";
    r.body = "{}";
    for (const char* path : {"/busy", "/ok", "/busy"}) { // and not with the next answer
        r.path = path;
        INFO(path);
        CHECK(t.send(r).retryAfter == (r.path == "/busy" ? "120" : ""));
    }
}

TEST_CASE("transport: an error status comes back with its body", "[transport]") {
    Server s;
    JuceTransport t(s.base());
    const auto r = t.send(post("/denied"));
    CHECK(r.status == 401);
    CHECK(r.body.find("DEVICE_CREDENTIAL_INVALID") != std::string::npos);
}

TEST_CASE("transport: a redirect is not followed", "[transport]") {
    Server s;
    JuceTransport t(s.base());
    CHECK(t.send(post("/redirect")).status == 302);
    CHECK(s.lastHead().startsWith("POST /redirect"));
    CHECK(s.served() == 1); // nothing went on to the Location
}

TEST_CASE("transport: a body larger than any the API sends is dropped", "[transport]") {
    Server s;
    JuceTransport t(s.base());
    const auto r = t.send(post("/big"));
    CHECK(r.status == 0);
    CHECK(r.body.empty());
}

TEST_CASE("transport: a body cut short of its length is not an answer", "[transport]") {
    Server s;
    JuceTransport t(s.base());
    const auto r = t.send(post("/cut"));
    CHECK(r.status == 0);
    CHECK(r.body.empty());
}

TEST_CASE("transport: an encoded answer is read whole, whatever its Content-Length counts",
          "[transport]") {
    Server s;
    JuceTransport t(s.base());
    const auto r = t.send(post("/gzip"));
    CHECK(r.status == 200);
    CHECK_FALSE(r.body.empty());
}

TEST_CASE("transport: cancel ends the request in flight and refuses the next", "[transport]") {
    Server s;
    JuceTransport t(s.base());
    std::atomic<int> status{-1};
    std::thread sender([&] { status = t.send(post("/slow")).status; });
    juce::Thread::sleep(300);
    const auto t0 = juce::Time::getMillisecondCounter();
    t.cancel();
    sender.join();
    CHECK(juce::Time::getMillisecondCounter() - t0 < 2'000);
    CHECK(status == 0);
    const int before = s.served();
    CHECK(t.send(post("/ok")).status == 0);
    juce::Thread::sleep(200);
    CHECK(s.served() == before); // not even sent: shutdown must not take a seat
    t.reset();
    CHECK(t.send(post("/ok")).status == 200);
}

TEST_CASE("transport: destroying it waits for the system, and returns", "[transport]") {
    // A host unloads the plugin right after its last request: the destructor must return
    // promptly, whether that request ended or was cancelled mid-answer.
    Server s;
    const auto t0 = juce::Time::getMillisecondCounter();
    for (int i = 0; i < 20; ++i) {
        JuceTransport t(s.base());
        CHECK(t.send(post("/ok")).status == 200);
    }
    {
        JuceTransport t(s.base());
        std::thread sender([&] { t.send(post("/slow")); });
        juce::Thread::sleep(200);
        t.cancel();
        sender.join();
    }
    CHECK(juce::Time::getMillisecondCounter() - t0 < 5'000);
}

TEST_CASE("transport: a trickled answer is cut at the deadline", "[transport]") {
    Server s;
    JuceTransport t(s.base());
    t.setDeadlineMs(800);
    const auto t0 = juce::Time::getMillisecondCounter();
    const auto r = t.send(post("/trickle"));
    CHECK(juce::Time::getMillisecondCounter() - t0 < 3'000); // the trickle lasts ten seconds
    CHECK(r.status == 0);                                    // Unreachable, as no answer
    CHECK(t.send(post("/ok")).status == 200);                // and the next one goes through
}

TEST_CASE("transport: nothing listening is status 0", "[transport]") {
    JuceTransport t("http://127.0.0.1:9");
    t.setTimeoutMs(1'000);
    CHECK(t.send(post("/ok")).status == 0);
}

TEST_CASE("transport: fetch reads a whole file, sending nothing of ours", "[transport]") {
    Server s;
    JuceTransport t("https://api.example");
    juce::MemoryOutputStream got;
    int pieces = 0;
    const int status = t.fetch(
        s.base() + "/file",
        [&](const std::uint8_t* d, std::size_t n) {
            got.write(d, n);
            ++pieces;
            return true;
        },
        2'000);
    CHECK(status == 200);
    CHECK(got.getMemoryBlock() == fileBytes()); // past the API's body cap, byte for byte
    CHECK(pieces > 1);                          // in pieces, as the refusal below needs
    CHECK(s.lastHead().startsWith("GET /file HTTP/1.1"));
    CHECK_FALSE(s.lastHead().containsIgnoreCase("Authorization"));
    CHECK_FALSE(s.lastHead().containsIgnoreCase("Afterglow-"));
}

TEST_CASE("transport: fetch stops when the sink refuses, or the file is cut short", "[transport]") {
    Server s;
    JuceTransport t(s.base());
    int pieces = 0;
    CHECK(t.fetch(
              s.base() + "/file",
              [&](const std::uint8_t*, std::size_t) {
                  ++pieces;
                  return false;
              },
              2'000) == 0);
    CHECK(pieces == 1); // asked no further
    // And hung up: a refused download is not read to its end, unseen. The file comes in pieces
    // a pause apart, so the server sees it.
    for (int i = 0; i < 300 && s.fileSent() < 0; ++i) {
        juce::Thread::sleep(10);
    }
    CHECK(s.fileSent() >= 0);
    CHECK(s.fileSent() < static_cast<std::int64_t>(fileBytes().getSize()));
    CHECK(t.fetch(
              s.base() + "/cut", [](const std::uint8_t*, std::size_t) { return true; }, 2'000) ==
          0);
}

TEST_CASE("transport: fetch answers another status without reading its body, and follows no "
          "redirect",
          "[transport]") {
    Server s;
    JuceTransport t(s.base());
    bool read = false;
    const auto sink = [&](const std::uint8_t*, std::size_t) {
        read = true;
        return true;
    };
    CHECK(t.fetch(s.base() + "/denied", sink, 2'000) == 401);
    CHECK(t.fetch(s.base() + "/redirect", sink, 2'000) == 302);
    CHECK_FALSE(read);
    CHECK(s.served() == 2);
}

TEST_CASE("transport: a fetch that stalls is cut; cancel ends one in flight", "[transport]") {
    Server s;
    JuceTransport t(s.base());
    const auto any = [](const std::uint8_t*, std::size_t) { return true; };
    auto t0 = juce::Time::getMillisecondCounter();
    CHECK(t.fetch(s.base() + "/stall", any, 800) == 0);
    CHECK(juce::Time::getMillisecondCounter() - t0 < 3'000); // the stall lasts five seconds
    std::atomic<int> status{-1};
    std::thread fetcher([&] { status = t.fetch(s.base() + "/stall", any, 60'000); });
    juce::Thread::sleep(300);
    t0 = juce::Time::getMillisecondCounter();
    t.cancel();
    fetcher.join();
    CHECK(juce::Time::getMillisecondCounter() - t0 < 2'000);
    CHECK(status == 0);
    CHECK(t.fetch(s.base() + "/file", any, 2'000) == 0); // refused until reset()
}

TEST_CASE("transport: a fetch waits out a pause shorter than its idle limit, whatever the "
          "request timeout",
          "[transport]") {
    Server s;
    JuceTransport t(s.base());
    t.setTimeoutMs(400); // shorter than the pause: an installer's fetch goes by idleMs alone
    std::size_t got = 0;
    CHECK(t.fetch(
              s.base() + "/pause",
              [&](const std::uint8_t*, std::size_t n) {
                  got += n;
                  return true;
              },
              3'000) == 200);
    CHECK(got == 2'000);
}
