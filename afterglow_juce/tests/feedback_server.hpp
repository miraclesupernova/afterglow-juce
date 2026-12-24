/// @file feedback_server.hpp
/// The server and the plugin around a FeedbackOutbox, played by a test.
#pragma once

#include "json.hpp"
#include "juce_harness.hpp"

#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace afterglow::test {

/// Answers each request with the next of `answers`, or the last one again; keeps what it was
/// sent. While held, a request waits for release() or for being cancelled.
class FeedbackServer {
  public:
    static HttpResponse taken() { return {202, "{\"received\":true}"}; }
    static HttpResponse error(int status, const std::string& code) {
        return {status, "{\"error\":{\"code\":\"" + code + "\"}}"};
    }

    std::deque<HttpResponse> answers{taken()}; ///< Set before a send.
    int connects = 0;                          ///< Lines made.
    int configs = 0;                           ///< pluginConfig() calls.
    int asked = 0;                             ///< Times the build's details were read.
    std::string support = "help@example.com";
    std::string holder;
    DeviceDetails from{"Mira's MacBook", "macOS 15.2", "REAPER", "VST3", "1.4.2"};

    void hold() { set(true); }
    void release() { set(false); }

    std::vector<std::string> bodies() const {
        const std::lock_guard<std::mutex> lock(m_);
        return bodies_;
    }
    int tries() const { return static_cast<int>(bodies().size()); }
    /// A string member of the body of the request at index.
    std::string sent(std::size_t index, std::string_view key) const {
        const auto all = bodies();
        const auto doc = index < all.size() ? detail::parseJson(all[index]) : std::nullopt;
        return doc ? doc->stringMember(key).value_or("") : "";
    }

    juce_adapter::FeedbackPorts ports(std::vector<int> waits = {1, 1}) {
        juce_adapter::FeedbackPorts p;
        p.config = [this] {
            ++configs;
            juce_adapter::PluginConfig c;
            c.api.accountId = "acc_1";
            c.api.productId = "prd_1abc";
            c.api.publishableKey = "agpk_test_abc";
            c.supportEmail = support;
            return c;
        };
        p.connect = [this](const juce_adapter::PluginConfig&) {
            ++connects;
            return std::make_unique<Line>(*this);
        };
        p.from = [this] {
            ++asked;
            return from;
        };
        p.holderEmail = [this] { return juce::String(holder); };
        p.retryWaitsMs = std::move(waits);
        return p;
    }

  private:
    class Line final : public juce_adapter::FeedbackLine {
      public:
        explicit Line(FeedbackServer& server) : server_(server) {}
        HttpResponse send(const HttpRequest& r) override {
            std::unique_lock<std::mutex> lock(server_.m_);
            server_.bodies_.push_back(r.body);
            server_.wake_.wait(lock, [this] { return !server_.held_ || cancelled_; });
            if (cancelled_) {
                return {};
            }
            HttpResponse answer = server_.answers.front();
            if (server_.answers.size() > 1) {
                server_.answers.pop_front();
            }
            return answer;
        }
        void cancel() override {
            {
                const std::lock_guard<std::mutex> lock(server_.m_);
                cancelled_ = true;
            }
            server_.wake_.notify_all();
        }

      private:
        FeedbackServer& server_;
        bool cancelled_ = false; // guarded by the server's m_
    };

    void set(bool held) {
        {
            const std::lock_guard<std::mutex> lock(m_);
            held_ = held;
        }
        wake_.notify_all();
    }

    mutable std::mutex m_;
    std::condition_variable wake_;
    bool held_ = false;               // guarded by m_
    std::vector<std::string> bodies_; // guarded by m_
};

} // namespace afterglow::test
