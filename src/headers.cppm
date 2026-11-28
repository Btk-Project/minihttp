/**
 * @file headers.hpp
 * @author BusyStudent (fyw90mc@gmail.com)
 * @brief Impl the Headers container
 * @version 0.1
 * @date 2024-09-06
 * 
 * @copyright Copyright (c) 2024
 * 
 */
export module minihttp:headers;

import :str;
import std;

export namespace minihttp {

/**
 * @brief Http Headers
 * 
 */
class Headers {
public:
    enum WellKnownHeader {
        UserAgent,
        Referer,
        Accept,
        SetCookie,
        ContentType,
        ContentLength,
        ContentEncoding,
        Connection,
        TransferEncoding,
        Location,
        Origin,
        Cookie,
        Host,
        Range,
        AcceptEncoding,
    };

    Headers() = default;
    Headers(Headers &&) = default;
    Headers(const Headers &) = default;
    ~Headers() = default;

    /**
     * @brief Construct a new Http Headers object by init list
     * 
     * @param headers 
     */
    Headers(std::initializer_list<std::pair<std::string_view, std::string_view> > headers);

    /**
     * @brief Check this header contains this key
     * 
     * @return true 
     * @return false 
     */
    auto contains(std::string_view key) const -> bool;

    /**
     * @brief Get the key's value
     * 
     * @param key 
     * @return std::string_view 
     */
    auto value(std::string_view key) const -> std::string_view;

    /**
     * @brief Get all values of this key
     * 
     * @param key
     * @return std::vector<std::string_view> 
     */
    auto values(std::string_view key) const -> std::vector<std::string_view>;

    /**
     * @brief Append a new header item
     * 
     * @param key 
     * @param value 
     */
    auto append(std::string_view key, std::string_view value) -> void;

    /**
     * @brief Remove the value by key
     * 
     * @param key 
     */
    auto remove(std::string_view key) -> void;

    /**
     * @brief Check this header contains this key
     * 
     * @return true 
     * @return false 
     */
    auto contains(WellKnownHeader header) const -> bool;

    /**
     * @brief Get the key's value
     * 
     * @param key 
     * @return std::string_view 
     */
    auto value(WellKnownHeader header) const -> std::string_view;

    /**
     * @brief Get all values of this key
     * 
     * @param headers 
     * @return std::vector<std::string_view> 
     */
    auto values(WellKnownHeader headers) const -> std::vector<std::string_view>;

    /**
     * @brief Append a new header item
     * 
     * @param key 
     * @param value 
     */
    auto append(WellKnownHeader header, std::string_view value) -> void;

    /**
     * @brief Remove the value by key
     * 
     * @param key 
     */
    auto remove(WellKnownHeader header) -> void;

    /**
     * @brief Get the begin iterator
     * 
     * @return auto 
     */
    auto begin() const;

    /**
     * @brief Get the end iterator
     * 
     * @return auto 
     */
    auto end() const;

    /**
     * @brief Check is empty
     * 
     * @return true 
     * @return false 
     */
    auto empty() const -> bool;

    /**
     * @brief Clear all headers items
     * 
     */
    auto clear() -> void;

    /**
     * @brief Get the ContentLength of the Headers
     * 
     * @return std::optional<std::size_t> 
     */
    auto contentLength() const -> std::optional<std::size_t>;

    auto operator =(const Headers &other) -> Headers & = default;
    auto operator =(Headers &&other) -> Headers & = default;
    auto operator ==(const Headers &other) const -> bool = default;
    auto operator !=(const Headers &other) const -> bool = default;
    auto operator <=>(const Headers &other) const noexcept = default;

    /**
     * @brief Get the string of the WellKnownHeader
     * 
     * @param header 
     * @return std::string_view 
     */
    static auto stringOf(WellKnownHeader header) -> std::string_view;
private:
    struct CaseCompare {
        using is_transparent = void;

        auto operator()(std::string_view lhs, std::string_view rhs) const noexcept -> bool {
            return detail::casecmp(lhs, rhs) == std::strong_ordering::less;
        }
    };

    std::multimap<std::string, std::string, CaseCompare> mValues;
friend struct std::formatter<Headers>;
};

Headers::Headers(std::initializer_list<std::pair<std::string_view, std::string_view> > headers) : 
    mValues(headers.begin(), headers.end()) 
{

}

auto Headers::contains(std::string_view key) const -> bool {
    return mValues.contains(key);
}

auto Headers::value(std::string_view key) const -> std::string_view {
    auto iter = mValues.find(key);
    if (iter == mValues.end()) {
        return std::string_view();
    }
    return iter->second;
}

auto Headers::values(std::string_view key) const -> std::vector<std::string_view> {
    std::vector<std::string_view> ret;
    auto [begin, end] = mValues.equal_range(key);
    for (auto i = begin; i != end; ++i) {
        ret.emplace_back(i->second);
    }
    return ret;
}

auto Headers::append(std::string_view key, std::string_view value) -> void {
    mValues.emplace(key, value);
}

auto Headers::remove(std::string_view key) -> void {
    auto range = mValues.equal_range(key);
    mValues.erase(range.first, range.second);
}

auto Headers::stringOf(WellKnownHeader header) -> std::string_view {
    using namespace std::literals;
    switch (header) {
        case UserAgent: return "User-Agent"sv;
        case Accept: return "Accept"sv;
        case ContentType: return "Content-Type"sv;
        case ContentLength: return "Content-Length"sv;
        case ContentEncoding: return "Content-Encoding"sv;
        case Connection: return "Connection"sv;
        case TransferEncoding: return "Transfer-Encoding"sv;
        case SetCookie: return "Set-Cookie"sv;
        case Referer: return "Referer"sv;
        case Location: return "Location"sv;
        case Origin: return "Origin"sv;
        case Host: return "Host"sv;
        case Cookie: return "Cookie"sv;
        case Range: return "Range"sv;
        case AcceptEncoding: return "Accept-Encoding"sv;
        default: return ""sv;
    }
}

auto Headers::contains(WellKnownHeader header) const -> bool {
    return contains(stringOf(header));
}

auto Headers::value(WellKnownHeader header) const -> std::string_view {
    return value(stringOf(header));
}

auto Headers::values(WellKnownHeader header) const -> std::vector<std::string_view> {
    return values(stringOf(header));
}

auto Headers::append(WellKnownHeader header, std::string_view value) -> void {
    return append(stringOf(header), value);
}

auto Headers::remove(WellKnownHeader header) -> void {
    return remove(stringOf(header));
}

auto Headers::begin() const {
    return mValues.begin();
}

auto Headers::end() const {
    return mValues.end();
}

auto Headers::empty() const -> bool {
    return mValues.empty();
}

auto Headers::clear() -> void {
    return mValues.clear();
}

auto Headers::contentLength() const -> std::optional<std::size_t> {
    auto v = value(ContentLength);
    if (v.empty()) {
        return std::nullopt;
    }
    return detail::parseInt<std::size_t>(v);
}

auto toString(Headers::WellKnownHeader header) -> std::string_view {
    return Headers::stringOf(header);
}

} // namespace minihttp

// Formatter
template <>
struct std::formatter<minihttp::Headers::WellKnownHeader> : std::formatter<std::string_view> {
    auto format(const minihttp::Headers::WellKnownHeader &header, auto &ctxt) const {
        return std::formatter<std::string_view>::format(toString(header), ctxt);
    }
};


template <>
struct std::formatter<minihttp::Headers> : std::formatter<std::multimap<std::string, std::string, minihttp::Headers::CaseCompare> > {
    auto format(const minihttp::Headers &headers, auto &ctxt) const {
        return std::formatter<std::multimap<std::string, std::string, minihttp::Headers::CaseCompare> >::format(headers.mValues, ctxt);
    }
};