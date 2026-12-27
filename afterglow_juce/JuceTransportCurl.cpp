// JuceTransport on Linux and BSD: libcurl itself, which JUCE's WebInputStream uses there too.
// JUCE's waits in select() for as long as a connection takes, and nothing wakes it: a plugin
// closed on a network that drops packets held its host for the whole connection timeout. Its one
// timeout also limits how long an answer may take to start, so shortening it would refuse a slow
// answer. curl_easy_perform() asks progress() at least once a second, whatever it waits for.
// Included by JuceTransport.cpp.

#include <curl/curl.h>
#include <dlfcn.h>

namespace afterglow::juce_adapter {

namespace {

/// Whether libcurl stays in memory whatever this plugin does, asked for once. A cancelled
/// request leaves its name lookup to end by itself, on a thread that runs libcurl's code: the
/// host may unload the plugin, and with it libcurl, before then. Not when libcurl is part of
/// this binary, which would have to stay itself.
bool curlStays() {
    static const bool stays = [] {
        Dl_info curl{}, own{};
        static const char here = 0;
        return dladdr(reinterpret_cast<const void*>(&curl_easy_init), &curl) != 0 &&
               dladdr(&here, &own) != 0 && curl.dli_fbase != own.dli_fbase &&
               dlopen(curl.dli_fname, RTLD_LAZY | RTLD_NOLOAD | RTLD_NODELETE) != nullptr;
    }();
    return stays;
}

} // namespace

class JuceTransport::Connection {
  public:
    HttpResponse send(const juce::String& url, const HttpRequest& request, int timeoutMs,
                      int deadlineMs);
    int fetch(const juce::String& url, const Sink& sink, int timeoutMs, int idleMs);
    /// Ends the request in flight, within about a second, and refuses every later one until
    /// reset(). Any thread.
    void cancel() { cancelled_.store(true, std::memory_order_release); }
    void reset() { cancelled_.store(false, std::memory_order_release); }

  private:
    using Clock = std::chrono::steady_clock;
    using Easy = std::unique_ptr<CURL, decltype(&curl_easy_cleanup)>;

    /// One request under way: what curl's callbacks need.
    struct Running {
        const std::atomic<bool>& cancelled;
        std::function<bool(const char*, std::size_t)> take; ///< False stops the request.
        int idleMs = 0; ///< Stops a request that gets nothing for this long; 0: no limit.
        Clock::time_point heard = Clock::now();
    };

    static std::size_t received(char* data, std::size_t size, std::size_t count, void* running);
    static int progress(void* running, curl_off_t, curl_off_t, curl_off_t, curl_off_t);
    /// A handle with what both kinds of request set; none when curl can't make one.
    static Easy prepare(const juce::String& url, int timeoutMs, Running& running);
    /// Runs it: the answer's status when all of it was received, else 0.
    static int perform(const Easy& curl);

    std::atomic<bool> cancelled_{false};
};

std::size_t JuceTransport::Connection::received(char* data, std::size_t size, std::size_t count,
                                                void* running) {
    auto& r = *static_cast<Running*>(running);
    r.heard = Clock::now();
    try {
        return r.take(data, size * count) ? size * count : 0; // anything else fails the request
    } catch (...) {                                           // never through curl's C code
        return 0;
    }
}

int JuceTransport::Connection::progress(void* running, curl_off_t, curl_off_t, curl_off_t,
                                        curl_off_t) {
    const auto& r = *static_cast<const Running*>(running);
    const bool stalled =
        r.idleMs > 0 && Clock::now() - r.heard > std::chrono::milliseconds(r.idleMs);
    return r.cancelled.load(std::memory_order_acquire) || stalled ? 1 : 0;
}

JuceTransport::Connection::Easy
JuceTransport::Connection::prepare(const juce::String& url, int timeoutMs, Running& running) {
    static std::once_flag once; // two workers' first requests can come together
    std::call_once(once, [] { curl_global_init(CURL_GLOBAL_DEFAULT); });
    Easy curl(curl_easy_init(), &curl_easy_cleanup);
    if (curl == nullptr) {
        return curl;
    }
    CURL* c = curl.get();
    curl_easy_setopt(c, CURLOPT_URL, url.toRawUTF8());
    curl_easy_setopt(c, CURLOPT_USERAGENT, "curl/" LIBCURL_VERSION); // as JUCE's: some refuse none
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L); // no signals in a host's process
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 0L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT_MS, static_cast<long>(timeoutMs));
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, &Connection::received);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &running);
    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, &Connection::progress);
    curl_easy_setopt(c, CURLOPT_XFERINFODATA, &running);
#if LIBCURL_VERSION_NUM >= 0x075700
    // Else a request cancelled while its name is looked up waits for the lookup: 10 seconds and
    // more where no name server answers, with the host closing. An older libcurl at run time
    // refuses the option, and waits.
    if (curlStays()) {
        curl_easy_setopt(c, CURLOPT_QUICK_EXIT, 1L);
    }
#endif
    return curl;
}

int JuceTransport::Connection::perform(const Easy& curl) {
    long status = 0;
    if (curl_easy_perform(curl.get()) != CURLE_OK ||
        curl_easy_getinfo(curl.get(), CURLINFO_RESPONSE_CODE, &status) != CURLE_OK) {
        return 0;
    }
    return static_cast<int>(status);
}

HttpResponse JuceTransport::Connection::send(const juce::String& url, const HttpRequest& request,
                                             int timeoutMs, int deadlineMs) {
    HttpResponse response;
    Running running{cancelled_, [&response](const char* data, std::size_t size) {
                        response.body.append(data, size);
                        return response.body.size() <= std::size_t{kMaxBodyBytes};
                    }};
    const Easy curl = prepare(url, timeoutMs, running);
    if (curl == nullptr || cancelled_.load(std::memory_order_acquire)) {
        return {};
    }
    std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> headers(nullptr,
                                                                        &curl_slist_free_all);
    const auto add = [&headers](const std::string& line) {
        if (auto* grown = curl_slist_append(headers.get(), line.c_str())) {
            (void)headers.release(); // the same list, or its new head
            headers.reset(grown);
            return true;
        }
        return false;
    };
    bool ready = add("Expect:"); // curl's own would wait for a "continue" first
    for (const auto& [key, value] : request.headers) {
        ready = ready && add(key + ": " + value);
    }
    if (!ready) {
        return {}; // out of memory: never sent without its key
    }
    CURL* c = curl.get();
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, headers.get());
    curl_easy_setopt(c, CURLOPT_TIMEOUT_MS, static_cast<long>(deadlineMs));
    curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE, static_cast<long>(request.body.size()));
    curl_easy_setopt(c, CURLOPT_POSTFIELDS, request.body.c_str());
    curl_easy_setopt(c, CURLOPT_CUSTOMREQUEST, request.method.c_str());
    response.status = perform(curl);
    if (response.status == 0 || cancelled_.load(std::memory_order_acquire)) {
        return {};
    }
    return response;
}

int JuceTransport::Connection::fetch(const juce::String& url, const Sink& sink, int timeoutMs,
                                     int idleMs) {
    CURL* c = nullptr;
    long refused = 0; // another answer than 200: its body is not read
    Running running{cancelled_,
                    [&c, &refused, &sink](const char* data, std::size_t size) {
                        long status = 0;
                        curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
                        refused = status == 200 ? 0 : status;
                        return refused == 0 &&
                               sink(reinterpret_cast<const std::uint8_t*>(data), size);
                    },
                    idleMs};
    const Easy curl = prepare(url, timeoutMs, running);
    if (curl == nullptr || cancelled_.load(std::memory_order_acquire)) {
        return 0;
    }
    c = curl.get();
    const int whole = perform(curl);
    if (cancelled_.load(std::memory_order_acquire)) {
        return 0;
    }
    return refused != 0 ? static_cast<int>(refused) : whole;
}

} // namespace afterglow::juce_adapter
