#pragma once

#include <system_error>

namespace minihttp {

/**
 * @brief The Http Error Category
 * 
 */
class HttpErrorCategory final : public std::error_category {
public:

#if defined(_MSC_VER)
    // Extension for MSVC STL, use this to prevent the different dll has different address
    constexpr HttpErrorCategory() noexcept : std::error_category(0x114514 + 0x1919810 + 0x10086) {}
#else
    constexpr HttpErrorCategory() noexcept {};
#endif // _MSV_VER

    auto name() const noexcept -> const char * override;
    auto message(int code) const -> std::string override;
};

/**
 * @brief The WebSocket Error Category
 * 
 */
class WsErrorCategory final : public std::error_category {
public:

#if defined(_MSC_VER)
    constexpr WsErrorCategory() noexcept : std::error_category(0x114514 + 0x1919810 + 0x10080) {}
#else
    constexpr WsErrorCategory() noexcept {};
#endif // _MSV_VER

    auto name() const noexcept -> const char * override;
    auto message(int code) const -> std::string override;
};

/**
 * @brief The Http Error
 * 
 */
enum class HttpError : int {
    Ok = 0,
    BadUrl,  // The Url is Bad
    BadHeader, // The Header is Bad
    BadResponse, // The Response is Bad
    BadLine, // The First line of the request is Bad
    BadState, // The current state of the HttpStream is Bad
    BadChunkFormat, // The chunk size string is Bad
    MissingHostHeader, // The Host header is missing
};

/**
 * @brief The WebSocket Error
 * 
 */
enum class WsError : int {
    Ok = 0,
    BadHandshake,
    BadFrame, // The frame is Bad
    BadState, // The current state of the WebSocket is bad
    Closed, // The WebSocket connection is closed
};

inline auto HttpErrorCategory::name() const noexcept -> const char* {
    return "minihttp::HttpError";
}

inline auto HttpErrorCategory::message(int code) const -> std::string {
    switch (HttpError {code}) {
        case HttpError::Ok: return "Ok";
        case HttpError::BadUrl: return "Bad Url";
        case HttpError::BadHeader: return "Bad Header";
        case HttpError::BadResponse: return "Bad Response";
        case HttpError::BadLine: return "Bad Line";
        case HttpError::BadState: return "Bad State";
        case HttpError::BadChunkFormat: return "Bad Chunk Format";
        case HttpError::MissingHostHeader: return "Missing Host Header";
        default: return "Unknown Error";
    }
}

inline auto WsErrorCategory::name() const noexcept -> const char* {
    return "minihttp::WsError";
}

inline auto WsErrorCategory::message(int code) const -> std::string {
    switch (WsError {code}) {
        case WsError::Ok: return "Ok";
        case WsError::BadHandshake: return "Bad Handshake";
        case WsError::BadFrame: return "Bad Frame";
        case WsError::BadState: return "Bad State";
        case WsError::Closed: return "Closed";
        default: return "Unknown Error";
    }
}

// Create a std::error_code from an Error
inline auto make_error_code(HttpError error) noexcept -> std::error_code {
    static constinit HttpErrorCategory category;
    return {static_cast<int>(error), category};
}

inline auto make_error_code(WsError error) noexcept -> std::error_code {
    static constinit WsErrorCategory category;
    return {static_cast<int>(error), category};
}

} // namespace minihttp

template <>
struct std::is_error_code_enum<minihttp::HttpError> : std::true_type {};

template <>
struct std::is_error_code_enum<minihttp::WsError> : std::true_type {};