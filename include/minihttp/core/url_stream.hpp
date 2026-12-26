#pragma once

#include <minihttp/core/url.hpp>
#include <minihttp/defines.hpp>
#include <ilias/net.hpp>
#include <ilias/tls.hpp>
#include <ilias/io.hpp>
#include <stdexcept>
#include <cstdint>
#include <variant>

namespace minihttp {

/**
 * @brief The url stream class, it takes a url and connect to it, and provide a stream to read from and write to
 * 
 */
class UrlStream final : public ilias::StreamExt<UrlStream> {
public:
    UrlStream() = default;
    UrlStream(const UrlStream &) = delete;
    UrlStream(UrlStream &&) = default;
    ~UrlStream() = default;

    /**
     * @brief Construct a new Url Stream object
     * 
     * @param url The url to connect to
     */
    UrlStream(const Url &url) : mHost(url.host()), mPort(url.effectivePort().value_or(0)) {
        if (url.scheme() == "https") {
            mTls = true;
        }
        if (url.scheme() == "wss") {
            mTls = true;
        }
    }

    /**
     * @brief Construct a new Url Stream object
     * 
     * @param ctxt The Tls context to use
     * @param url The url to connect to
     */
    UrlStream(ilias::TlsContext &ctxt, const Url &url) : UrlStream(url) { mTlsCtxt = &ctxt; }

    /**
     * @brief Do the connect to the url
     * 
     * @return IoTask<void> 
     */
    auto connect() -> IoTask<void> {
        if (!std::holds_alternative<std::monostate>(mStorage)) {
            co_return {}; // Already connected
        }
        if (mTls && !mTlsCtxt) {
            co_return Err(IoError::ProtocolNotSupported); // No tls context
        }
        if (mHost.empty() || mPort == 0) {
            co_return Err(IoError::InvalidArgument);
        }
        // Then do the connect
        auto addr = co_await ilias::AddressInfo::fromHostname(mHost, std::to_string(mPort));
        if (!addr) {
            co_return Err(addr.error());
        }

        ilias::TcpStream tcp;
        std::error_code lastErr;
        for (auto endpoint : addr->endpoints()) {
            auto res = co_await ilias::TcpStream::connect(endpoint);
            if (!res) {
                lastErr = res.error();
                continue;
            }
            tcp = std::move(res.value());
            break;
        }
        if (!tcp) {
            co_return Err(lastErr);
        }
        if (!mTls) { // Done
            mStorage = std::move(tcp);
            co_return {};
        }
        // We need to do the tls handshake
        ilias::TlsStream stream {*mTlsCtxt, std::move(tcp)};
        stream.setHostname(mHost);
        if (auto res = co_await stream.handshake(ilias::TlsRole::Client); !res) {
            co_return Err(res.error());
        }
        mStorage = std::move(stream);
        co_return {};
    }

    // Readable
    auto read(MutableBuffer buffer) -> IoTask<size_t> {
        // Lazy connect
        const auto fn = [](auto self, MutableBuffer buffer) -> IoTask<size_t> {
            if (auto res = co_await self->connect(); !res) {
                co_return Err(res.error());
            }
            co_return co_await self->read(buffer);
        };
        const auto visitor = Overloads {
            [&](std::monostate) -> IoTask<size_t> {
                return fn(this, buffer);
            },
            [&](ilias::TcpStream &stream) -> IoTask<size_t> {
                return stream.read(buffer);
            },
            [&](ilias::TlsStream<ilias::TcpStream> &stream) -> IoTask<size_t> {
                return stream.read(buffer);  
            }
        };
        return std::visit(visitor, mStorage);
    }

    // Writable
    auto write(Buffer buffer) -> IoTask<size_t> {
        // Lazy connect
        const auto fn = [](auto self, Buffer buffer) -> IoTask<size_t> {
            if (auto res = co_await self->connect(); !res) {
                co_return Err(res.error());
            }
            co_return co_await self->write(buffer);
        };
        const auto visitor = Overloads {
            [&](std::monostate) -> IoTask<size_t> {
                return fn(this, buffer);
            },
            [&](ilias::TcpStream &stream) -> IoTask<size_t> {
                return stream.write(buffer);
            },
            [&](ilias::TlsStream<ilias::TcpStream> &stream) -> IoTask<size_t> {
                return stream.write(buffer);
            }
        };
        return std::visit(visitor, mStorage);
    }

    auto flush() -> IoTask<void> {
        constexpr auto visitor = Overloads {
            [](std::monostate) -> IoTask<void> {
                co_return Err(IoError::SocketIsNotConnected);
            },
            [](ilias::TcpStream &stream) -> IoTask<void> {
                return stream.flush() | ilias::toTask;
            },
            [](ilias::TlsStream<ilias::TcpStream> &stream) -> IoTask<void> {
                return stream.flush() | ilias::toTask;
            }
        };
        return std::visit(visitor, mStorage);
    }

    auto shutdown() -> IoTask<void> {
        constexpr auto visitor = Overloads {
            [](std::monostate) -> IoTask<void> {
                co_return Err(IoError::SocketIsNotConnected);
            },
            [](ilias::TcpStream &stream) -> IoTask<void> {
                return stream.shutdown() | ilias::toTask;
            },
            [](ilias::TlsStream<ilias::TcpStream> &stream) -> IoTask<void> {
                return stream.shutdown() | ilias::toTask;
            }
        };
        return std::visit(visitor, mStorage);
    }

    // Layered
    auto nextLayer() -> ilias::TcpStream & {
        constexpr auto visitor = Overloads {
            [](std::monostate) -> ilias::TcpStream & {
                throw std::runtime_error("Socket is not connected");
            },
            [](ilias::TcpStream &stream) -> ilias::TcpStream & {
                return stream;
            },
            [](ilias::TlsStream<ilias::TcpStream> &stream) -> ilias::TcpStream & {
                return stream.nextLayer();
            },
        };
        return std::visit(visitor, mStorage);
    }

    // Config
    auto setTlsContext(ilias::TlsContext &context) -> void {
        mTlsCtxt = &context;
    }

    // Assign
    auto operator =(UrlStream &&other) -> UrlStream & = default;

    // Check if the stream is connected
    explicit operator bool() const noexcept {
        return !std::holds_alternative<std::monostate>(mStorage);
    }
private:
    std::variant<
        std::monostate, // Empty state
        ilias::TcpStream, // Http & ws
        ilias::TlsStream<ilias::TcpStream> // Https & wss
    > mStorage;

    ilias::TlsContext *mTlsCtxt = nullptr;
    std::string   mHost {};
    std::uint16_t mPort {};
    bool          mTls {}; // Require Tls ?
};

} // namespace minihttp