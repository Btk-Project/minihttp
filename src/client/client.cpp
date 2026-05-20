#include <minihttp/client/client.hpp>
#include <minihttp/url_stream.hpp>
#include <minihttp/h1.hpp>
#include <ilias/tls.hpp>
#include <ilias/net.hpp>
#include <map>

namespace minihttp::client {
    
// Implementation
struct Client::Impl : public std::enable_shared_from_this<Impl> {
    using Connection = Http1Connection<UrlStream>;
    using ConnectionPtr = std::unique_ptr<Connection>;
    using Stream = Http1Stream<UrlStream>;
    using Target = std::pair<std::string, uint16_t>; // Host: port

    ilias::TaskScope scope;
    ilias::TlsContext tls;
    std::map<Target, ConnectionPtr, std::less<> > pool; // The pool of connection
    size_t maxConnections = 10; // The max connections per target

    /**
     * @brief Open an connection to the target
     * 
     * @param url 
     * @return IoTask<Stream> 
     */
    auto open(const Url &url) -> IoTask<Stream>;

    /**
     * @brief Return a connection to the pool
     * 
     * @param conn 
     */
    auto returnConn(ConnectionPtr conn) -> void;

    static auto make() -> std::shared_ptr<Impl>;
};


struct ResponseWrapper {
    std::shared_ptr<Client::Impl> d; // Extend the lifetime
    Http1Stream<UrlStream> stream;

    // Readable
    auto read(ilias::MutableBuffer buffer) -> IoTask<size_t> {
        return stream.read(buffer);
    }
};

Client::Client() : d(Impl::make()) {}

auto Client::sendImpl(Client self, Request request) -> IoTask<Response> {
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
        co_return Response {rstatus, std::move(rheaders), ResponseWrapper {d, std::move(stream)} };
    }
}

auto Client::Impl::open(const Url &url) -> IoTask<Stream> {
    // TODO: Manage the busy etc...
    auto host = url.host();
    auto port = url.effectivePort().value(); // We know it exists, checked 
    auto conn = static_cast<Connection *>(nullptr);

    if (auto it = pool.find(std::pair {host, port}); it != pool.end()) {
        conn = it->second.get();
    }
    else {
        UrlStream stream {tls, url};
        MINIHTTP_TRY(co_await stream.connect());
        auto [i, emplace] = pool.emplace(std::pair {host, port}, std::make_unique<Connection>(std::move(stream)));
        conn = i->second.get();
    }

    // Ok open a new stream
    co_return co_await conn->sendStream();
}

auto Client::Impl::make() -> std::shared_ptr<Impl> {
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