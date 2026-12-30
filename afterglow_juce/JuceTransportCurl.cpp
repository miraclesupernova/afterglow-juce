// JuceTransport on Linux and BSD: libcurl itself, which JUCE's WebInputStream uses there too.
// JUCE's waits in select() for as long as a connection takes, and nothing wakes it: a plugin
// closed on a network that drops packets held its host for the whole connection timeout. Its one
// timeout also limits how long an answer may take to start, so shortening it would refuse a slow
// answer. curl_easy_perform() asks progress() at least once a second, whatever it waits for.
//
// What libcurl can't do is end a name lookup. From 7.87 it can leave one to end by itself
// (CURLOPT_QUICK_EXIT); an older one waits for it, 10 seconds and more where no name server
// answers, whatever the deadline or a cancel say. With such a libcurl each request runs on a
// thread of its own, which send() and fetch() leave behind when it comes to that. Such a thread
// touches only what it owns (Job), and the plugin's binary stays loaded for it.
// Included by JuceTransport.cpp.

#include <cerrno>
#include <csignal>
#include <curl/curl.h>
#include <dlfcn.h>
#include <link.h>
#include <optional>

namespace afterglow::juce_adapter {

namespace {

/// CURLOPT_QUICK_EXIT by its number: a plugin built where the headers are older than 7.87 may
/// run with a newer libcurl, which has it. An older one refuses it.
constexpr auto kQuickExit = static_cast<CURLoption>(CURLOPTTYPE_LONG + 322);

/// Whether the binary that holds address is the program itself, which is never unloaded.
bool inProgram(const void* address) {
    struct Look {
        std::uintptr_t at;
        bool found;
    } look{reinterpret_cast<std::uintptr_t>(address), false};
    dl_iterate_phdr(
        [](dl_phdr_info* info, std::size_t, void* data) {
            auto& l = *static_cast<Look*>(data);
            for (int i = 0; i < info->dlpi_phnum; ++i) {
                const auto& part = info->dlpi_phdr[i];
                const auto from = static_cast<std::uintptr_t>(info->dlpi_addr) + part.p_vaddr;
                l.found = l.found ||
                          (part.p_type == PT_LOAD && l.at >= from && l.at - from < part.p_memsz);
            }
            return 1; // the program is the first one told of: no further
        },
        &look);
    return look.found;
}

/// Keeps the binary that holds address in memory until the process ends, whatever the host
/// unloads. Returns whether it is kept.
bool stays(const void* address) {
    Dl_info binary{};
    return inProgram(address) ||
           (dladdr(address, &binary) != 0 &&
            dlopen(binary.dli_fname, RTLD_LAZY | RTLD_NOLOAD | RTLD_NODELETE) != nullptr);
}

/// This plugin's own binary, and with it the libcurl it is linked to. Asked for only when a
/// request is left behind.
bool pluginStays() {
    static const char here = 0;
    static const bool kept = stays(&here);
    return kept;
}

/// Whether libcurl leaves a name lookup behind when a request ends. The lookup's thread runs
/// libcurl's code, and the host may unload the plugin, and with it libcurl, before it ends: so
/// only where libcurl stays in memory. Not when libcurl is part of this binary, which would
/// have to stay itself. Asked before every request, so it is also where libcurl is set up: once,
/// though two workers' first requests can come together.
bool leavesLookups() {
    static const bool leaves = [] {
        curl_global_init(CURL_GLOBAL_DEFAULT);
        Dl_info curl{}, own{};
        static const char here = 0;
        const auto* const init = reinterpret_cast<const void*>(&curl_easy_init);
        if (dladdr(init, &curl) == 0 || dladdr(&here, &own) == 0 ||
            curl.dli_fbase == own.dli_fbase) {
            return false;
        }
        const std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> probe(curl_easy_init(),
                                                                        &curl_easy_cleanup);
        return probe != nullptr && curl_easy_setopt(probe.get(), kQuickExit, 1L) == CURLE_OK &&
               stays(init);
    }();
    return leaves;
}

/// Keeps SIGPIPE from this thread while libcurl runs on it. The TLS library may write to a
/// connection the other side has closed, and the signal that raises ends the process, the host,
/// unless something handles it; CURLOPT_NOSIGNAL, which a host's threads need, tells libcurl to
/// leave that to us. The process's own handling is not touched.
class NoSigpipe {
  public:
    NoSigpipe() noexcept {
        sigemptyset(&pipe_);
        sigaddset(&pipe_, SIGPIPE);
        waiting_ = pending();
        blocked_ = pthread_sigmask(SIG_BLOCK, &pipe_, &before_) == 0;
    }
    ~NoSigpipe() {
        if (!blocked_) {
            return;
        }
        // One raised here is taken back before the mask is; one that waited already is not ours.
        if (!waiting_ && pending()) {
            const timespec now{};
            while (sigtimedwait(&pipe_, nullptr, &now) < 0 && errno == EINTR) {
            }
        }
        pthread_sigmask(SIG_SETMASK, &before_, nullptr);
    }
    NoSigpipe(const NoSigpipe&) = delete;
    NoSigpipe& operator=(const NoSigpipe&) = delete;

  private:
    static bool pending() noexcept {
        sigset_t s;
        sigemptyset(&s);
        return sigpending(&s) == 0 && sigismember(&s, SIGPIPE) == 1;
    }
    sigset_t pipe_{}, before_{};
    bool waiting_ = false; ///< One was pending before.
    bool blocked_ = false;
};

} // namespace

class JuceTransport::Connection {
  public:
    HttpResponse send(const juce::String& url, const HttpRequest& request, int timeoutMs,
                      int deadlineMs);
    int fetch(const juce::String& url, const Sink& sink, int timeoutMs, int idleMs);
    /// Ends the request in flight, within about a second, and refuses every later one until
    /// reset(). Any thread.
    void cancel() {
        const std::lock_guard<std::mutex> lock(m_);
        cancelled_ = true;
        if (job_ != nullptr) {
            job_->cancelled.store(true, std::memory_order_release);
        }
    }
    void reset() {
        const std::lock_guard<std::mutex> lock(m_);
        cancelled_ = false;
    }

  private:
    using Clock = std::chrono::steady_clock;
    using Easy = std::unique_ptr<CURL, decltype(&curl_easy_cleanup)>;
    using Headers = std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)>;

    /// One request, and all that its thread touches: a request left behind outlives the
    /// Connection, the caller and the caller's sink.
    struct Job {
        std::string url;
        int timeoutMs = 0;
        int deadlineMs = 0; ///< send()'s; 0: no limit but idleMs.
        int idleMs = 0;     ///< fetch()'s; stops a request that gets nothing for this long.
        HttpRequest request;
        std::atomic<bool> cancelled{false};

        std::mutex m;
        std::condition_variable cv;
        const Sink* sink =
            nullptr;       ///< fetch()'s, the caller's; guarded by m, never used once left.
        bool left = false; ///< Guarded by m: nobody waits for this one any more.
        bool done = false; ///< Guarded by m.

        // The thread's own until done.
        HttpResponse response;
        CURL* curl = nullptr;
        Clock::time_point heard = Clock::now();
        long refused = 0; ///< Another answer than 200 to a fetch: its body is not read.
    };

    /// How long after a cancel or a deadline a request has to end by itself, before it is left.
    static constexpr std::chrono::milliseconds kLeaveAfter{1'300};

    static std::size_t received(char* data, std::size_t size, std::size_t count, void* job);
    static int progress(void* job, curl_off_t, curl_off_t, curl_off_t, curl_off_t);
    /// Runs job to its end on this thread: its response, status 0 if it failed.
    static void perform(Job& job) noexcept;
    static void performUnguarded(Job& job);
    /// A handle with what both kinds of request set; none when curl can't make one.
    static Easy prepare(Job& job);
    /// Sets what only send()'s requests have. False when out of memory.
    static bool addRequest(CURL* c, const Job& job, Headers& headers);
    /// Runs job and waits for it. False when it was left behind, or cancelled.
    bool run(const std::shared_ptr<Job>& job);
    static bool runOnThread(const std::shared_ptr<Job>& job);

    std::mutex m_;
    bool cancelled_ = false;   // guarded by m_
    std::shared_ptr<Job> job_; // guarded by m_: the request in flight
};

std::size_t JuceTransport::Connection::received(char* data, std::size_t size, std::size_t count,
                                                void* job) {
    auto& j = *static_cast<Job*>(job);
    const std::size_t n = size * count;
    j.heard = Clock::now();
    try {
        const std::lock_guard<std::mutex> lock(j.m);
        if (j.left) {
            return 0;
        }
        if (j.sink == nullptr) {
            j.response.body.append(data, n);
            return j.response.body.size() <= std::size_t{kMaxBodyBytes} ? n : 0;
        }
        long status = 0;
        curl_easy_getinfo(j.curl, CURLINFO_RESPONSE_CODE, &status);
        j.refused = status == 200 ? 0 : status;
        const auto* const bytes = reinterpret_cast<const std::uint8_t*>(data);
        return j.refused == 0 && (*j.sink)(bytes, n) ? n : 0; // else the request fails
    } catch (...) {                                           // never through curl's C code
        return 0;
    }
}

int JuceTransport::Connection::progress(void* job, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
    const auto& j = *static_cast<const Job*>(job);
    const bool stalled =
        j.idleMs > 0 && Clock::now() - j.heard > std::chrono::milliseconds(j.idleMs);
    return j.cancelled.load(std::memory_order_acquire) || stalled ? 1 : 0;
}

JuceTransport::Connection::Easy JuceTransport::Connection::prepare(Job& job) {
    const bool quickExit = leavesLookups();
    Easy curl(curl_easy_init(), &curl_easy_cleanup);
    if (curl == nullptr) {
        return curl;
    }
    CURL* c = curl.get();
    curl_easy_setopt(c, CURLOPT_URL, job.url.c_str());
    curl_easy_setopt(c, CURLOPT_USERAGENT, "curl/" LIBCURL_VERSION); // as JUCE's: some refuse none
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L); // no signal handlers in a host's process
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 0L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT_MS, static_cast<long>(job.timeoutMs));
    curl_easy_setopt(c, CURLOPT_TIMEOUT_MS, static_cast<long>(job.deadlineMs)); // 0: none
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, &Connection::received);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &job);
    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, &Connection::progress);
    curl_easy_setopt(c, CURLOPT_XFERINFODATA, &job);
    if (quickExit) {
        curl_easy_setopt(c, kQuickExit, 1L);
    }
    return curl;
}

bool JuceTransport::Connection::addRequest(CURL* c, const Job& job, Headers& headers) {
    const auto add = [&headers](const std::string& line) {
        if (auto* grown = curl_slist_append(headers.get(), line.c_str())) {
            (void)headers.release(); // the same list, or its new head
            headers.reset(grown);
            return true;
        }
        return false;
    };
    bool ready = add("Expect:"); // curl's own would wait for a "continue" first
    for (const auto& [key, value] : job.request.headers) {
        ready = ready && add(key + ": " + value);
    }
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, headers.get());
    curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE, static_cast<long>(job.request.body.size()));
    curl_easy_setopt(c, CURLOPT_POSTFIELDS, job.request.body.c_str());
    curl_easy_setopt(c, CURLOPT_CUSTOMREQUEST, job.request.method.c_str());
    return ready;
}

void JuceTransport::Connection::performUnguarded(Job& job) {
    const NoSigpipe quiet; // until the handle is gone: closing a connection writes to it too
    Headers headers(nullptr, &curl_slist_free_all);
    const Easy curl = prepare(job);
    job.curl = curl.get();
    // Out of memory for a header: never sent without its key.
    if (curl == nullptr || (job.idleMs == 0 && !addRequest(curl.get(), job, headers))) {
        return;
    }
    long status = 0;
    if (curl_easy_perform(curl.get()) == CURLE_OK &&
        curl_easy_getinfo(curl.get(), CURLINFO_RESPONSE_CODE, &status) == CURLE_OK) {
        job.response.status = static_cast<int>(status);
#if LIBCURL_VERSION_NUM >= 0x074200
        curl_off_t wait = 0; // whole seconds: libcurl turns a date into them
        if (curl_easy_getinfo(curl.get(), CURLINFO_RETRY_AFTER, &wait) == CURLE_OK && wait > 0) {
            job.response.retryAfter = std::to_string(wait);
        }
#endif
    }
    if (job.refused != 0) {
        job.response.status = static_cast<int>(job.refused);
    }
}

void JuceTransport::Connection::perform(Job& job) noexcept {
    try {
        performUnguarded(job);
    } catch (...) { // out of memory
        job.response.status = 0;
    }
}

bool JuceTransport::Connection::runOnThread(const std::shared_ptr<Job>& job) {
    std::thread thread([job] {
        perform(*job);
        const std::lock_guard<std::mutex> lock(job->m);
        job->done = true;
        job->cv.notify_all();
    });
    const auto began = Clock::now();
    std::optional<Clock::time_point> due; // when it should have ended
    std::unique_lock<std::mutex> lock(job->m);
    while (!job->cv.wait_for(lock, std::chrono::milliseconds(100), [&] { return job->done; })) {
        const auto now = Clock::now();
        const bool late =
            job->deadlineMs > 0 && now - began > std::chrono::milliseconds(job->deadlineMs);
        if (!due && (late || job->cancelled.load(std::memory_order_acquire))) {
            due = now;
        }
        if (due && now - *due > kLeaveAfter && pluginStays()) {
            job->left = true;
            job->sink = nullptr;
            job->cancelled.store(true, std::memory_order_release); // a late one ends too
            thread.detach();
            return false;
        }
    }
    lock.unlock();
    thread.join(); // done, and off this binary's code before the host may unload it
    return true;
}

bool JuceTransport::Connection::run(const std::shared_ptr<Job>& job) {
    {
        const std::lock_guard<std::mutex> lock(m_);
        if (cancelled_) {
            return false;
        }
        job_ = job;
    }
    struct Forget { // however it ends, a thread that can't start included
        Connection& c;
        ~Forget() {
            const std::lock_guard<std::mutex> lock(c.m_);
            c.job_ = nullptr;
        }
    } const forget{*this};
    if (leavesLookups()) {
        perform(*job);
    } else if (!runOnThread(job)) {
        return false;
    }
    return !job->cancelled.load(std::memory_order_acquire);
}

HttpResponse JuceTransport::Connection::send(const juce::String& url, const HttpRequest& request,
                                             int timeoutMs, int deadlineMs) {
    const auto job = std::make_shared<Job>();
    job->url = url.toStdString();
    job->request = request;
    job->timeoutMs = timeoutMs;
    job->deadlineMs = deadlineMs;
    return run(job) && job->response.status != 0 ? std::move(job->response) : HttpResponse{};
}

int JuceTransport::Connection::fetch(const juce::String& url, const Sink& sink, int timeoutMs,
                                     int idleMs) {
    const auto job = std::make_shared<Job>();
    job->url = url.toStdString();
    job->sink = &sink;
    job->timeoutMs = timeoutMs;
    job->idleMs = std::max(idleMs, 1);
    return run(job) ? job->response.status : 0;
}

} // namespace afterglow::juce_adapter
