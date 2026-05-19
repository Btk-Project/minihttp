#pragma once

#include <minihttp/detail/str.hpp>
#include <minihttp/defines.hpp>
#include <charconv>
#include <optional>
#include <cassert>
#include <cstdint>
#include <vector>
#include <ranges>
#include <cctype>
#include <string>

namespace minihttp {

/**
 * @brief Wrapper of url string like https://google.com/xxxx, interface like QUrl
 *
 * This class stores path/query/fragment in encoded form. Use encodeComponent()
 * before assigning decoded user input into a component, and decodeComponent()
 * when decoded text is needed.
 */
class Url {
public:
    /**
     * @brief Construct a new Url object
     *
     * @param str The valid url string (it should be encoded)
     */
    Url(std::string_view str);

    /**
     * @brief Construct a new Url object
     *
     * @param str The valid url string (it should be encoded)
     */
    template <typename T> requires(std::convertible_to<T, std::string_view>)
    Url(T &&str) : Url(std::string_view {std::forward<T>(str)}) {}

    /**
     * @brief Construct a new Url object by copy
     *
     */
    Url(const Url &) = default;

    /**
     * @brief Construct a new empty Url object
     *
     */
    Url() = default;

    /**
     * @brief Check the url is empty
     *
     * @return true
     * @return false
     */
    auto empty() const -> bool;

    /**
     * @brief Check all components are valid
     *
     * @return true
     * @return false
     */
    auto isValid() const -> bool;

    /**
     * @brief Check the url is relative
     *
     * @return true
     * @return false
     */
    auto isRelative() const -> bool;

    /**
     * @brief Check the url has authority part, like //host[:port]
     *
     * @return true
     * @return false
     */
    auto hasAuthority() const -> bool;

    /**
     * @brief Check the url has query part, even if query is empty
     *
     * @return true
     * @return false
     */
    auto hasQuery() const -> bool;

    /**
     * @brief Check the url has fragment part, even if fragment is empty
     *
     * @return true
     * @return false
     */
    auto hasFragment() const -> bool;

    /**
     * @brief Get the scheme of the url
     *
     * @return std::string_view
     */
    auto scheme() const -> std::string_view;

    /**
     * @brief Get the query of the url, encoded
     *
     * @return std::string_view
     */
    auto query() const -> std::string_view;

    /**
     * @brief Get the host of the url
     *
     * @return std::string_view
     */
    auto host() const -> std::string_view;

    /**
     * @brief Get the path of the url, encoded
     *
     * @return std::string_view
     */
    auto path() const -> std::string_view;

    /**
     * @brief Get the fragment of the url, encoded
     *
     * @return std::string_view
     */
    auto fragment() const -> std::string_view;

    /**
     * @brief Get the port of the url
     *
     * @return std::optional<uint16_t> (nullopt if not set)
     */
    auto port() const -> std::optional<uint16_t>;

    /**
     * @brief Get the effective port, 80 for http and 443 for https
     *
     * @return std::optional<uint16_t> (nullopt if unknown)
     */
    auto effectivePort() const -> std::optional<uint16_t>;

    /**
     * @brief Get the request target used by HTTP request line
     *
     * @return std::string
     */
    auto requestTarget() const -> std::string;

    /**
     * @brief Resolve the relative url to the absolute url (if arg is not relative, just return it)
     *
     * @param relative
     * @return Url
     */
    auto resolved(const Url &relative) const -> Url;

    /**
     * @brief Make the url to the string (encoded)
     *
     * @return std::string
     */
    auto toString() const -> std::string;

    /**
     * @brief Set the Scheme object, must be ascii
     *
     * @param scheme
     */
    auto setScheme(std::string_view scheme) -> void;

    /**
     * @brief Set the Query object, must be url-encoded(percent encoding) string.
     *
     * @param query
     */
    auto setQuery(std::string_view query) -> void;

    /**
     * @brief Set the Host object
     *
     * @param host
     */
    auto setHost(std::string_view host) -> void;

    /**
     * @brief Set the Path object, must be url-encoded(percent encoding) string.
     *
     * @param path
     */
    auto setPath(std::string_view path) -> void;

    /**
     * @brief Set the Port object, in range 0 - 65535
     *
     * @param port
     */
    auto setPort(std::optional<uint16_t> port) -> void;

    /**
     * @brief Set the Fragment object, must be url-encoded(percent encoding) string.
     *
     * @param fragment
     */
    auto setFragment(std::string_view fragment) -> void;

    /**
     * @brief Clear the url, set all to default like Url{}
     * 
     */
    auto clear() -> void;

    // Operators...
    auto operator =(const Url &) -> Url & = default;
    auto operator =(Url &&) -> Url & = default;
    auto operator ==(const Url &other) const -> bool = default;
    auto operator <=>(const Url &other) const = default;

    /**
     * @brief Encode the string to url-encoded(percent encoding) string.
     * @note char not in 'a' - 'z' and 'A' - 'Z' and '0' - '9' and '-' and '.' and '_' and '~' will be encoded.
     *
     * @param str
     * @return std::string
     */
    static auto encodeComponent(std::string_view str) -> std::string;

    /**
     * @brief Decode the url-encoded (percent encoding) string to original string.
     *
     * @param str
     * @return std::optional<std::string> (nullopt if invalid)
     */
    static auto decodeComponent(std::string_view str) -> std::optional<std::string>;

    /**
     * @brief Check the url is valid
     * 
     * @return true 
     * @return false 
     */
    explicit operator bool() const noexcept {
        return mValid;
    }
private:
    auto parse(std::string_view str) -> bool;
    auto parseAuthority(std::string_view authority) -> bool;
    auto checkValid() const -> bool;

    // https://user:pass@example.com:8080/search?q=test&page=1#result
    // | scheme | user:pass | host | port | path | query | fragment |
    // authority = user:pass@example.com:8080

    std::string mScheme;           //< The scheme of the url
    std::string mHost;             //< The host of the url
    std::optional<uint16_t> mPort; //< The port of the url
    std::string mPath;             //< The path of the url, encoded
    std::string mQuery;            //< The query of the url, encoded
    std::string mFragment;         //< The fragment of the url, encoded
    bool mHasAuthority = false;
    bool mHasQuery = false;
    bool mHasFragment = false;
    bool mValid = false;
};

inline Url::Url(std::string_view str) {
    parse(str);
}

inline auto Url::empty() const -> bool {
    return mScheme.empty() &&
           mHost.empty() &&
          !mPort &&
           mPath.empty() &&
           mQuery.empty() &&
           mFragment.empty() &&
          !mHasAuthority &&
          !mHasQuery &&
          !mHasFragment;
}

inline auto Url::isValid() const -> bool {
    return mValid;
}

inline auto Url::isRelative() const -> bool {
    return mScheme.empty();
}

inline auto Url::hasAuthority() const -> bool {
    return mHasAuthority;
}

inline auto Url::hasQuery() const -> bool {
    return mHasQuery;
}

inline auto Url::hasFragment() const -> bool {
    return mHasFragment;
}

inline auto Url::scheme() const -> std::string_view {
    return mScheme;
}

inline auto Url::host() const -> std::string_view {
    return mHost;
}

inline auto Url::port() const -> std::optional<uint16_t> {
    return mPort;
}

inline auto Url::effectivePort() const -> std::optional<uint16_t> {
    if (mPort) {
        return mPort;
    }
    if (mScheme == "http") {
        return 80;
    }
    if (mScheme == "https") {
        return 443;
    }
    if (mScheme == "ftp") {
        return 21;
    }
    if (mScheme == "ws") {
        return 80;
    }
    if (mScheme == "wss") {
        return 443;
    }
    return std::nullopt;
}

inline auto Url::query() const -> std::string_view {
    return mQuery;
}

inline auto Url::path() const -> std::string_view {
    if (mPath.empty() && mHasAuthority) {
        return "/";
    }
    return mPath;
}

inline auto Url::fragment() const -> std::string_view {
    return mFragment;
}

inline auto Url::requestTarget() const -> std::string {
    std::string output;
    if (mPath.empty()) {
        output += "/";
    }
    else {
        output += mPath;
    }
    if (mHasQuery) {
        output += '?';
        output += mQuery;
    }
    return output;
}

inline auto Url::resolved(const Url &rel) const -> Url {
    // Convert xxx/../aaa to aaa
    auto removeDotSegments = [](std::string_view path) -> std::string {
        std::vector<std::string_view> segments;
        bool absolute = !path.empty() && path.front() == '/';
        bool trailingSlash = !path.empty() && path.back() == '/';
        for (auto range : std::views::split(path, '/')) {
            auto segment  = std::string_view {range.begin(), range.end()};

            // Check each segments
            if (segment == "." || segment.empty()) {
                continue;
            }
            if (segment == "..") {
                if (!segments.empty()) {
                    segments.pop_back();
                }
                continue;
            }
            segments.push_back(segment);
        }

        // Combine the segments
        std::string output;
        if (absolute) {
            output += '/';
        }
        for (auto segment : segments) {
            output += segment;
            output += '/';
        }
        if (!segments.empty()) {
            output.pop_back();
        }
        if (trailingSlash) {
            output += '/';
        }
        return output;
    };

    // Make '/xxx/yyy' and rel 'aaa' to '/xxx/aaa‘
    auto mergePaths = [](std::string_view path, std::string_view relPath, bool hasAuthority) -> std::string {
        if (hasAuthority && path.empty()) {
            std::string output = "/";
            output += relPath;
            return output;
        }

        std::string output {path};
        auto pos = output.find_last_of('/');
        if (pos == output.npos) {
            output.clear();
        }
        else {
            output.erase(pos + 1);
        }
        output += relPath;
        return output;
    };

    if (!rel.isRelative()) {
        return rel;
    }
    if (!isValid() || !rel.isValid()) {
        return Url {};
    }

    Url res;
    res.mScheme = mScheme;

    // other.com/a/../b?q=1
    if (rel.mHasAuthority) { // The rel has authority, just use the rel's authority, inherts the scheme
        res.mHasAuthority = true;
        res.mHost = rel.mHost;
        res.mPort = rel.mPort;
        res.mPath = removeDotSegments(rel.mPath);
        res.mQuery = rel.mQuery;
        res.mHasQuery = rel.mHasQuery;
    }
    else {
        res.mHasAuthority = mHasAuthority;
        res.mHost = mHost;
        res.mPort = mPort;

        if (rel.mPath.empty()) {
            res.mPath = mPath;
            if (rel.mHasQuery) {
                res.mQuery = rel.mQuery;
                res.mHasQuery = true;
            }
            else {
                res.mQuery = mQuery;
                res.mHasQuery = mHasQuery;
            }
        }
        else {
            if (!rel.mPath.empty() && rel.mPath.front() == '/') {
                res.mPath = removeDotSegments(rel.mPath);
            }
            else {
                res.mPath = removeDotSegments(mergePaths(mPath, rel.mPath, mHasAuthority));
            }
            res.mQuery = rel.mQuery;
            res.mHasQuery = rel.mHasQuery;
        }
    }

    res.mFragment = rel.mFragment;
    res.mHasFragment = rel.mHasFragment;
    res.mValid = res.checkValid();
    return res;
}

inline auto Url::toString() const -> std::string {
    std::string output;
    if (!mScheme.empty()) {
        output += mScheme;
        output += ':';
    }
    if (mHasAuthority) {
        output += "//";
        output += mHost;
        if (mPort) {
            char buffer[5] {}; // uint16 max is 65535
            auto [ptr, ec] = std::to_chars(buffer, buffer + sizeof(buffer), *mPort);
            output += ':';
            output += std::string_view {buffer, ptr};
        }
    }
    output += mPath;
    if (mHasQuery) {
        output += '?';
        output += mQuery;
    }
    if (mHasFragment) {
        output += '#';
        output += mFragment;
    }
    return output;
}

// Set
inline auto Url::setScheme(std::string_view scheme) -> void {
    mScheme = detail::toLower(scheme);
    mValid = checkValid();
}

inline auto Url::setHost(std::string_view host) -> void {
    mHost = detail::toLower(host);
    mHasAuthority = !mHost.empty();
    if (!mHasAuthority) {
        mPort = std::nullopt;
    }
    mValid = checkValid();
}

inline auto Url::setPort(std::optional<uint16_t> port) -> void {
    mPort = port;
}

inline auto Url::setPath(std::string_view path) -> void {
    mPath = path;
    mValid = checkValid();
}

inline auto Url::setQuery(std::string_view query) -> void {
    mQuery = query;
    mHasQuery = !query.empty();
    mValid = checkValid();
}

inline auto Url::setFragment(std::string_view fragment) -> void {
    mFragment = fragment;
    mHasFragment = !fragment.empty();
    mValid = checkValid();
}

// Parse Url
inline auto Url::parse(std::string_view str) -> bool {
    if (str.empty()) {
        return false;
    }

    // Parse the fragment
    auto hashPos = str.find('#');
    if (hashPos != str.npos) {
        mFragment = str.substr(hashPos + 1);
        mHasFragment = true;
        str = str.substr(0, hashPos);
    }

    // Pasrse the query
    auto queryPos = str.find('?');
    if (queryPos != str.npos) {
        mQuery = str.substr(queryPos + 1);
        mHasQuery = true;
        str = str.substr(0, queryPos);
    }

    // Check the authority
    auto slashPos = str.find('/');
    auto colonPos = str.find(':');
    if (colonPos != str.npos && (slashPos == str.npos || colonPos < slashPos)) {
        mScheme = detail::toLower(str.substr(0, colonPos));
        str = str.substr(colonPos + 1);
        if (!str.starts_with("//")) {
            clear();
            return false;
        }
        str = str.substr(2);
        mHasAuthority = true;
    }
    else if (str.starts_with("//")) {
        str = str.substr(2);
        mHasAuthority = true;
    }

    // Parse it
    if (mHasAuthority) {
        auto pathPos = str.find('/');
        auto authority = pathPos == str.npos ? str : str.substr(0, pathPos);
        if (!parseAuthority(authority)) {
            clear();
            return false;
        }
        mPath = pathPos == str.npos ? std::string{} : std::string{str.substr(pathPos)};
    }
    else {
        mPath = str;
    }

    if (!checkValid()) {
        clear();
        return false;
    }
    mValid = true;
    return true;
}

inline auto Url::parseAuthority(std::string_view authority) -> bool {
    if (authority.empty() || authority.find('@') != authority.npos) {
        return false;
    }

    std::string_view host;
    std::string_view port;
    if (authority.front() == '[') {
        auto end = authority.find(']');
        if (end == authority.npos) {
            return false;
        }
        host = authority.substr(0, end + 1);
        if (end + 1 < authority.size()) {
            if (authority[end + 1] != ':') {
                return false;
            }
            port = authority.substr(end + 2);
            if (port.empty()) {
                return false;
            }
        }
    }
    else {
        auto colon = authority.rfind(':');
        if (colon != authority.npos) {
            if (authority.find(':') != colon) {
                return false;
            }
            host = authority.substr(0, colon);
            port = authority.substr(colon + 1);
            if (port.empty()) {
                return false;
            }
        }
        else {
            host = authority;
        }
    }

    if (host.empty()) {
        return false;
    }

    mHost = detail::toLower(host);
    if (!port.empty()) {
        mPort = detail::parseInt<uint16_t>(port);
        if (!mPort) {
            return false;
        }
    }
    return true;
}

inline auto Url::checkValid() const -> bool {
    if (empty()) {
        return false;
    }
    if (!mScheme.empty()) { // Check the scheme
        if (!std::isalpha(mScheme.front())) {
            return false;
        }
        if (!std::all_of(mScheme.begin(), mScheme.end(), [](auto c) { return std::isalpha(c) || std::isdigit(c) || c == '+' || c == '-' || c == '.'; })) {
            return false;
        }
    }
    if (!mScheme.empty() && !mHasAuthority) {
        return false;
    }
    if (mHasAuthority) {
        // Check the host
        if (mHost.empty()) {
            return false;
        }
        if (!mPath.empty() && mPath.front() != '/') {
            return false;
        }
    }
    else if (!mHost.empty() || mPort) {
        return false;
    }

    // Check the content of the path
    auto check = [](std::string_view str, auto checker) -> bool {
        for (auto it = str.begin(); it != str.end();) {
            if (*it == '%') { // Is precent encoding, require 3 chars
                if (std::distance(it, str.end()) < 3) {
                    return false;
                }
                std::string_view num {it + 1, it + 2};
                if (!detail::parseInt<uint8_t>(num, 16)) {
                    return false;
                }
                it += 3;
                continue;
            }
            if (!checker(*it)) {
                return false;
            }
            ++it;
        }
        return true;
    };

    if (!check(mPath, detail::isPathChar)) {
        return false;
    }
    if (mHasQuery && !check(mQuery, detail::isQueryChar)) {
        return false;
    }
    if (mHasFragment && !check(mFragment, detail::isQueryChar)) { // Check Fragment use the same rule as query
        return false;
    }
    return true;
}

inline auto Url::clear() -> void {
    *this = {};
}

// Url encoding
inline auto Url::encodeComponent(std::string_view str) -> std::string {
    std::string out;
    out.reserve(str.size());
    for (auto ch : str) {
        if (detail::isSafeChar(ch)) {
            out.push_back(ch);
            continue;
        }
        char buf[2] {};
        auto [ptr, ec] = std::to_chars(buf, buf + 2, std::bit_cast<uint8_t>(ch), 16);
        assert(ec == std::errc {});
        if (ptr == buf + 1) { // Only one digit, prepend a 0
            buf[1] = std::toupper(buf[0]);
            buf[0] = '0';
        }
        else {
            buf[1] = std::toupper(buf[1]);
            buf[0] = std::toupper(buf[0]);
        }

        out.push_back('%');
        out.append(buf, 2);
    }
    return out;
}

inline auto Url::decodeComponent(std::string_view str) -> std::optional<std::string> {
    std::string out;
    out.reserve(str.size());
    for (auto it = str.begin(); it != str.end(); ) {
        auto c = *it;
        ++it;
        if (c != '%') {
            out.push_back(c);
            continue;
        }
        if (std::distance(it, str.end()) < 2) {
            return std::nullopt;
        }
        auto ch = detail::parseInt<uint8_t>(std::string_view {it, it + 2}, 16);
        if (!ch) {
            return std::nullopt;
        }
        out.push_back(std::bit_cast<char>(*ch));
        it += 2;
    }
    return out;
}

} // namespace minihttp
