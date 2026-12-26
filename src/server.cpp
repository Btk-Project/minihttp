#include <minihttp/server.hpp>

namespace minihttp {
    
auto server::serve(IoGenerator<ilias::DynStream> listener, Router router) -> IoTask<void> {
    co_return co_await ilias::TaskScope::enter([&](auto &scope) -> IoTask<void> {
        ILIAS_FOR_AWAIT(auto &stream, listener) {
            if (!stream) {
                continue;
            }

            scope.spawn([](auto stream, auto router) -> Task<void> {
                if (auto res = co_await router->handle(std::move(stream)); !res) {
#if !defined(NDEBUG)
                    auto err = res.error();
                    ::fprintf(stderr, "[minihttp] conn close by %s => %s\n", err.category().name(), err.message().c_str());
#endif // NDEBUG
                }
            }(std::move(*stream), &router));
        }
        co_return {};
    });
}

auto server::Router::handle(DynStream connStream) -> IoTask<void> {
    auto defaultHandler = DynHandler { std::bind(&Router::onRequest404, this, std::placeholders::_1) };
    auto conn = Http1Connection { ilias::BufStream {std::move(connStream)} };
    auto headers = Headers {};
    auto method = Method {};
    auto fullPath = std::string {};
    while (true) {
        auto stream = co_await conn.recvStream();
        if (!stream) {
            co_return Err(stream.error());
        }
        headers.clear();
        fullPath.clear();
        ILIAS_CO_TRYV(co_await stream->readRequest(method, fullPath, headers));

#if !defined(NDEBUG)
        ::fprintf(stderr, "[minihttp] %s: %s\n", toString(method).data(), fullPath.c_str());
#endif // NDEBUG

        // Process the path if it has params
        auto path = std::string_view { fullPath };
        auto params = std::string_view {};
        if (auto pos = path.find('?'); pos != std::string_view::npos) {
            params = path.substr(pos + 1);
            path = path.substr(0, pos);
        }
        else {
        }

        // Try find the handler
        auto handler = findHandler(method, path);
        if (!handler) {
            handler = &defaultHandler;
        }

        // Invoke it
        auto request = Request {
            .method = method,
            .path = path,
            .params = params,
            .headers = headers,
            .content = BodyStream { *stream },
        };
        auto response = co_await (*handler)(request);
        ILIAS_CO_TRYV(co_await stream->writeResponse(response.status, response.headers));
        if (response.content) { // If the response has content
            ILIAS_FOR_AWAIT(auto &chunk, response.content) { // Write all the content
                if (!chunk) {
                    co_return Err(chunk.error());
                }
                ILIAS_CO_TRYV(co_await stream->writeAll(chunk->data));
                if (chunk->flush) {
                    ILIAS_CO_TRYV(co_await stream->flush());
                }
            }
        }
        ILIAS_CO_TRYV(co_await stream->writeEnd());
        ILIAS_CO_TRYV(co_await stream->flush());
    }
}

} // namespace minihttp