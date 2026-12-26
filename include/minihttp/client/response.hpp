#pragma once

#include <minihttp/core/headers.hpp>
#include <minihttp/core/status.hpp>
#include <minihttp/core/url.hpp>
#include <minihttp/defines.hpp>
#include <ilias/io.hpp>

namespace minihttp::client {

/**
 * @brief The HTTP response. the readable bytes stream
 * 
 */
class Response final : public ilias::ReadableExt<Response> {
public:
    explicit Response(Status status, Headers headers, ilias::DynReadable reader);
    Response(Response &&) = default;
    Response() = default;

    // Readable
    auto read(ilias::MutableBuffer buffer) -> IoTask<size_t> {
        return mReader.read(buffer);
    }

    /**
     * @brief Get the response body as text
     * @note This function will read the entire response body to memory, don't use for large responses
     * 
     * @return IoTask<std::string> 
     */
    auto text() -> IoTask<std::string> {
        std::string text;
        if (auto res = co_await mReader.readToEnd(text); !res) {
            co_return Err(res.error());
        }
        co_return text;
    }

    /**
     * @brief Get the response body as bytes
     * @note This function will read the entire response body to memory, don't use for large responses
     * 
     * @return IoTask<std::vector<std::byte> > 
     */
    auto content() -> IoTask<std::vector<std::byte> > {
        std::vector<std::byte> content;
        if (auto res = co_await mReader.readToEnd(content); !res) {
            co_return Err(res.error());
        }
        co_return content;
    } 

    /**
     * @brief Get the status of the response
     * 
     * @return Status 
     */
    auto status() const -> Status { return mStatus; }
    auto statusCode() const -> int { return static_cast<int>(mStatus); }
    auto headers() const -> const Headers & { return mHeaders; }

    // Operator
    auto operator ==(const Response &rhs) const noexcept -> bool = default;
    auto operator =(Response &&) noexcept -> Response & = default;

    explicit operator bool() const noexcept { return bool(mReader); }
private:
    Status  mStatus;
    Headers mHeaders; // The response headers
    ilias::DynReadable mReader; // The type-erased reader
};

} // namespace minihttp::client