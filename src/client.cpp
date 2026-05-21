#include <minihttp/client/client.hpp>
#include <minihttp/url_stream.hpp>
#include <minihttp/h1.hpp>
#include <ilias/sync.hpp>
#include <ilias/tls.hpp>
#include <ilias/net.hpp>
#include <deque>
#include <map>
#include "log.hpp"

namespace minihttp::client {
namespace {

using Target            = std::pair<std::string, uint16_t>; // Host: port
using HttpStream        = Http1Stream<UrlStream>;
using HttpConnection    = Http1Connection<UrlStream>;
using HttpConnectionPtr = std::unique_ptr<HttpConnection>;

struct Pool {
    std::map<Target, std::shared_ptr<Pool>, std::less<> >::iterator it; // The iterator of the pool
    std::deque<HttpConnectionPtr> idles; // Current idle connections
    ilias::Event available {ilias::Event::AutoClear}; // New idle connection or slot is available
    size_t connectionsCount = 0; // The num of the connections in pool
    size_t maxConnections = 8;

    /**
     * @brief Return a connection to the pool
     * 
     * @param conn 
     */
    auto returnConn(HttpConnectionPtr conn) -> void;

    /**
     * @brief Release one slot in the pool
     * 
     */
    auto releaseSlot() -> void;
};

struct PoolSlotGuard {
    Pool *pool;
    
    PoolSlotGuard(Pool *pool) : pool(pool) {}
    PoolSlotGuard(PoolSlotGuard &&other) : pool(other.release()) {}
    ~PoolSlotGuard() {
        if (pool) {
            pool->releaseSlot();
        }
    }

    auto release() -> Pool * {
        return std::exchange(pool, nullptr);
    }
};


struct ResponseWrapper {
    std::shared_ptr<Client::Impl> d; // Extend the lifetime
    std::shared_ptr<Pool> pool; // The connection in witch pool?
    HttpConnectionPtr conn;
    HttpStream        stream;

    ResponseWrapper() = default;
    ResponseWrapper(ResponseWrapper &&) = default;
    ~ResponseWrapper() { close(); }

    auto close() -> void {
        if (!d) {
            return;
        }
        stream.close(); // Close the stream
        pool->returnConn(std::move(conn));
        pool = nullptr;
        d = nullptr;
    }

    // Readable
    auto read(ilias::MutableBuffer buffer) -> IoTask<size_t> {
        if (!d) {
            co_return 0; // Already closed
        }
        auto res = co_await stream.read(buffer);
        if (res == 0) {
            close();   
        }
        co_return res;
    }
};

} // namespace

/**
 * @brief The hold client state
 * 
 */
class Client::Impl : public std::enable_shared_from_this<Impl> {
public:
    Impl() = default;

    /**
     * @brief Open an connection to the target
     * 
     * @param target
     * @return IoTask<HttpStream> 
     */
    auto open(const Url &url) -> IoTask<std::pair<HttpConnectionPtr, std::shared_ptr<Pool> > >;

    /**
     * @brief Mofiy the request for some necessary configuration (like Host, etc...)
     * 
     * @param request 
     */
    auto updateRequest(Request &request) -> void;

    static auto make() -> std::shared_ptr<Impl>;
private:
    ilias::TaskScope mScope;
    ilias::TlsContext mTls;
    std::map<Target, std::shared_ptr<Pool>, std::less<> > mPools; // The pool of connection
    size_t mMaxConnections = 10; // The max connections per target
friend class Client;
};

Client::Client() : d(Impl::make()) {
    MINIHTTP_INFO("Client::Client: TlsBackend {}", 
        d->mTls.backend() == ilias::TlsBackend::OpenSSL ? "OpenSSL" : "Schannel"
    );
}

auto Client::send(this Client self, Request request) -> IoTask<Response> {
    auto &d = self.d;
    auto &url = request.url();

    // Check the url
    if (!url.hasAuthority() || !url.effectivePort()) {
        co_return Err(HttpError::BadUrl);
    }
    d->updateRequest(request);

    auto [conn, pool] = ILIAS_CO_TRY(co_await d->open(url));
    auto guard = PoolSlotGuard {pool.get()};
    auto stream = ILIAS_CO_TRY(co_await conn->sendStream());

    // Send the request
    MINIHTTP_INFO("Client::send: send request to {}", url.toString());
    MINIHTTP_TRY(co_await stream.writeRequest(request.method(), url.requestTarget(), request.headers()));
    if (!request.body().empty()) {
        MINIHTTP_TRY(co_await stream.writeAll(request.body()));
    }
    MINIHTTP_TRY(co_await stream.writeEnd());
    MINIHTTP_TRY(co_await stream.flush());

    // Read the response header
    Headers rheaders {};
    Status  rstatus {};
    MINIHTTP_TRY(co_await stream.readResponse(rstatus, rheaders));
    MINIHTTP_INFO("Client::send: send request to {} done", url.toString());

    // Build it as response
    if (!request.streaming()) {
        std::vector<std::byte> body {};
        MINIHTTP_TRY(co_await stream.readToEnd(body));
        guard.release(); // Release the guard
        stream.close();
        pool->returnConn(std::move(conn));
        co_return Response {rstatus, std::move(rheaders), ilias::MemReader {std::move(body)}};
    }
    else {
        // Stream mode
        ResponseWrapper wrapper {};
        wrapper.d = d;
        wrapper.pool = pool;
        wrapper.conn = std::move(conn);
        wrapper.stream = std::move(stream);
        guard.release(); // Release the guard
        co_return Response {rstatus, std::move(rheaders), std::move(wrapper)};
    }
}

auto Client::setMaxConnections(size_t max) -> void {
    d->mMaxConnections = max;
}

auto Client::Impl::open(const Url &url) -> IoTask<std::pair<HttpConnectionPtr, std::shared_ptr<Pool> > > {
    // TODO: Manage the busy etc...
    auto host = url.host();
    auto port = url.effectivePort().value(); // We know it exists, checked 
    auto it = mPools.find(std::pair {host, port});
    
    // Create a new pool if not exists
    if (it == mPools.end()) {
        MINIHTTP_INFO("Pool[{}]::open: create a new pool", host);
        auto conn = std::make_shared<Pool>();
        auto [newIt, emplace] = mPools.emplace(std::pair {host, port}, conn);
        conn->maxConnections = mMaxConnections;
        conn->it = newIt;
        it = newIt;
    }

    auto pool = it->second;
    while (true) {
        if (!pool->idles.empty()) {
            auto conn = std::move(pool->idles.front());
            pool->idles.pop_front();
            MINIHTTP_INFO("Pool[{}]::takeConn: {} / {} idles now", host, pool->idles.size(), pool->connectionsCount);
            co_return std::pair {std::move(conn), pool};
        }
        if (pool->connectionsCount < pool->maxConnections) {
            // Create a new connection
            pool->connectionsCount++;
            UrlStream stream {mTls, url};
            PoolSlotGuard guard {pool.get()};
            MINIHTTP_TRY(co_await stream.connect());

            // Success
            auto conn = std::make_unique<HttpConnection>(std::move(stream));
            guard.release();
            MINIHTTP_INFO("Pool[{}]::open {} / {} idles now", host, pool->idles.size(), pool->connectionsCount);
            co_return std::pair {std::move(conn), pool};
        }
        // Wait for a connection
        MINIHTTP_INFO("Pool[{}]::open: wait for a connection idle", host);
        co_await pool->available;
    }
}

auto Client::Impl::updateRequest(Request &request) -> void {
    auto &url = request.url();
    auto &headers = request.headers();

    headers.append(Headers::Host, url.host());
}

auto Client::Impl::make() -> std::shared_ptr<Impl> {
    constexpr auto async = [](Impl *d) -> Task<void> {
        co_await d->mScope.shutdown();
        delete d;
    };
    constexpr auto deleter = [](Impl *d) {
        if (d->mScope.empty()) {
            delete d;
            return;
        }
        // Need async cleanup
        ilias::spawn(async(d));
    };
    return {new Impl, deleter};
}

auto Pool::returnConn(HttpConnectionPtr conn) -> void {
    if (conn && conn->isOpen()) { // Still valid
        idles.emplace_back(std::move(conn));
        MINIHTTP_INFO("Pool[{}]::returnConn: {} / {} idles now", it->first.first, idles.size(), connectionsCount);
        available.set();
    }
    else {
        releaseSlot();
    }
}

auto Pool::releaseSlot() -> void {
    if (connectionsCount > 0) {
        connectionsCount--;
    }
    MINIHTTP_INFO("Pool[{}]::releaseSlot: {} left", it->first.first, connectionsCount);
    available.set();
}


} // namespace minihttp::client