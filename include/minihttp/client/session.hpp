#pragma once

#include <minihttp/client/response.hpp>
#include <minihttp/client/request.hpp>
#include <minihttp/defines.hpp>
#include <minihttp/headers.hpp>
#include <minihttp/error.hpp>
#include <memory>

namespace minihttp::client {

/**
 * @brief Http client session, manage the connection, it is refcounted
 * 
 */
class Session {
public:
    Session() = default;
    Session(const Session &) = default;
    Session(Session &&) = default;

    auto get(Request request) -> IoTask<Response>;
private:
    auto send(this Session self, Request request) -> IoTask<Response>;

    struct Impl;
    std::shared_ptr<Impl> d;
};


} // namespace minihttp::client