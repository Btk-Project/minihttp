#pragma once

#include <minihttp/client/response.hpp>
#include <minihttp/client/request.hpp>
#include <minihttp/defines.hpp>
#include <minihttp/headers.hpp>
#include <minihttp/error.hpp>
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
    std::shared_ptr<Impl> d;
};

} // namespace minihttp::client