#pragma once

#include <minihttp/server/extensions.hpp>
#include <minihttp/core/headers.hpp>
#include <minihttp/core/method.hpp>
#include <minihttp/core/url.hpp>
#include <minihttp/defines.hpp>
#include <unordered_map>
#include <functional>
#include <string_view>
#include <string>

namespace minihttp::server {
namespace detail {

// Transparent string hash for unordered_map lookup with string_view
struct StringHash {
    using is_transparent = void;

    auto operator()(std::string_view str) const noexcept -> size_t {
        return std::hash<std::string_view>{}(str);
    }
};

} // namespace detail

using UrlParams  = std::unordered_map<std::string, std::string, detail::StringHash, std::equal_to<> >;
using BodyStream = StreamView;

/**
 * @brief Non-body metadata of an incoming HTTP request (method, URI, headers, extensions)
 * 
 */
struct RequestParts {
    Method      method = Method::Get;
    std::string uri;
    Headers     headers;
    Extensions  extensions;

    auto path() const noexcept -> std::string_view {
        auto view = std::string_view { uri };
        auto pos = view.find('?');
        return pos == std::string_view::npos ? view : view.substr(0, pos);
    }

    auto query() const noexcept -> std::string_view {
        auto view = std::string_view { uri };
        auto pos = view.find('?');
        return pos == std::string_view::npos ? std::string_view {} : view.substr(pos + 1);
    }
};

/**
 * @brief Incoming HTTP request combining RequestParts and the readable body stream
 * 
 */
struct Request {
    RequestParts parts;
    BodyStream   body;
};

} // namespace minihttp::server
