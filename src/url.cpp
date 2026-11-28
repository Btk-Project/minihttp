module;

#include <cassert>

module minihttp;

import :str;
import std;

namespace minihttp {
    
Url::Url(std::string_view str) {
    parse(str);
}

auto Url::empty() const -> bool {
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

auto Url::isValid() const -> bool {
    return mValid;
}

auto Url::isRelative() const -> bool {
    return mScheme.empty();
}

auto Url::hasAuthority() const -> bool {
    return mHasAuthority;
}

auto Url::hasQuery() const -> bool {
    return mHasQuery;
}

auto Url::hasFragment() const -> bool {
    return mHasFragment;
}

auto Url::scheme() const -> std::string_view {
    return mScheme;
}

auto Url::host() const -> std::string_view {
    return mHost;
}

auto Url::port() const -> std::optional<std::uint16_t> {
    return mPort;
}

auto Url::effectivePort() const -> std::optional<std::uint16_t> {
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

auto Url::query() const -> std::string_view {
    return mQuery;
}

auto Url::path() const -> std::string_view {
    if (mPath.empty() && mHasAuthority) {
        return "/";
    }
    return mPath;
}

auto Url::fragment() const -> std::string_view {
    return mFragment;
}

auto Url::requestTarget() const -> std::string {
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

auto Url::resolved(const Url &rel) const -> Url {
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

auto Url::toString() const -> std::string {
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
auto Url::setScheme(std::string_view scheme) -> void {
    mScheme = detail::toLower(scheme);
    mValid = checkValid();
}

auto Url::setHost(std::string_view host) -> void {
    mHost = detail::toLower(host);
    mHasAuthority = !mHost.empty();
    if (!mHasAuthority) {
        mPort = std::nullopt;
    }
    mValid = checkValid();
}

auto Url::setPort(std::optional<std::uint16_t> port) -> void {
    mPort = port;
}

auto Url::setPath(std::string_view path) -> void {
    mPath = path;
    mValid = checkValid();
}

auto Url::setQuery(std::string_view query) -> void {
    mQuery = query;
    mHasQuery = !query.empty();
    mValid = checkValid();
}

auto Url::setFragment(std::string_view fragment) -> void {
    mFragment = fragment;
    mHasFragment = !fragment.empty();
    mValid = checkValid();
}

// Parse Url
auto Url::parse(std::string_view str) -> bool {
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

auto Url::parseAuthority(std::string_view authority) -> bool {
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
        mPort = detail::parseInt<std::uint16_t>(port);
        if (!mPort) {
            return false;
        }
    }
    return true;
}

auto Url::checkValid() const -> bool {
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
                if (!detail::parseInt<std::uint8_t>(num, 16)) {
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

auto Url::clear() -> void {
    *this = {};
}

// Url encoding
auto Url::encodeComponent(std::string_view str) -> std::string {
    std::string out;
    out.reserve(str.size());
    for (auto ch : str) {
        if (detail::isSafeChar(ch)) {
            out.push_back(ch);
            continue;
        }
        char buf[2] {};
        auto [ptr, ec] = std::to_chars(buf, buf + 2, std::bit_cast<std::uint8_t>(ch), 16);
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

auto Url::decodeComponent(std::string_view str) -> std::optional<std::string> {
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
        auto ch = detail::parseInt<std::uint8_t>(std::string_view{it, it + 2}, 16);
        if (!ch) {
            return std::nullopt;
        }
        out.push_back(std::bit_cast<char>(*ch));
        it += 2;
    }
    return out;
}

} // namespace minihttp