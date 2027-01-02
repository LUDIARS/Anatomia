#pragma once

#include <lapilli/http/server.hpp>
#include <lapilli/json.hpp>

#include <cstdint>
#include <mutex>
#include <string>
#include <utility>

namespace anatomia::project::test {

/** A local model or task service that gives prepared replies, in order, and keeps every request. */
class ReplyServer {
public:
    explicit ReplyServer(lapilli::Json replies)
        : replies_(std::move(replies)),
          server_({}, lapilli::http::synchronous(
                          [this](const auto& request) { return answer(request); })) {
        port_ = server_.listen();
        server_.start();
    }
    ReplyServer(const ReplyServer&) = delete;
    ReplyServer& operator=(const ReplyServer&) = delete;
    ReplyServer(ReplyServer&&) = delete;
    ReplyServer& operator=(ReplyServer&&) = delete;
    ~ReplyServer() {
        server_.stop();
        server_.wait();
    }

    // Address without a trailing slash.
    [[nodiscard]] std::string base() const { return "http://127.0.0.1:" + std::to_string(port_); }
    // Requests in the format of golden/08/entry-*.json.
    [[nodiscard]] lapilli::Json sent() const {
        const std::scoped_lock lock(mutex_);
        return sent_;
    }

private:
    lapilli::http::ServerResponse answer(const lapilli::http::ServerRequest& request) {
        const std::scoped_lock lock(mutex_);
        auto headers = lapilli::Json::object();
        for (const auto* name : {"content-type", "idempotency-key"})
            if (const auto value = request.header(name)) headers[name] = *value;
        const auto index = sent_.size();
        sent_.push_back({{"method", request.method},
                         {"path", request.target},
                         {"headers", std::move(headers)},
                         {"body", request.body}});
        lapilli::http::ServerResponse response{
            .status = 500, .headers = {{"content-type", "application/json"}}, .body = "unexpected"};
        if (index >= replies_.size()) return response;
        const auto& reply = replies_.at(index);
        response.status = reply.at("status").get<int>();
        response.body = reply.at("body").get<std::string>();
        const auto extra = reply.value("headers", lapilli::Json::object());
        for (const auto& [name, value] : extra.items())
            response.headers.emplace_back(name, value.template get<std::string>());
        return response;
    }

    lapilli::Json replies_;
    lapilli::Json sent_ = lapilli::Json::array();
    mutable std::mutex mutex_;
    lapilli::http::Server server_;
    std::uint16_t port_ = 0;
};

} // namespace anatomia::project::test
