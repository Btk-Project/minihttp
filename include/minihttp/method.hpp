#pragma once
#include <stdexcept>
#include <string>

namespace minihttp {
    
enum class Method {
    Get,
    Post,
    Put,
    Delete,
    Head,
    Options,
    Patch,
};

constexpr auto toString(Method method) -> std::string_view {
    switch (method) {
        case Method::Get: return "GET";
        case Method::Post: return "POST";
        case Method::Put: return "PUT";
        case Method::Delete: return "DELETE";
        case Method::Head: return "HEAD";
        case Method::Options: return "OPTIONS";
        case Method::Patch: return "PATCH";
        default: throw std::runtime_error("Unknown method");
    }
}

} // namespace minihttp