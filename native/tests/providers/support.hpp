#pragma once

#include "../obs/support.hpp"

#include <lapilli/http/server.hpp>

#include <functional>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace anatomia::providers::test {

using lapilli::Json;

/** A local server that answers with prepared replies, in order, and keeps every request. */
class ReplayServer {
public:
    // Each reply has a status, a body and optional headers.
    explicit ReplayServer(Json replies)
        : replies_(std::move(replies)),
          server_({}, lapilli::http::synchronous(
                          [this](const auto& request) { return answer(request); })) {
        port_ = server_.listen();
        server_.start();
    }
    ReplayServer(const ReplayServer&) = delete;
    ReplayServer& operator=(const ReplayServer&) = delete;
    ~ReplayServer() {
        server_.stop();
        server_.wait();
    }

    // Address without a trailing slash.
    [[nodiscard]] std::string base() const { return "http://127.0.0.1:" + std::to_string(port_); }
    // Requests in arrival order, in the format of the reference data.
    [[nodiscard]] Json requests() const {
        const std::scoped_lock lock(mutex_);
        return requests_;
    }

private:
    lapilli::http::ServerResponse answer(const lapilli::http::ServerRequest& request) {
        const std::scoped_lock lock(mutex_);
        Json seen = {{"method", request.method}, {"path", request.target}};
        for (const auto* name : {"authorization", "x-api-key", "anthropic-version", "x-extra"})
            if (const auto value = request.header(name)) seen[name] = *value;
        seen["type"] = request.header("content-type").value_or("");
        seen["body"] = request.body;
        const auto index = requests_.size();
        requests_.push_back(std::move(seen));
        if (index >= replies_.size()) return {.status = 500, .headers = {}, .body = "unexpected"};
        const auto& reply = replies_.at(index);
        lapilli::http::ServerResponse response{.status = reply.at("status").get<int>(),
                                               .headers = {},
                                               .body = reply.at("body").get<std::string>()};
        auto headers = reply.value("headers", Json::object());
        if (!headers.contains("content-type")) headers["content-type"] = "application/json";
        for (const auto& [name, value] : headers.items())
            response.headers.emplace_back(name, value.template get<std::string>());
        return response;
    }

    Json replies_;
    Json requests_ = Json::array();
    mutable std::mutex mutex_;
    lapilli::http::Server server_;
    std::uint16_t port_ = 0;
};

/** Set variables for one scope. These executables have private environments. */
class Environment {
public:
    explicit Environment(const Json& variables) {
        for (const auto& [name, value] : variables.items()) {
            obs::test::set_env(name.c_str(), value.template get<std::string>());
            names_.push_back(name);
        }
    }
    Environment(const Environment&) = delete;
    Environment& operator=(const Environment&) = delete;
    ~Environment() {
        for (const auto& name : names_) {
#ifdef _WIN32
            ::_putenv_s(name.c_str(), "");
#else
            ::unsetenv(name.c_str());
#endif
        }
    }

private:
    std::vector<std::string> names_;
};
} // namespace anatomia::providers::test
