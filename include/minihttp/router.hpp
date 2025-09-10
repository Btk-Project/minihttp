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
#include <string>
#include <map>

namespace minihttp::server {

using ilias::StreamView;
using ilias::Stream;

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

template <typename T>
struct Path {
    T path;
};

// The 
struct Request {
    Method method;
    std::string_view path;
    Headers &headers;
    Buffer   content;
};

struct Response {
    Status status;
    Headers headers;
    Generator<Buffer> content;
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
    { toResponse(t) } -> std::convertible_to<Response>;
};

template <typename T>
concept FromRequest = requires(T t) {
    { Parser<T>{}.parse(std::declval<Request &>()) } -> std::same_as<IoResult<T> >;
};

template <typename T>
concept Element = ToResponse<T> || FromRequest<T>;

// Helpers generator
inline auto makeGenerator(std::string_view str) -> Generator<Buffer> {
    co_yield ilias::makeBuffer(str);
}

inline auto makeGenerator(std::string str) -> Generator<Buffer> {
    co_yield ilias::makeBuffer(str);
}

inline auto makeGenerator(const char *str) -> Generator<Buffer> {
    return makeGenerator(std::string_view(str));
}

inline auto makeGenerator(Buffer buffer) -> Generator<Buffer> {
    co_yield buffer;
}

inline auto makeGenerator(std::vector<std::byte> bytes) -> Generator<Buffer> {
    co_yield ilias::makeBuffer(bytes);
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
            co_return toResponse(
                co_await std::apply(h, std::move(*args))
            ); // The handler is async
        }
        else {
            co_return toResponse(
                std::apply(h, std::move(*args))
            ); // The handler is sync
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
    auto method = Method {};
    auto payload = std::vector<std::byte> {}; // For store the payload that user send
    auto path = std::string {};
    while (true) {
        auto stream = co_await conn.recvStream();
        if (!stream) {
            co_return Err(stream.error());
        }
        headers.clear();
        payload.clear();
        path.clear();
        MINIHTTP_TRY(co_await stream->readRequest(method, path, headers));
        MINIHTTP_TRY(co_await stream->readToEnd(payload));

#if !defined(NDEBUG)
        ::fprintf(stderr, "[minihttp] %s: %s\n", toString(method).data(), path.c_str());
#endif // NDEBUG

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
            .headers = headers,
            .content = payload,
        };
        auto response = co_await handler(request);
        MINIHTTP_TRY(co_await stream->writeResponse(response.status, response.headers));
        ilias_for_await(auto &chunk, response.content) { // Write all the content
            MINIHTTP_TRY(co_await stream->writeAll(chunk));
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
                continue; // Discard the erro or quit ?
            }
            auto [stream, endpoint] = std::move(*res);

#if !defined(NDEBUG)
            ::fprintf(stderr, "[minihttp] conn accept %s\n", endpoint.toString().c_str());
#endif // NDEBUG

            scope.spawn([](auto stream, auto &router) -> Task<void> {
                if (auto res = co_await router.handle(stream); !res) {
#if !defined(NDEBUG)
                    auto err = res.error();
                    ::fprintf(stderr, "[minihttp] conn close by %s => %s\n", err.category().name(), err.message().c_str());
#endif // NDEBUG
                }
            }(std::move(stream), router));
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