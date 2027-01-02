#pragma once

#include <minihttp/server/extensions.hpp>
#include <minihttp/server/body.hpp>
#include <minihttp/core/headers.hpp>
#include <minihttp/core/status.hpp>
#include <minihttp/defines.hpp>
#include <type_traits>
#include <string_view>
#include <functional>
#include <concepts>
#include <optional>
#include <utility>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include <tuple>

namespace minihttp::server {

using OnUpgrade = std::move_only_function<Task<void>(DynBufIo)>;

/**
 * @brief HTTP response produced by a handler
 * 
 */
struct Response {
    Status     status = Status::Ok;
    Headers    headers;
    Body       body;
    Extensions extensions;
    OnUpgrade  onUpgrade;

    static auto ok() -> Response {
        return Response{};
    }

    static auto fromStatus(Status s) -> Response {
        Response resp;
        resp.status = s;
        return resp;
    }

    // Modifer
    template <typename Self>
    auto withStatus(this Self &&self, Status s) -> auto && {
        self.status = s;
        return std::forward_like<Self>(self);
    }

    template <typename Self>
    auto withHeader(this Self &&self, std::string_view key, std::string_view value) -> auto && {
        self.headers.append(key, value);
        return std::forward_like<Self>(self);
    }

    template <typename Self>
    auto withHeader(this Self &&self, Headers::WellKnownHeader key, std::string_view value) -> auto && {
        self.headers.append(key, value);
        return std::forward_like<Self>(self);
    }

    template <typename Self>
    auto withBody(this Self &&self, Body b) -> auto && {
        self.body = std::move(b);
        return std::forward_like<Self>(self);
    }

    template <typename Self, typename T>
    auto withExtension(this Self &&self, T value) -> auto && {
        self.extensions.insert(std::move(value));
        return std::forward_like<Self>(self);
    }

    template <typename Self>
    auto withUpgrade(this Self &&self, OnUpgrade cb) -> auto && {
        self.onUpgrade = std::move(cb);
        return std::forward_like<Self>(self);
    }
};

// Bidirectional payload wrapper types (usable in both extract and response)
template <typename T>
struct Text {
    T value;
};

template <typename T>
struct Blob {
    T value;
};

template <typename T>
struct Json {
    T value;
};

namespace response {

// Re-import response types
using server::Text;
using server::Blob;
using server::Json;

/**
 * @brief HTML response wrapper
 * 
 */
template <typename T>
struct Html {
    T value;
};

/**
 * @brief Server-Sent Events item
 * 
 */
struct SseEvent {
    std::string comment;
    std::string event;
    std::string data;
    std::optional<uint32_t> retry;
};

/**
 * @brief Server-Sent Events streaming response
 * 
 */
struct Sse {
    Generator<SseEvent> stream;
};

/**
 * @brief HTTP redirect response
 * 
 */
struct Redirect {
    Status      status = Status::SeeOther;
    std::string location;

    static auto to(std::string loc) -> Redirect {
        return Redirect { .status = Status::SeeOther, .location = std::move(loc) };
    }

    static auto temporary(std::string loc) -> Redirect {
        return Redirect { .status = Status::TemporaryRedirect, .location = std::move(loc) };
    }

    static auto permanent(std::string loc) -> Redirect {
        return Redirect { .status = Status::PermanentRedirect, .location = std::move(loc) };
    }
};

/**
 * @brief Trait to convert a type into a Response
 * 
 * @tparam T 
 */
template <typename T>
struct IntoResponse;

template <typename T>
concept ToResponse = requires(T &&t) {
    { IntoResponse<std::remove_cvref_t<T> >::into(std::forward<T>(t)) } -> std::same_as<Response>;
};

template <ToResponse T>
inline auto into(T &&value) -> Response {
    return IntoResponse<std::remove_cvref_t<T> >::into(std::forward<T>(value));
}

// Builtin IntoResponse specializations
template <>
struct IntoResponse<Response> {
    static auto into(Response resp) -> Response {
        return resp;
    }
};

template <>
struct IntoResponse<Status> {
    static auto into(Status status) -> Response {
        return Response::fromStatus(status);
    }
};

template <>
struct IntoResponse<Body> {
    static auto into(Body body) -> Response {
        return Response{}.withBody(std::move(body));
    }
};

template <>
struct IntoResponse<std::string> {
    static auto into(std::string text) -> Response {
        return Response{}
            .withHeader(Headers::ContentType, "text/plain; charset=utf-8")
            .withBody(Body::from(std::move(text)));
    }
};

template <>
struct IntoResponse<std::string_view> {
    static auto into(std::string_view text) -> Response {
        return Response{}
            .withHeader(Headers::ContentType, "text/plain; charset=utf-8")
            .withBody(Body::from(text));
    }
};

template <>
struct IntoResponse<const char *> {
    static auto into(const char *text) -> Response {
        return Response{}
            .withHeader(Headers::ContentType, "text/plain; charset=utf-8")
            .withBody(Body::from(text));
    }
};

template <>
struct IntoResponse<std::vector<std::byte> > {
    static auto into(std::vector<std::byte> bytes) -> Response {
        return Response{}
            .withHeader(Headers::ContentType, "application/octet-stream")
            .withBody(Body::from(std::move(bytes)));
    }
};

template <typename T> requires requires(T &&t) { Body::from(std::forward<T>(t)); }
struct IntoResponse<Text<T> > {
    static auto into(Text<T> text) -> Response {
        return Response{}
            .withHeader(Headers::ContentType, "text/plain; charset=utf-8")
            .withBody(Body::from(std::move(text.value)));
    }
};

template <typename T> requires requires(T &&t) { Body::from(std::forward<T>(t)); }
struct IntoResponse<Html<T> > {
    static auto into(Html<T> html) -> Response {
        return Response{}
            .withHeader(Headers::ContentType, "text/html; charset=utf-8")
            .withBody(Body::from(std::move(html.value)));
    }
};

template <typename T> requires requires(T &&t) { Body::from(std::forward<T>(t)); }
struct IntoResponse<Blob<T> > {
    static auto into(Blob<T> blob) -> Response {
        return Response{}
            .withHeader(Headers::ContentType, "application/octet-stream")
            .withBody(Body::from(std::move(blob.value)));
    }
};

template <>
struct IntoResponse<Sse> {
    static auto into(Sse sse) -> Response {
        auto subGenerator = [](Generator<SseEvent> gen) -> IoGenerator<BodyChunk> {
            using namespace std::literals;
            ILIAS_FOR_AWAIT(auto &e, gen) {
                if (!e.comment.empty()) {
                    auto comment = ": " + e.comment + "\n";
                    co_yield BodyChunk { .data = ilias::makeBuffer(comment) };
                }
                if (!e.event.empty()) {
                    auto event = "event: " + e.event + "\n";
                    co_yield BodyChunk { .data = ilias::makeBuffer(event) };
                }
                if (!e.data.empty()) {
                    auto data = "data: " + e.data + "\n";
                    co_yield BodyChunk { .data = ilias::makeBuffer(data) };
                }
                if (e.retry) {
                    auto retry = "retry: " + std::to_string(*e.retry) + "\n";
                    co_yield BodyChunk { .data = ilias::makeBuffer(retry) };
                }
                co_yield BodyChunk { .data = ilias::makeBuffer("\n"sv), .flush = true };
            }
        };
        return Response{}
            .withHeader(Headers::ContentType, "text/event-stream")
            .withHeader("Cache-Control", "no-cache")
            .withBody(Body::from(subGenerator(std::move(sse.stream))));
    }
};

template <>
struct IntoResponse<Redirect> {
    static auto into(Redirect redirect) -> Response {
        return Response::fromStatus(redirect.status)
            .withHeader(Headers::Location, redirect.location);
    }
};

// Combinators
template <ToResponse T>
struct IntoResponse<std::pair<Status, T> > {
    static auto into(std::pair<Status, T> pair) -> Response {
        auto [status, content] = std::move(pair);
        auto resp = response::into(std::move(content));
        resp.status = status;
        return resp;
    }
};

template <ToResponse T>
struct IntoResponse<std::pair<Headers, T> > {
    static auto into(std::pair<Headers, T> pair) -> Response {
        auto [headers, content] = std::move(pair);
        auto resp = response::into(std::move(content));
        for (auto &[key, value] : headers) {
            resp.headers.append(key, value);
        }
        return resp;
    }
};

template <ToResponse T>
struct IntoResponse<std::tuple<Status, Headers, T> > {
    static auto into(std::tuple<Status, Headers, T> tuple) -> Response {
        auto [status, headers, content] = std::move(tuple);
        auto resp = response::into(std::move(content));
        resp.status = status;
        for (auto &[key, value] : headers) {
            resp.headers.append(key, value);
        }
        return resp;
    }
};

template <ToResponse T, ToResponse E>
struct IntoResponse<ilias::Result<T, E> > {
    static auto into(ilias::Result<T, E> result) -> Response {
        if (result) {
            return response::into(std::move(*result));
        }
        return response::into(std::move(result.error()));
    }
};

} // namespace response
} // namespace minihttp::server
