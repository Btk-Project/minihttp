#pragma once

#include <minihttp/client/response.hpp>
#include <minihttp/client/request.hpp>
#include <minihttp/core/url.hpp>
#include <minihttp/defines.hpp>
#include <memory>

namespace minihttp::client {

/**
 * @brief Http client, manage the connection pool, it is refcounted
 * 
 */
class Client {
public:
    struct Impl;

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
     * @brief Send an head request
     * 
     * @param url 
     * @return IoTask<Response> 
     */
    auto head(Url url) -> IoTask<Response> {
        return send(Request::head(std::move(url)));
    }

    /**
     * @brief Send a post request
     * 
     * @param url The url to send the request to
     * @param body The body of the request (it will be copy into internal buffer)
     * @return IoTask<Response> 
     */
    auto post(Url url, std::string_view body = {}) -> IoTask<Response> {
        return send(Request::post(std::move(url)).body(body));
    }

    /**
     * @brief Send the request to the target, wait for the response
     * 
     * @param request The request to send
     * @return IoTask<Response> 
     */
    auto send(this Client self, Request request) -> IoTask<Response>;

    /**
     * @brief Set the Max Connections limit for a single domain
     * 
     * @param maxConn 
     */
    auto setMaxConnections(size_t maxConn) -> void;
private:
    std::shared_ptr<Impl> d;
};

inline auto Request::send(this Request self, Client &client) -> IoTask<Response> {
    return client.send(std::move(self));
}

} // namespace minihttp::client