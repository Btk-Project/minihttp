#include <minihttp/core/error.hpp>

namespace minihttp {

namespace {
/**
 * @brief The Http Error Category
 * 
 */
class HttpErrorCategory final : public std::error_category {
public:
    constexpr HttpErrorCategory() noexcept {}

    auto name() const noexcept -> const char * override;
    auto message(int code) const -> std::string override;
};

/**
 * @brief The WebSocket Error Category
 * 
 */
class WsErrorCategory final : public std::error_category {
public:
    constexpr WsErrorCategory() noexcept {}

    auto name() const noexcept -> const char * override;
    auto message(int code) const -> std::string override;
};

auto HttpErrorCategory::name() const noexcept -> const char* {
    return "minihttp::HttpError";
}

auto HttpErrorCategory::message(int code) const -> std::string {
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

auto WsErrorCategory::name() const noexcept -> const char* {
    return "minihttp::WsError";
}

auto WsErrorCategory::message(int code) const -> std::string {
    switch (WsError {code}) {
        case WsError::Ok: return "Ok";
        case WsError::BadHandshake: return "Bad Handshake";
        case WsError::BadFrame: return "Bad Frame";
        case WsError::BadState: return "Bad State";
        case WsError::Closed: return "Closed";
        default: return "Unknown Error";
    }
}

} // namespace

auto make_error_code(HttpError error) noexcept -> std::error_code {
    static constinit HttpErrorCategory category {};
    return {static_cast<int>(error), category};
}

auto make_error_code(WsError error) noexcept -> std::error_code {
    static constinit WsErrorCategory category {};
    return {static_cast<int>(error), category};
}

} // namespace minihttp