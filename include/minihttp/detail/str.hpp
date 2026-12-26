#pragma once

#include <algorithm>
#include <charconv>
#include <optional>
#include <compare>
#include <cstdint>
#include <cstring>
#include <cctype>
#include <string_view>
#include <string>
#include <bit>

namespace minihttp::detail {
    
inline auto trim(std::string_view view) -> std::string_view {
    auto begin = view.find_first_not_of(" \t");
    auto end = view.find_last_not_of(" \t");
    if (begin == std::string_view::npos || end == std::string_view::npos) {
        return {};
    }
    return view.substr(begin, end - begin + 1);
};

// Compare two string in case insensitive
inline auto casecmp(std::string_view lhs, std::string_view rhs) -> std::strong_ordering {
    return std::lexicographical_compare_three_way(lhs.begin(), lhs.end(), rhs.begin(), rhs.end(), [](char l, char r) {
        return std::tolower(std::bit_cast<uint8_t>(l)) <=> std::tolower(std::bit_cast<uint8_t>(r));
    });
};

// Get the lower case of the string
inline auto toLower(std::string_view view) -> std::string {
    std::string content {view};
    std::transform(content.begin(), content.end(), content.begin(), [](char c) { 
        return std::tolower(std::bit_cast<uint8_t>(c));
    });
    return content;
}

// Parse the integer value from string
template <typename T>
inline auto parseInt(std::string_view view, int base = 10) -> std::optional<T> {
    T value {};
    if (auto [ptr, ec] = std::from_chars(view.data(), view.data() + view.size(), value, base); ec == std::errc{}) {
        return value;
    }
    return std::nullopt;
}

// Check header value contains token
// Content-Encoding: gzip, deflate (call containsToken(value, "gzip") to find it)
inline auto containsToken(std::string_view value, std::string_view token) -> bool {
    while (!value.empty()) {
        auto pos = value.find(',');
        auto part = trim(value.substr(0, pos));
        if (casecmp(part, token) == std::strong_ordering::equal) {
            return true;
        }
        if (pos == std::string_view::npos) {
            break;
        }
        value.remove_prefix(pos + 1);
    }
    return false;
};

// Check the char is safe for url
inline auto isSafeChar(char c) -> bool {
    return std::isalnum(c) || std::isdigit(c) || c == '-' || c == '_' || c == '.' || c == '~';
}

// Check the char is sub delim for url
inline auto isSubDelimChar(char c) -> bool {
    return c == '!' || c == '$' || c == '&' || c == '\'' || c == '(' || c == ')' || c == '*' || c == '+' || c == ',' || c == ';' || c == '=';
}

// Check the char can be used in url path
inline auto isPathChar(char c) -> bool {
    return isSafeChar(c) || isSubDelimChar(c) || c == ':' || c == '@' || c == '/';
}

// Check the char can be used in url query
inline auto isQueryChar(char ch) -> bool {
    return isPathChar(ch) || ch == '?';
}

} // namespace minihttp::detail