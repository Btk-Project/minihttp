#pragma once

#include <minihttp/client/response.hpp>
#include <minihttp/client/request.hpp>
#include <minihttp/url_stream.hpp>
#include <minihttp/defines.hpp>
#include <minihttp/headers.hpp>
#include <minihttp/error.hpp>
#include <minihttp/h1.hpp>
#include <ilias/tls.hpp>
#include <ilias/net.hpp>
#include <memory>
#include <map>

namespace minihttp::client {

/**
 * @brief Http client, manage the connection pool, it is refcounted
 * 
 */
class Client {
public:
    Client();
    Client(Client &&) = default;
    Client(const Client &) = default;

    /**
     * @brief Send an get request
     * 
     * @param url 
     * @param headers 
     * @return IoTask<Response> 
     */
    auto get(Url url) -> IoTask<Response> {
        return send(Request::get(std::move(url)));
    }

    /**
     * @brief Send the request to the target, wait for the response
     * 
     * @param request The request to send
     * @return IoTask<Response> 
     */
    auto send(Request request) -> IoTask<Response> {
        return sendImpl(*this, std::move(request));
    }
private:
    static auto sendImpl(Client self, Request request) -> IoTask<Response>;

    struct Impl;
    std::shared_ptr<Impl> d;
};

// Implementation
struct Client::Impl : public std::enable_shared_from_this<Impl> {
    using Connection = Http1Connection<UrlStream>;
    using Stream = Http1Stream<UrlStream>;

    // Mapping hostname: port to connection
    ilias::TaskScope scope;
    ilias::TlsContext tls;
    std::map<std::pair<std::string, uint16_t>, std::unique_ptr<Connection>, std::less<> > connections;

    auto open(const Url &url) -> IoTask<Stream>; // Open a connection to the target

    static auto make() -> std::shared_ptr<Impl>;
};

inline Client::Client() : d(Impl::make()) {}

inline auto Client::sendImpl(Client self, Request request) -> IoTask<Response> {
    auto &d = self.d;
    auto &url = request.url();

    // Check the url
    if (!url.hasAuthority() || !url.effectivePort()) {
        co_return Err(HttpError::BadUrl);
    }
    auto stream = ILIAS_CO_TRY(co_await d->open(url));

    // Send the request
    MINIHTTP_TRY(co_await stream.writeRequest(request.method(), url.requestTarget(), request.headers()));
    MINIHTTP_TRY(co_await stream.writeEnd());
    MINIHTTP_TRY(co_await stream.flush());

    // Read the response
    Headers rheaders {};
    Status  rstatus {};
    MINIHTTP_TRY(co_await stream.readResponse(rstatus, rheaders));

    // Build it as response
    std::vector<std::byte> body {};
    if (!request.stream()) {
        MINIHTTP_TRY(co_await stream.readToEnd(body));
        co_return Response {rstatus, std::move(rheaders), ilias::MemReader {std::move(body)}};
    }
    else {
        co_return Response {rstatus, std::move(rheaders), std::move(stream)};
    }
}

inline auto Client::Impl::open(const Url &url) -> IoTask<Stream> {
    // TODO: Manage the busy etc...
    auto host = url.host();
    auto port = url.effectivePort().value(); // We know it exists, checked 
    auto conn = static_cast<Connection *>(nullptr);

    if (auto it = connections.find(std::pair {host, port}); it != connections.end()) {
        conn = it->second.get();
    }
    else {
        UrlStream stream {tls, url};
        MINIHTTP_TRY(co_await stream.connect());
        auto [i, emplace] = connections.emplace(std::pair {host, port}, std::make_unique<Connection>(std::move(stream)));
        conn = i->second.get();
    }

    // Ok open a new stream
    co_return co_await conn->sendStream();
}

inline auto Client::Impl::make() -> std::shared_ptr<Impl> {
    constexpr auto async = [](Impl *d) -> Task<void> {
        co_await d->scope.shutdown();
        delete d;
    };
    constexpr auto deleter = [](Impl *d) {
        if (d->scope.empty()) {
            delete d;
            return;
        }
        // Need async cleanup
        ilias::spawn(async(d));
    };
    return {new Impl, deleter};
}

} // namespace minihttp::client