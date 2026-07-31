#pragma once

#include <system_error>

namespace minihttp {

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

// Create a std::error_code from an Error
extern auto make_error_code(HttpError error) noexcept -> std::error_code;
extern auto make_error_code(WsError error) noexcept -> std::error_code;

} // namespace minihttp

template <>
struct std::is_error_code_enum<minihttp::HttpError> : std::true_type {};

template <>
struct std::is_error_code_enum<minihttp::WsError> : std::true_type {};