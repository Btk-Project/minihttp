#pragma once

#include <minihttp/core/headers.hpp>
#include <minihttp/core/method.hpp>
#include <minihttp/core/url.hpp>
#include <minihttp/defines.hpp>
#include <ilias/io.hpp>

namespace minihttp::client {

// Forward declaration
class Client;
class Response;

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

    // Getter
    auto url() const -> const Url & { return mUrl; }
    auto method() const -> Method { return mMethod; }
    auto body() const -> Buffer { return mBody; }
    auto streaming() const -> bool { return mStreaming; }
    auto headers() const -> const Headers & { return mHeaders; }

    // No-const Getter
    auto url() -> Url & { return mUrl; }
    auto headers() -> Headers & { return mHeaders; }

    // Builder method, used for chaining
    /**
     * @brief Set the url object
     * 
     * @param url The url of the request
     */
    template <typename Self>
    auto url(this Self &&self, Url url) -> auto && { self.mUrl = std::move(url); return std::forward_like<Self>(self); }

    /**
     * @brief Set the Method object
     * 
     * @param m The method of the request
     */
    template <typename Self>
    auto method(this Self &&self, Method m) -> auto && { self.mMethod = m; return std::forward_like<Self>(self); }

    /**
     * @brief Set the streaming on / off
     * 
     * @param s The streaming on / off
     */
    template <typename Self>
    auto streaming(this Self &&self, bool s) -> auto && { self.mStreaming = s; return std::forward_like<Self>(self); } 

    /**
     * @brief Set the body of the request
     * 
     * @param b The body of the request
     */
    template <typename Self>
    auto body(this Self &&self, Buffer b) -> auto && { self.mBody.assign(b.begin(), b.end()); return std::forward_like<Self>(self); }

    /**
     * @brief Set the body of the request
     * 
     * @param b The body of the request
     */
    template <typename Self>
    auto body(this Self &&self, std::string_view s) -> auto && { return std::forward_like<Self>(self).body(ilias::makeBuffer(s)); }

    /**
     * @brief Set an single header
     * 
     * @param key 
     * @param value 
     * @return Self&& 
     */
    template <typename Self>
    auto header(this Self &&self, std::string_view key, std::string_view value) -> auto && { self.mHeaders.append(key, value); return std::forward_like<Self>(self); }

    /**
     * @brief Set an single header
     * 
     * @param key 
     * @param value 
     * @return Self&& 
     */
    template <typename Self>
    auto header(this Self &&self, Headers::WellKnownHeader key, std::string_view value) -> auto && { self.mHeaders.append(key, value); return std::forward_like<Self>(self); }

    /**
     * @brief Send the request to the server
     * 
     * @param self 
     * @param client 
     */
    auto send(this Request self, Client &client) -> IoTask<Response>;

    /**
     * @brief Create an http GET request
     * 
     * @param url The url
     * @return Request 
     */
    static auto get(Url url) -> Request { return Request {Method::Get, std::move(url)}; }
    static auto post(Url url) -> Request { return Request {Method::Post, std::move(url)}; }
    static auto head(Url url) -> Request { return Request {Method::Head, std::move(url)}; }
private:
    Method  mMethod;
    Url     mUrl;
    Headers mHeaders;
    bool    mStreaming = false;
    std::vector<std::byte> mBody; // The body of the request, TODO: use DynReadable + Seekable
};

} // namespace minihttp::client