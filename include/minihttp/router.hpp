#pragma once

#include <minihttp/detail/fn.hpp> // FnLike, FnTraits
#include <minihttp/headers.hpp> // Headers
#include <minihttp/status.hpp> // Status
#include <minihttp/method.hpp> // Method
#include <minihttp/h1.hpp> // Http1Connection
#include <ilias/task.hpp> // TcpListener
#include <ilias/net.hpp> // TcpListener
#include <ilias/io.hpp> // Stream, StreamView
#include <functional>
#include <ranges> // views::split
#include <string>
#include <map>

namespace minihttp::server {

using ilias::StreamView;
using ilias::Stream;

using UrlParams  = std::map<std::string, std::string, std::less<> >;
using BodyStream = StreamView;

// Elements of the request or response
template <typename T>
struct Text {
    T text;
};

template <typename T>
struct Json {
    T json;
};

template <typename T>
struct Html {
    T html;
};

template <typename T>
struct Blob {
    T blob;
};

// Extract the data from the path
template <typename T>
struct Path {
    T path;
};

template <typename T>
struct Query {
    T query;
};

// SSE
struct SseEvent {
    std::string_view comment;
    std::string_view event; // The event name
    std::string_view data;
    std::optional<uint32_t> retry; 
};

struct Sse {
    Generator<SseEvent> stream;
};

// The core struct
struct BodyChunk {
    Buffer data;
    bool   flush = false;
};

struct Request {
    Method method;
    std::string_view path;
    UrlParams &params;
    Headers &headers;
    Buffer   content;
};

struct Response {
    Status status;
    Headers headers;
    IoGenerator<BodyChunk> content;
};

template <typename T>
struct Parser;

/**
 * @brief Check the type can be used to to a response
 * 
 * @tparam T 
 */
template <typename T>
concept ToResponse = requires(T t) {
    { toResponse(std::forward<T>(t)) } -> std::convertible_to<Response>;
};

template <typename T>
concept FromRequest = requires(T t) {
    { Parser<T>{}.parse(std::declval<Request &>()) } -> std::same_as<IoResult<T> >;
};

template <typename T>
concept Element = ToResponse<T> || FromRequest<T>;

// Helpers generator
inline auto makeGenerator(Buffer buffer) -> IoGenerator<BodyChunk> {
    co_yield BodyChunk { .data = buffer };
}

inline auto makeGenerator(std::string_view str) -> IoGenerator<BodyChunk> {
    return makeGenerator(ilias::makeBuffer(str));
}

inline auto makeGenerator(const char *str) -> IoGenerator<BodyChunk> {
    return makeGenerator(ilias::makeBuffer(std::string_view(str)));
}

inline auto makeGenerator(std::string str) -> IoGenerator<BodyChunk> {
    co_yield BodyChunk { .data = ilias::makeBuffer(str) };
}

inline auto makeGenerator(std::vector<std::byte> bytes) -> IoGenerator<BodyChunk> {
    co_yield BodyChunk { .data = ilias::makeBuffer(bytes) };
}

/**
 * @brief The router, map the path and method to a handler
 * 
 */
class Router {
public:
    Router(const Router &) = default;
    Router(Router &&) = default;
    Router() = default;

    /**
     * @brief Add an handler for get method
     * 
     * @tparam Fn 
     * @param path 
     * @param handler 
     */
    template <FnLike Fn>
    auto get(std::string_view path, Fn handler) && -> Router {
        return std::move(*this).route(Method::Get, path, handler);
    }

    template <FnLike Fn>
    auto post(std::string_view path, Fn handler) && -> Router {
        return std::move(*this).route(Method::Post, path, handler);
    }

    /**
     * @brief Add an handler for the methid
     * 
     * @tparam Fn 
     * @param method 
     * @param path 
     * @param handler 
     * @return Router 
     */
    template <FnLike Fn>
    auto route(Method method, std::string_view path, Fn handler) && -> Router;
private:
    using HttpStream = Http1Stream<StreamView>;
    using DynHandler = std::function<Task<Response> (Request)>;

    // Utils for check the arguments of the handler
    template <typename ...Ts>
    static constexpr bool isAllFromRequest = false;

    template <typename ...Ts>
    static constexpr bool isAllFromRequest<std::tuple<Ts...> > = (FromRequest<Ts> && ...);

    // Check the handler return a response
    template <typename T>
    static constexpr bool isAsyncReturnResponse = false;

    template <typename T>
    static constexpr bool isAsyncReturnResponse<Task<T> > = ToResponse<T>;

    template <typename T>
    static constexpr bool isReturnResponse = ToResponse<T> || isAsyncReturnResponse<T>;

    template <typename Tuple, size_t ...N>
    static auto parseRequest(Request &request, std::index_sequence<N...>) -> IoResult<Tuple>;

    template <typename T, typename ...Args>
    static auto parseRequestImpl(Request &request) -> IoResult<std::tuple<T, Args...> >;

    auto onRequest404(Request) -> Task<Response>;
    auto handle(StreamView stream) -> IoTask<void>;

    std::map<
        std::string,
        std::map<
            Method,
            DynHandler
        >,
        std::less<>
    > mHandlers; // Mapping path -> (method: handler)
friend auto serve(ilias::TcpListener, Router) -> IoTask<void>;
};

template <FnLike Fn>
inline auto Router::route(Method method, std::string_view pathView, Fn handler) && -> Router {
    // Check all arguments is FromRequest
    using Arguments = typename FnTraits<Fn>::Arguments;
    using ReturnType = typename FnTraits<Fn>::ReturnType;
    static_assert(isAllFromRequest<Arguments>, "All arguments of the handler must has FromRequest concept");
    static_assert(isReturnResponse<ReturnType>, "The handler return type must has ToResponse concept");

    auto path = std::string(pathView);
    mHandlers[path][method] = [h = std::move(handler)](Request request) -> Task<Response> {
        auto sequence = std::make_index_sequence<std::tuple_size_v<Arguments> >();
        auto args = parseRequest<Arguments>(request, sequence);
        if (!args) { // Failed to parse the arguments
            co_return Response {
                .status = Status::BadRequest,
                .content = makeGenerator("<html>Bad Request</html>" + args.error().message()),
            };
        }

        // Invoke the handler
        if constexpr (isAsyncReturnResponse<ReturnType>) {
            if constexpr (std::is_same_v<ReturnType, Task<void> >) {
                co_await std::apply(h, std::move(*args));
                co_return Response {};
            }
            else {
                co_return toResponse(
                    co_await std::apply(h, std::move(*args))
                );
            }
            // The handler is async
        }
        else {
            if constexpr (std::is_same_v<ReturnType, void>) {
                std::apply(h, std::move(*args));
            }
            else {
                co_return toResponse(
                    std::apply(h, std::move(*args))
                );
            }
            // The handler is sync
        }
    };
    return std::move(*this);
}

// Implmentation
template <typename Tuple, size_t ...N>
inline auto Router::parseRequest(Request &request, std::index_sequence<N...>) -> IoResult<Tuple> {
    if constexpr (sizeof...(N) == 0) {
        return {}; // No arguments
    }
    else {
        return parseRequestImpl<std::tuple_element_t<N, Tuple>...>(request);
    }
}

template <typename T, typename ...Args>
inline auto Router::parseRequestImpl(Request &request) -> IoResult<std::tuple<T, Args...> > {
    // Parse the arguments
    auto res = Parser<T>{}.parse(request);
    if (!res) {
        return Err(res.error());
    }
    if constexpr (sizeof...(Args) == 0) {
        return std::tuple(std::move(*res)); // No more arguments
    }
    else {
        auto left = parseRequestImpl<Args...>(request);
        if (!left) {
            return Err(left.error());
        }
        return std::tuple_cat(std::move(*res), std::move(*left));
    }
}

inline auto Router::handle(StreamView connStream) -> IoTask<void> {
    auto defaultHandler = DynHandler { std::bind(&Router::onRequest404, this, std::placeholders::_1) };
    auto conn = Http1Connection { connStream };
    auto headers = Headers {};
    auto params = UrlParams {};
    auto method = Method {};
    auto payload = std::vector<std::byte> {}; // For store the payload that user send
    auto fullPath = std::string {};
    while (true) {
        auto stream = co_await conn.recvStream();
        if (!stream) {
            co_return Err(stream.error());
        }
        headers.clear();
        payload.clear();
        params.clear();
        fullPath.clear();
        MINIHTTP_TRY(co_await stream->readRequest(method, fullPath, headers));
        MINIHTTP_TRY(co_await stream->readToEnd(payload));

#if !defined(NDEBUG)
        ::fprintf(stderr, "[minihttp] %s: %s\n", toString(method).data(), fullPath.c_str());
#endif // NDEBUG

        // Process the path if it has params
        auto path = std::string_view { fullPath };
        if (auto pos = path.find('?'); pos != std::string_view::npos) {
            auto left = path.substr(pos + 1);
            path = path.substr(0, pos);
            // Split the params by '&'
            for (auto subRange : std::views::split(left, "&")) {
                auto item = std::string_view { subRange.begin(), subRange.end() };
                auto pos = item.find('=');
                if (pos == std::string_view::npos) { // No '='
                    params.emplace(item, std::string {});
                    continue;
                }
                auto key = item.substr(0, pos);
                auto value = item.substr(pos + 1);
                params.emplace(key, value);
            }
        }

        // Try find the handler
        auto &handler = [&]() -> DynHandler & {
            do {
                auto it = mHandlers.find(path);
                if (it == mHandlers.end()) {
                    break;
                }
                auto &[_, methods] = *it;
                auto it2 = methods.find(method);
                if (it2 == methods.end()) {
                    break;
                }
                return it2->second;
            }
            while (false);
            return defaultHandler;
        }();

        // Invoke it
        auto request = Request {
            .method = method,
            .path = path,
            .params = params,
            .headers = headers,
            .content = payload,
        };
        auto response = co_await handler(request);
        MINIHTTP_TRY(co_await stream->writeResponse(response.status, response.headers));
        if (response.content) { // If the response has content
            ilias_for_await(auto &chunk, response.content) { // Write all the content
                if (!chunk) {
                    co_return Err(chunk.error());
                }
                MINIHTTP_TRY(co_await stream->writeAll(chunk->data));
                if (chunk->flush) {
                    MINIHTTP_TRY(co_await stream->flush());
                }
            }
        }
        MINIHTTP_TRY(co_await stream->writeEnd());
        MINIHTTP_TRY(co_await stream->flush());
    }
}

inline auto Router::onRequest404(Request request) -> Task<Response> {
    co_return Response {
        .status = Status::NotFound,
        .content = makeGenerator("<html>404 Not Found</html>")
    };
}

/**
 * @brief Begin serving the router
 * 
 * @param listener 
 * @param router 
 * @return IoTask<void> 
 */
inline auto serve(ilias::TcpListener listener, Router router) -> IoTask<void> {

#if !defined(NDEBUG)
    for (auto &[url, handlers] : router.mHandlers) {

    }
#endif // NDEBUG

    co_return co_await ilias::TaskScope::enter([&](auto &scope) -> IoTask<void> {
        while (true) {
            auto res = co_await listener.accept();
            if (!res) {
                continue; // Discard the error or quit ?
            }
            auto [stream, endpoint] = std::move(*res);

#if !defined(NDEBUG)
            ::fprintf(stderr, "[minihttp] conn accept %s\n", endpoint.toString().c_str());
#endif // NDEBUG

            scope.spawn([stream = std::move(stream), r = &router]() -> Task<void> {
                if (auto res = co_await r.handle(stream); !res) {
#if !defined(NDEBUG)
                    auto err = res.error();
                    ::fprintf(stderr, "[minihttp] conn close by %s => %s\n", err.category().name(), err.message().c_str());
#endif // NDEBUG
                }
            });
        }
        co_return {};
    });
}

// Impl the FromRequest concept
template <>
struct Parser<Method> {
    auto parse(Request &request) -> IoResult<Method> {
        return request.method;
    }
};

template <>
struct Parser<Blob<Buffer> > {
    auto parse(Request &request) -> IoResult<Blob<Buffer> > {
        return Blob { request.content };
    }
};

template <typename T> requires (std::convertible_to<T, std::string_view>)
struct Parser<Path<T> > {
    auto parse(Request &request) -> IoResult<Path<T> > {
        return Path { T(request.path) };
    }
};

template <>
struct Parser<Query<UrlParams> > {
    auto parse(Request &request) -> IoResult<Query<UrlParams> > {
        return Query { UrlParams(request.params) };
    }
};

// Impl the ToResponse concept for builtin elements
template <typename T>
inline auto toResponse(Text<T> text) -> Response {
    return Response {
        .status = Status::Ok,
        .headers = Headers {
            { "Content-Type", "text/plain" }
        },
        .content = makeGenerator(std::move(text.text))
    };
}

template <typename T>
inline auto toResponse(Html<T> html) -> Response {
    return Response {
        .status = Status::Ok,
        .headers = Headers {
            { "Content-Type", "text/html; charset=utf-8" }  
        },
        .content = makeGenerator(std::move(html.html))
    };
}

template <typename T>
inline auto toResponse(Blob<T> blob) -> Response {
    return Response {
        .status = Status::Ok,
        .headers = Headers {
            { "Content-Type", "application/octet-stream" }
        },
        .content = makeGenerator(std::move(blob.blob))
    };
}

inline auto toResponse(Sse sse) -> Response {
    auto subGenerator = [](Generator<SseEvent> gen) -> IoGenerator<BodyChunk> {
        using namespace std::literals;
        ilias_for_await(auto &e, gen) {
            // Write the event
            if (!e.comment.empty()) {
                auto comment = ": " + std::string(e.comment) + "\n";
                co_yield BodyChunk { .data = ilias::makeBuffer(comment)};
            }
            if (!e.event.empty()) {
                auto event = "event: " + std::string(e.event) + "\n";
                co_yield BodyChunk { .data = ilias::makeBuffer(event)};
            }
            if (!e.data.empty()) {
                auto data = "data: " + std::string(e.data) + "\n";
                co_yield BodyChunk { .data = ilias::makeBuffer(data)};
            }
            if (e.retry) {
                auto retry = "retry: " + std::to_string(*e.retry) + "\n";
                co_yield BodyChunk { .data = ilias::makeBuffer(retry)};
            }
            co_yield BodyChunk { .data = ilias::makeBuffer("\n"sv), .flush = true }; // End of event
        }
    };
    return Response {
        .status = Status::Ok,
        .headers = Headers {
            { "Content-Type", "text/event-stream" },
        },
        .content = subGenerator(std::move(sse.stream))
    };
}

// Some mixing types
template <ToResponse T>
inline auto toResponse(std::pair<Status, T> pair) -> Response {
    auto [status, content] = std::move(pair);
    auto response = toResponse(std::move(content));
    response.status = status;
    return response;
};

template <ToResponse T>
inline auto toResponse(std::pair<Headers, T> pair) -> Response {
    auto [headers, content] = std::move(pair);
    auto response = toResponse(std::move(content));
    for (auto &[key, value] : headers) {
        response.headers.append(key, value);
    }
    return response;
}

template <ToResponse T>
inline auto toResponse(std::tuple<Status, Headers, T> tuple) -> Response {
    auto [status, headers, content] = std::move(tuple);
    auto response = toResponse(std::move(content));
    response.status = status;
    for (auto &[key, value] : headers) {
        response.headers.append(key, value);
    }
    return response;
};


} // namespace minihttp