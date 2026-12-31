#include <minihttp/server.hpp>
#include <minihttp/log.hpp>

namespace minihttp {

auto server::serve(IoGenerator<DynStream> listener, Router router) -> IoTask<void> {
    co_return co_await ilias::TaskScope::enter([&](auto &scope) -> IoTask<void> {
        ILIAS_FOR_AWAIT(auto &stream, listener) {
            if (!stream) {
                continue;
            }

            scope.spawn([](auto stream, auto router) -> Task<void> {
                if (auto res = co_await router->handle(std::move(stream)); !res) {
                    MINIHTTP_INFO("server::serve: conn closed by {} => {}",
                        res.error().category().name(),
                        res.error().message()
                    );
                }
            }(std::move(*stream), &router));
        }
        co_return {};
    });
}

auto server::Router::handle(DynStream connStream) const -> IoTask<void> {
    const DynHandler defaultHandler{ std::bind(&Router::onRequest404, this, std::placeholders::_1) };
    Http1Connection<DynBufIo> conn{ DynBufIo { std::move(connStream) } };
    while (true) {
        ILIAS_CO_TRY(auto stream, co_await conn.recvStream());

        RequestParts parts{};
        ILIAS_CO_TRYV(co_await stream.readRequest(parts.method, parts.uri, parts.headers));
        MINIHTTP_INFO("server::Router: {} {}", toString(parts.method), parts.uri);

        auto reqMethod = parts.method;
        auto handler = findHandler(reqMethod, parts.path());
        if (!handler) {
            handler = &defaultHandler;
        }

        Request request {
            .parts = std::move(parts),
            .body  = BodyStream { stream },
        };

        // Call the handler, we need pattern matching :(
        std::optional<Response> response_;
        if (auto h = std::get_if<detail::DynAsyncHandler>(handler)) {
            response_ = co_await (*h)(std::move(request));
        } 
        else {
            auto hh = std::get_if<detail::DynSyncHandler>(handler);
            response_ = (*hh)(std::move(request));
        }
        auto &response = *response_;


        // Check in this kind of status, did we need to reply the body
        // https://www.rfc-editor.org/info/rfc7230/
        bool noBody = (reqMethod == Method::Head) ||
                      (toKind(response.status) == StatusKind::Informational) ||
                      (response.status == Status::NoContent) ||
                      (response.status == Status::NotModified);

        if (!noBody &&
            !response.headers.contains(Headers::ContentLength) &&
            !response.headers.contains(Headers::TransferEncoding))
        {
            if (auto len = response.body.contentLength()) {
                response.headers.append(Headers::ContentLength, std::to_string(*len));
            }
        }

        ILIAS_CO_TRYV(co_await stream.writeResponse(response.status, response.headers));
        if (!noBody && response.body) {
            ILIAS_CO_TRYV(co_await response.body.writeTo(stream));
        }
        ILIAS_CO_TRYV(co_await stream.writeEnd());
        ILIAS_CO_TRYV(co_await stream.flush());

        // Hand off the upgraded transport stream (e.g. WebSocket) and exit HTTP/1.1 loop
        if (response.status == Status::SwitchingProtocols && response.onUpgrade) {
            stream.close();
            auto transport = conn.detach();
            co_await response.onUpgrade(std::move(transport));
            co_return {};
        }
    }
}

inline 
auto server::Router::findHandler(Method method, std::string_view path) const -> const DynHandler * {
    if (!path.starts_with('/') || path.contains("//")) {
        return nullptr;
    }
    path.remove_prefix(1);
    if (!path.empty() && path.ends_with('/')) {
        path.remove_suffix(1);
    }

    const TrieNode *curNode = &mRoot;
    const DynHandler *fallback = nullptr;
    auto updateFallback = [&](const TrieNode *node) {
        if (node->wildcard) {
            if (auto it = node->wildcard->handlers.find(method); it != node->wildcard->handlers.end()) {
                fallback = &it->second;
            }
        }
    };

    if (!path.empty()) {
        for (auto subRange : std::views::split(path, '/')) {
            updateFallback(curNode);
            auto subPath = std::string_view { subRange.begin(), subRange.end() };
            auto it = curNode->children.find(subPath);
            if (it == curNode->children.end()) {
                return fallback;
            }
            curNode = &it->second;
        }
    }
    if (auto it = curNode->handlers.find(method); it != curNode->handlers.end()) {
        return &it->second;
    }
    updateFallback(curNode);
    return fallback;
}

inline 
auto server::Router::onRequest404(Request) const -> Response {
    return Response::fromStatus(Status::NotFound)
        .withHeader(Headers::ContentType, "text/html; charset=utf-8")
        .withBody(Body::from("<html>404 Not Found</html>"));
}


} // namespace minihttp