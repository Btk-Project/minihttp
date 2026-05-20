#pragma once

#include <minihttp/defines.hpp>
#include <minihttp/headers.hpp>
#include <minihttp/method.hpp>
#include <minihttp/url.hpp>
#include <ilias/io.hpp>

namespace minihttp::client {

class Client;

/**
 * @brief The Http request send to the server
 * 
 */
class Request {
public:
    /**
     * @brief Construct a new Request object
     * 
     * @param method The method of the request
     * @param url The url of the request
     * @param headers The extra headers of the request
     */
    explicit Request(Method method, Url url, Headers headers = {}) : mMethod(method), mUrl(std::move(url)), mHeaders(std::move(headers)) {}
    Request(const Request &) = delete;
    Request(Request &&) = default;

    /**
     * @brief Set the Method object
     * 
     * @param m The method of the request
     * @return Request & 
     */
    auto setMethod(Method m) -> Request & { mMethod = m; return *this; }

    // Getter
    auto url() const -> const Url & { return mUrl; }
    auto method() const -> Method { return mMethod; }
    auto stream() const -> bool { return mStream; }
    auto body() const -> Buffer { return mBody; }
    auto headers() const -> const Headers & { return mHeaders; }

    // No-const Getter
    auto url() -> Url & { return mUrl; }
    auto headers() -> Headers & { return mHeaders; }

    // Setter
    auto setStream(bool stream) -> Request & { mStream = stream; return *this; }

    /**
     * @brief Create an http GET request
     * 
     * @param url The url
     * @return Request 
     */
    static auto get(Url url) -> Request { return Request {Method::Get, std::move(url)}; }
    static auto post(Url url) -> Request { return Request {Method::Post, std::move(url)}; }
private:
    Method  mMethod;
    Url     mUrl;
    Headers mHeaders;
    bool    mStream = false;
    std::vector<std::byte> mBody; // The body of the request
};

} // namespace minihttp::client