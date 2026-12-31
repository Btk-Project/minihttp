#pragma once

#include <minihttp/server/extract.hpp>
#include <minihttp/core/ws.hpp>
#include <minihttp/detail/str.hpp>
#include <minihttp/log.hpp>

#include <type_traits>
#include <concepts>
#include <string>
#include <utility>

namespace minihttp::server::extract {

using ServerWebSocket = WebSocket<DynBufIo>;

/**
 * @brief Extractor for upgrading an HTTP/1.1 connection to WebSocket (RFC 6455)
 * 
 */
class WebSocketUpgrade {
public:
    explicit WebSocketUpgrade(std::string acceptKey, std::string protocol = {}) :
        mAcceptKey(std::move(acceptKey)),
        mProtocol(std::move(protocol))
    {}

    WebSocketUpgrade(const WebSocketUpgrade &) = delete;
    WebSocketUpgrade(WebSocketUpgrade &&) = default;

    /**
     * @brief Select a Sec-WebSocket-Protocol to echo back in the 101 response
     * 
     */
    auto protocol(std::string proto) && -> WebSocketUpgrade {
        mProtocol = std::move(proto);
        return std::move(*this);
    }

    /**
     * @brief Finalize the handshake response and register the async WebSocket session callback
     * 
     * @tparam Fn Callable taking ServerWebSocket and returning Task<void> or IoTask<void>
     */
    template <typename Fn>
        requires (std::invocable<Fn, ServerWebSocket> &&
                 (std::same_as<std::invoke_result_t<Fn, ServerWebSocket>, Task<void> > ||
                  std::same_as<std::invoke_result_t<Fn, ServerWebSocket>, IoTask<void> >))
    auto onUpgrade(Fn &&callback) && -> Response {
        using Ret = std::invoke_result_t<Fn, ServerWebSocket>;
        auto resp = Response::fromStatus(Status::SwitchingProtocols)
            .withHeader("Upgrade", "websocket")
            .withHeader(Headers::Connection, "Upgrade")
            .withHeader("Sec-WebSocket-Accept", mAcceptKey);

        if (!mProtocol.empty()) {
            resp.headers.append("Sec-WebSocket-Protocol", mProtocol);
        }

        resp.onUpgrade = [cb = std::forward<Fn>(callback)](DynBufIo stream) mutable -> Task<void> {
            auto ws = ServerWebSocket::fromUpgraded(std::move(stream), /*isClient=*/false);
            if constexpr (std::same_as<Ret, IoTask<void> >) {
                if (auto res = co_await cb(std::move(ws)); !res) {
                    MINIHTTP_INFO("WebSocketUpgrade: session closed with {} => {}",
                        res.error().category().name(),
                        res.error().message()
                    );
                }
            }
            else {
                co_await cb(std::move(ws));
            }
        };
        return resp;
    }

    auto operator =(const WebSocketUpgrade &) -> WebSocketUpgrade & = delete;
    auto operator =(WebSocketUpgrade &&) -> WebSocketUpgrade & = default;
private:
    std::string mAcceptKey;
    std::string mProtocol;
};

template <>
struct FromRequestParts<WebSocketUpgrade> {
    static auto from(RequestParts &parts) -> ExtractTask<WebSocketUpgrade> {
        if (parts.method != Method::Get) {
            co_return Err(makeRejection(Status::MethodNotAllowed, "WebSocket upgrade requires GET"));
        }
        if (!minihttp::detail::containsToken(parts.headers.value(Headers::Connection), "upgrade")) {
            co_return Err(makeRejection(Status::UpgradeRequired, "Missing Connection: Upgrade header"));
        }
        if (!minihttp::detail::containsToken(parts.headers.value("Upgrade"), "websocket")) {
            co_return Err(makeRejection(Status::UpgradeRequired, "Missing Upgrade: websocket header"));
        }
        if (parts.headers.value("Sec-WebSocket-Version") != "13") {
            co_return Err(makeRejection(Status::BadRequest, "Unsupported Sec-WebSocket-Version"));
        }
        auto key = parts.headers.value("Sec-WebSocket-Key");
        if (key.empty()) {
            co_return Err(makeRejection(Status::BadRequest, "Missing Sec-WebSocket-Key header"));
        }
        co_return WebSocketUpgrade { ws::computeAcceptKey(key) };
    }
};

} // namespace minihttp::server::extract
