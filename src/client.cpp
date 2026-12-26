#include <minihttp/core/url_stream.hpp>
#include <minihttp/core/h1.hpp>
#include <minihttp/client.hpp>
#include <minihttp/log.hpp>
#include <ilias/sync.hpp>
#include <ilias/tls.hpp>
#include <ilias/net.hpp>
#include <format>
#include <deque>
#include <map>

#if __has_include(<zlib.h>)
    #define MINIHTTP_ZLIB
    #include <zlib.h>
#endif

namespace minihttp::client {
namespace {

using HttpStream        = Http1Stream<ilias::BufStream<UrlStream> >;
using HttpConnection    = Http1Connection<ilias::BufStream<UrlStream> >;
using HttpConnectionPtr = std::unique_ptr<HttpConnection>;

struct Target {
    std::string scheme;
    std::string host;
    uint16_t    port = 0;
    std::string proxy;

    auto operator <=>(const Target &other) const noexcept = default;
    auto operator ==(const Target &other) const noexcept -> bool = default;

    // Formatting
    auto toString() const -> std::string {
        return std::format("{}://{}:{}", scheme, host, port);
    }
};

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

// Manage the connection pool for HTTP1.1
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

    explicit operator bool() const noexcept {
        return bool(d);
    }
};

#if defined(MINIHTTP_ZLIB)
// Handle the zgip opaquetly
template <typename T>
struct GzipWrapper {
    std::unique_ptr<::z_stream> stream; // Pin the stream in memory
    ilias::BufReader<T>         reader;    
    bool                        eof = false;

    GzipWrapper(T t) : reader(std::move(t)) {}
    GzipWrapper(GzipWrapper &&) = default;
    ~GzipWrapper() { close(); }

    auto close() {
        if (stream) {
            ::inflateEnd(stream.get());
            stream = nullptr;
        }
        reader = {};
    }

    // Readable
    auto read(ilias::MutableBuffer buffer) -> IoTask<size_t> {
        if (!reader || buffer.empty() || eof) {
            co_return 0; // EOF or no buffer
        }
        if (!stream) {
            auto s = std::make_unique<::z_stream>();
            if (::inflateInit2(s.get(), 16 + MAX_WBITS) != Z_OK) {
                MINIHTTP_ERROR("Failed to initialize the zlib stream");
                co_return Err(IoError::Other);
            }
            stream.swap(s);
        }
        if (stream->avail_in == 0) { // Try to fill the src buffer
            reader.consume(reader.buffer().size());
            auto rbuf = co_await reader.fill();
            if (!rbuf || rbuf->empty()) {
                co_return Err(rbuf.error_or(ilias::IoError::UnexpectedEOF));
            }
            stream->next_in = (Bytef*) rbuf->data();
            stream->avail_in = rbuf->size();
        }
        // Directly write to the buffer
        stream->next_out = (Bytef*) buffer.data();
        stream->avail_out = buffer.size();
        do {
            auto res = ::inflate(&*stream, Z_NO_FLUSH);
            if (res == Z_STREAM_ERROR || res == Z_NEED_DICT || res == Z_DATA_ERROR || res == Z_MEM_ERROR) {
                MINIHTTP_ERROR("Failed to inflate the data: {}", res);
                co_return Err(ilias::IoError::Other);             
            }
            if (res == Z_STREAM_END) {
                eof = true;
                break;
            }
        }
        while (stream->avail_out != 0 && stream->avail_in != 0); // Read until the dst buffer is full or EOF
        size_t readed = stream->next_out - (Bytef*) buffer.data(); //< Calculate the number of bytes readed
        co_return readed;
    }
};
#endif

} // namespace

// MARK: Client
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
    auto &headers = request.headers();

    // Prepare add cookie & Host to the request
    d->updateRequest(request);

    while (true) {
        // Check the url
        if (!url.hasAuthority() || !url.effectivePort()) {
            co_return Err(HttpError::BadUrl);
        }
        ILIAS_CO_TRY(auto res, co_await d->open(url));
        auto &[conn, pool] = res;
        auto guard = PoolSlotGuard {pool.get()};

        // Get the stream for sending
        ILIAS_CO_TRY(auto stream, co_await conn->sendStream());

        // Send the request
        MINIHTTP_INFO("Client::send: send request to {}", url.toString());
        ILIAS_CO_TRYV(co_await stream.writeRequest(request.method(), url.requestTarget(), request.headers()));
        if (!request.body().empty()) {
            ILIAS_CO_TRYV(co_await stream.writeAll(request.body()));
        }
        ILIAS_CO_TRYV(co_await stream.writeEnd());
        ILIAS_CO_TRYV(co_await stream.flush());

        // Read the response header
        Headers rheaders{};
        Status  rstatus{};
        ILIAS_CO_TRYV(co_await stream.readResponse(rstatus, rheaders));

        // Build it as response
        auto redirect = toKind(rstatus) == StatusKind::Redirection;
        auto streaming = [&]() -> bool {
            if (request.streaming()) {
                return true;
            }
            if (detail::containsToken(rheaders.value(Headers::ContentType), "text/event-stream")) {
                return true;
            }
            if (auto len = rheaders.contentLength(); len && *len > 1024 * 1024 * 50) { // >= 50MB..., too big
                return true;
            }
            return false;
        }();
        MINIHTTP_INFO("Client::send: send request to {} done, status: {}, header: {}", url.toString(), static_cast<int>(rstatus), rheaders);

        // Handle the streaming
        if (streaming && !redirect) {
            // Stream mode and not redirect
            ResponseWrapper wrapper{};
            wrapper.d = d;
            wrapper.pool = pool;
            wrapper.conn = std::move(conn);
            wrapper.stream = std::move(stream);
            guard.release(); // Release the guard
            co_return Response{rstatus, std::move(rheaders), std::move(wrapper)};
        }
        else {
            std::vector<std::byte> body{};
            ILIAS_CO_TRYV(co_await stream.readToEnd(body));
            guard.release(); // Release the guard
            stream.close();
            pool->returnConn(std::move(conn));

            // Do the redirect
            if (redirect) {
                auto location = rheaders.value(Headers::Location);
                if (location.empty()) {
                    co_return Err(HttpError::BadResponse);
                }
                url = url.resolved(location);

                // Update the headers host
                headers.remove(Headers::Host);
                headers.append(Headers::Host, url.host());
                MINIHTTP_INFO("Client::send: redirect to {}", url.toString());
                continue;
            }
            co_return Response{rstatus, std::move(rheaders), ilias::MemReader{std::move(body)}};
        }
    }
}

auto Client::setMaxConnections(size_t max) -> void {
    d->mMaxConnections = max;
}

auto Client::Impl::open(const Url &url) -> IoTask<std::pair<HttpConnectionPtr, std::shared_ptr<Pool> > > {
    // TODO: Manage the busy etc...
    auto target = Target {
        .scheme = std::string{url.scheme()},
        .host = std::string{url.host()},
        .port = url.effectivePort().value(), // We know it exists, checked
    };
    auto it = mPools.find(target);
    
    // Create a new pool if not exists
    if (it == mPools.end()) {
        MINIHTTP_INFO("Pool[{}]::open: create a new pool", target.toString());
        auto conn = std::make_shared<Pool>();
        auto [newIt, emplace] = mPools.emplace(target, conn);
        conn->maxConnections = mMaxConnections;
        conn->it = newIt;
        it = newIt;
    }

    auto pool = it->second;
    while (true) {
        if (!pool->idles.empty()) {
            auto conn = std::move(pool->idles.front());
            pool->idles.pop_front();
            MINIHTTP_INFO("Pool[{}]::takeConn: {} / {} idles now", target.toString(), pool->idles.size(), pool->connectionsCount);
            co_return std::pair {std::move(conn), pool};
        }
        if (pool->connectionsCount < pool->maxConnections) {
            // Create a new connection
            pool->connectionsCount++;
            UrlStream stream {mTls, url};
            PoolSlotGuard guard {pool.get()};
            ILIAS_CO_TRYV(co_await stream.connect());

            // Success
            auto conn = std::make_unique<HttpConnection>(ilias::BufStream {std::move(stream)});
            guard.release();
            MINIHTTP_INFO("Pool[{}]::open {} / {} idles now", target.toString(), pool->idles.size(), pool->connectionsCount);
            co_return std::pair {std::move(conn), pool};
        }
        // Wait for a connection
        MINIHTTP_INFO("Pool[{}]::open: wait for a connection idle", target.toString());
        co_await pool->available;
    }
}

auto Client::Impl::updateRequest(Request &request) -> void {
    auto &url = request.url();
    auto &headers = request.headers();

    // Update the headers
    headers.append(Headers::Host, url.host());


    // Support decompression
#if defined(MINIHTTP_ZLIB)
    headers.append(Headers::AcceptEncoding, "gzip");
#else
    headers.append(Headers::AcceptEncoding, "identity"); // Disable decompression
#endif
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
        MINIHTTP_INFO("Pool[{}]::returnConn: {} / {} idles now", it->first.toString(), idles.size(), connectionsCount);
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
    MINIHTTP_INFO("Pool[{}]::releaseSlot: {} left", it->first.toString(), connectionsCount);
    available.set();
}

// MARK: Response
Response::Response(Status status, Headers headers, ilias::DynReadable reader) : mStatus(status), mHeaders(std::move(headers)), mReader(std::move(reader)) {

#if defined(MINIHTTP_ZLIB)
    if (mHeaders.value(Headers::ContentEncoding) == "gzip") { // Add an extra gzip wrapper
        mReader = GzipWrapper {std::move(mReader)};
    }
#endif // defined(MINIHTTP_ZLIB)

}


} // namespace minihttp::client