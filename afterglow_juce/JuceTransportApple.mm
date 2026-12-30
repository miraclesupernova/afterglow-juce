// JuceTransport's Connection on Apple: an NSURLSession of its own. Included by JuceTransport.cpp,
// in the module's Objective-C++ unity source (afterglow_juce.mm).
//
// Not juce::WebInputStream: before JUCE 8 it gives each request a session and never waits for
// the session to end, so a session's last callback can reach a delegate class that JUCE disposes
// of as the binary unloads or the process exits, and the host crashes. Here one session lives as
// long as the transport, and the destructor waits for it to end. The delegate's class is made
// once and never disposed of.

#if !defined(__OBJC__)
#error "On Apple the module's unity source is afterglow_juce.mm: compile it, not afterglow_juce.cpp."
#endif
#if __has_feature(objc_arc)
#error "afterglow_juce releases its Objective-C objects by hand, as JUCE does: build it without ARC."
#endif

#import <Foundation/Foundation.h>
#include <objc/runtime.h>

namespace afterglow::juce_adapter {

class JuceTransport::Connection {
  public:
    Connection();
    ~Connection();
    Connection(const Connection&) = delete;
    Connection& operator=(const Connection&) = delete;
    Connection(Connection&&) = delete;
    Connection& operator=(Connection&&) = delete;

    /// Sends one request and waits for its answer, at most deadlineMs: status 0 if it failed.
    HttpResponse send(const juce::String& url, const HttpRequest& request, int timeoutMs,
                      int deadlineMs);
    /// JuceTransport::fetch().
    int fetch(const juce::String& url, const Sink& sink, int timeoutMs, int idleMs);
    /// Aborts the request in flight and refuses every later one until reset(). Any thread.
    void cancel();
    void reset() {
        const std::lock_guard<std::mutex> lock(m_);
        cancelled_ = false;
    }

  private:
    // What the session reports, on its queue. Each ignores a task that isn't the current one.
    void responded(NSURLSessionTask* task, NSURLResponse* response);
    void received(NSURLSessionTask* task, NSData* data);
    void completed(NSURLSessionTask* task, NSError* error);
    void ended();

    static Class delegateClass();
    static Connection* of(id delegate);
    static void didReceiveResponse(id self, SEL, NSURLSession*, NSURLSessionDataTask* task,
                                   NSURLResponse* response,
                                   void (^handler)(NSURLSessionResponseDisposition));
    static void didReceiveData(id self, SEL, NSURLSession*, NSURLSessionDataTask* task,
                               NSData* data);
    static void didComplete(id self, SEL, NSURLSession*, NSURLSessionTask* task, NSError* error);
    static void willRedirect(id, SEL, NSURLSession*, NSURLSessionTask*, NSHTTPURLResponse*,
                             NSURLRequest*, void (^handler)(NSURLRequest*));
    static void didBecomeInvalid(id self, SEL, NSURLSession*, NSError*);

    NSOperationQueue* queue_ = nil;
    id delegate_ = nil;
    NSURLSession* session_ = nil;

    std::mutex m_;
    std::condition_variable cv_;
    bool cancelled_ = false;           // cancel() was called, and reset() since hasn't been
    bool ended_ = false;               // the session has finished with every task
    NSURLSessionDataTask* task_ = nil; // the request in flight
    bool done_ = false;                // ... has completed
    bool failed_ = false;              // ... with an error, or too large a body
    int status_ = 0;
    std::string retryAfter_;
    juce::int64 expected_ = -1; // its Content-Length, -1 if none
    std::string body_;
    const Sink* sink_ = nullptr; // a fetch's: the body goes here, not to body_
    std::uint64_t fetched_ = 0;  // ... the bytes it took
};

namespace {

/// The key under which a delegate holds its Connection (its address is the key).
const char kConnectionKey = 0;

NSString* ns(const std::string& s) { return [NSString stringWithUTF8String:s.c_str()]; }

} // namespace

JuceTransport::Connection::Connection() {
    @autoreleasepool {
        // Nothing kept between requests: no cookies, no cache, no stored credentials.
        NSURLSessionConfiguration* config = [NSURLSessionConfiguration ephemeralSessionConfiguration];
        config.HTTPShouldSetCookies = NO;
        config.HTTPCookieAcceptPolicy = NSHTTPCookieAcceptPolicyNever;
        config.URLCache = nil;
        config.requestCachePolicy = NSURLRequestReloadIgnoringLocalCacheData;

        queue_ = [[NSOperationQueue alloc] init];
        queue_.maxConcurrentOperationCount = 1;
        delegate_ = [[delegateClass() alloc] init];
        objc_setAssociatedObject(delegate_, &kConnectionKey, [NSValue valueWithPointer:this],
                                 OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        session_ = [[NSURLSession sessionWithConfiguration:config
                                                  delegate:delegate_
                                             delegateQueue:queue_] retain];
    }
}

JuceTransport::Connection::~Connection() {
    @autoreleasepool {
        [session_ invalidateAndCancel];
        // The session's last message: after it, nothing calls this object or its delegate.
        std::unique_lock<std::mutex> lock(m_);
        cv_.wait(lock, [this] { return ended_; });
    }
    [session_ release];
    [delegate_ release];
    [queue_ release];
}

HttpResponse JuceTransport::Connection::send(const juce::String& url, const HttpRequest& request,
                                             int timeoutMs, int deadlineMs) {
    @autoreleasepool {
        NSURL* target = [NSURL URLWithString:ns(url.toStdString())];
        if (target == nil) {
            return {};
        }
        NSMutableURLRequest* r =
            [NSMutableURLRequest requestWithURL:target
                                    cachePolicy:NSURLRequestReloadIgnoringLocalCacheData
                                timeoutInterval:timeoutMs / 1000.0];
        r.HTTPMethod = ns(request.method);
        if (!request.body.empty()) {
            r.HTTPBody = [NSData dataWithBytes:request.body.data() length:request.body.size()];
        }
        for (const auto& [key, value] : request.headers) {
            [r setValue:ns(value) forHTTPHeaderField:ns(key)];
        }

        std::unique_lock<std::mutex> lock(m_);
        if (cancelled_) {
            return {};
        }
        task_ = [[session_ dataTaskWithRequest:r] retain];
        done_ = false;
        failed_ = false;
        status_ = 0;
        retryAfter_.clear();
        expected_ = -1;
        body_.clear();
        [task_ resume];
        const bool inTime =
            cv_.wait_for(lock, std::chrono::milliseconds(deadlineMs), [this] { return done_; });
        if (!inTime) {
            [task_ cancel]; // completes at once, with NSURLErrorCancelled
            cv_.wait(lock, [this] { return done_; });
        }
        [task_ release];
        task_ = nil;
        if (!inTime || failed_ || cancelled_ || !wholeBody(expected_, body_.size())) {
            return {};
        }
        return HttpResponse{status_, std::move(body_), std::move(retryAfter_)};
    }
}

int JuceTransport::Connection::fetch(const juce::String& url, const Sink& sink, int timeoutMs,
                                     int idleMs) {
    @autoreleasepool {
        NSURL* target = [NSURL URLWithString:ns(url.toStdString())];
        if (target == nil) {
            return 0;
        }
        NSMutableURLRequest* r =
            [NSMutableURLRequest requestWithURL:target
                                    cachePolicy:NSURLRequestReloadIgnoringLocalCacheData
                                timeoutInterval:timeoutMs / 1000.0];
        std::unique_lock<std::mutex> lock(m_);
        if (cancelled_) {
            return 0;
        }
        task_ = [[session_ dataTaskWithRequest:r] retain];
        done_ = false;
        failed_ = false;
        status_ = 0;
        expected_ = -1;
        body_.clear();
        sink_ = &sink;
        fetched_ = 0;
        [task_ resume];
        bool stalled = false;
        for (std::uint64_t seen = 0;;) {
            if (cv_.wait_for(lock, std::chrono::milliseconds(idleMs), [this] { return done_; })) {
                break;
            }
            if (fetched_ == seen) {
                stalled = true;
                [task_ cancel];
                cv_.wait(lock, [this] { return done_; });
                break;
            }
            seen = fetched_;
        }
        [task_ release];
        task_ = nil;
        sink_ = nullptr;
        if (stalled || failed_ || cancelled_) {
            return 0;
        }
        return status_ != 200 || wholeBody(expected_, fetched_) ? status_ : 0;
    }
}

void JuceTransport::Connection::cancel() {
    const std::lock_guard<std::mutex> lock(m_);
    cancelled_ = true;
    [task_ cancel]; // a message to nil does nothing
}

void JuceTransport::Connection::responded(NSURLSessionTask* task, NSURLResponse* response) {
    const std::lock_guard<std::mutex> lock(m_);
    if (task != task_) {
        return;
    }
    if ([response isKindOfClass:[NSHTTPURLResponse class]]) {
        auto* http = static_cast<NSHTTPURLResponse*>(response);
        status_ = static_cast<int>(http.statusCode);
        const id wait = [http.allHeaderFields objectForKey:@"Retry-After"]; // any case of it
        const char* said =
            [wait isKindOfClass:[NSString class]] ? static_cast<NSString*>(wait).UTF8String : nil;
        retryAfter_ = said != nullptr ? said : "";
    }
    expected_ = response.expectedContentLength; // NSURLResponseUnknownLength is -1
}

void JuceTransport::Connection::received(NSURLSessionTask* task, NSData* data) {
    const std::lock_guard<std::mutex> lock(m_);
    if (task != task_ || failed_) {
        return;
    }
    if (sink_ != nullptr) {
        if (status_ == 200) { // another answer's body is not read
            if (!(*sink_)(static_cast<const std::uint8_t*>(data.bytes), data.length)) {
                failed_ = true;
                [task_ cancel];
                return;
            }
            fetched_ += data.length;
        }
        return;
    }
    if (body_.size() + data.length > static_cast<std::size_t>(kMaxBodyBytes)) {
        failed_ = true; // larger than any the API sends: read no further
        [task_ cancel];
        return;
    }
    body_.append(static_cast<const char*>(data.bytes), data.length);
}

// CFNetwork reports a chunked answer cut before its last chunk as complete, with no error, and
// with no length there is nothing to compare. Every API answer is one JSON object, which cut
// short never parses, so the core refuses it.
void JuceTransport::Connection::completed(NSURLSessionTask* task, NSError* error) {
    const std::lock_guard<std::mutex> lock(m_);
    if (task != task_) {
        return;
    }
    failed_ = failed_ || error != nil;
    done_ = true;
    cv_.notify_all();
}

void JuceTransport::Connection::ended() {
    // Notified with the lock held, so the destructor, waiting on it, can't destroy the
    // condition variable before notify_all returns.
    const std::lock_guard<std::mutex> lock(m_);
    ended_ = true;
    cv_.notify_all();
}

Class JuceTransport::Connection::delegateClass() {
    // Made once per binary, at run time, under a name of its own: two plugins in one host, each
    // with this module, perhaps of different versions, must not share a class. Never disposed
    // of, so no callback can find it gone.
    static Class cls = [] {
        const auto name = "AfterglowTransportDelegate_" +
                          juce::String::toHexString(juce::Random::getSystemRandom().nextInt64());
        Class c = objc_allocateClassPair([NSObject class], name.toRawUTF8(), 0);
        class_addMethod(c, @selector(URLSession:dataTask:didReceiveResponse:completionHandler:),
                        reinterpret_cast<IMP>(&didReceiveResponse), "v@:@@@@?");
        class_addMethod(c, @selector(URLSession:dataTask:didReceiveData:),
                        reinterpret_cast<IMP>(&didReceiveData), "v@:@@@");
        class_addMethod(c, @selector(URLSession:task:didCompleteWithError:),
                        reinterpret_cast<IMP>(&didComplete), "v@:@@@");
        class_addMethod(
            c, @selector(URLSession:task:willPerformHTTPRedirection:newRequest:completionHandler:),
            reinterpret_cast<IMP>(&willRedirect), "v@:@@@@@?");
        class_addMethod(c, @selector(URLSession:didBecomeInvalidWithError:),
                        reinterpret_cast<IMP>(&didBecomeInvalid), "v@:@@");
        class_addProtocol(c, @protocol(NSURLSessionDataDelegate));
        objc_registerClassPair(c);
        return c;
    }();
    return cls;
}

JuceTransport::Connection* JuceTransport::Connection::of(id delegate) {
    NSValue* link = objc_getAssociatedObject(delegate, &kConnectionKey);
    return static_cast<Connection*>(link.pointerValue);
}

void JuceTransport::Connection::didReceiveResponse(
    id self, SEL, NSURLSession*, NSURLSessionDataTask* task, NSURLResponse* response,
    void (^handler)(NSURLSessionResponseDisposition)) {
    of(self)->responded(task, response);
    handler(NSURLSessionResponseAllow);
}

void JuceTransport::Connection::didReceiveData(id self, SEL, NSURLSession*,
                                               NSURLSessionDataTask* task, NSData* data) {
    of(self)->received(task, data);
}

void JuceTransport::Connection::didComplete(id self, SEL, NSURLSession*, NSURLSessionTask* task,
                                            NSError* error) {
    of(self)->completed(task, error);
}

void JuceTransport::Connection::willRedirect(id, SEL, NSURLSession*, NSURLSessionTask*,
                                             NSHTTPURLResponse*, NSURLRequest*,
                                             void (^handler)(NSURLRequest*)) {
    handler(nil); // never followed: the redirect's own response is the answer
}

void JuceTransport::Connection::didBecomeInvalid(id self, SEL, NSURLSession*, NSError*) {
    of(self)->ended();
}

} // namespace afterglow::juce_adapter
