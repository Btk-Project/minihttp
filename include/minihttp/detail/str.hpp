#pragma once

#include <compare>
#include <cstring>
#include <string>

namespace minihttp::detail {
    
auto trim(std::string_view view) -> std::string_view {
    auto begin = view.find_first_not_of(" \t");
    auto end = view.find_last_not_of(" \t");
    if (begin == std::string_view::npos || end == std::string_view::npos) {
        return {};
    }
    return view.substr(begin, end - begin + 1);
};

auto casecmp(std::string_view lhs, std::string_view rhs) -> std::strong_ordering {
    return std::lexicographical_compare_three_way(lhs.begin(), lhs.end(), rhs.begin(), rhs.end(), [](char l, char r) {
        return std::tolower(static_cast<unsigned char>(l)) <=> std::tolower(static_cast<unsigned char>(r));
    });
};

// Check header value contains token
// Content-Encoding: gzip, deflate (call containsToken(value, "gzip") to find it)
auto containsToken(std::string_view value, std::string_view token) -> bool {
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

} // namespace minihttp::detail