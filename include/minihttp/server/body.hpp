#pragma once

#include <minihttp/defines.hpp>

#include <ilias/io.hpp>

#include <string_view>
#include <optional>
#include <variant>
#include <cstddef>
#include <string>
#include <vector>

namespace minihttp::server {

/**
 * @brief A single chunk produced by a streaming response body
 * 
 */
struct BodyChunk {
    Buffer data;
    bool   flush = false;
};

/**
 * @brief HTTP response body supporting empty, contiguous memory, and async streaming payloads
 * 
 */
class Body {
public:
    using Stream = IoGenerator<BodyChunk>;
    using Bytes  = std::vector<std::byte>;
    using Storage = std::variant<std::monostate, std::string, Bytes, Stream>;

    Body() = default;
    Body(const Body &) = delete;
    Body(Body &&) = default;

    // Factory methods
    static auto empty() -> Body {
        return Body {};
    }

    static auto from(std::string str) -> Body {
        if (str.empty()) {
            return {};
        }
        return Body { Storage { std::in_place_type<std::string>, std::move(str) } };
    }

    static auto from(std::string_view str) -> Body {
        return from(std::string { str });
    }

    static auto from(const char *str) -> Body {
        return from(std::string_view { str });
    }

    static auto from(Bytes bytes) -> Body {
        if (bytes.empty()) {
            return {};
        }
        return Body { Storage { std::in_place_type<Bytes>, std::move(bytes) } };
    }

    static auto from(Buffer buf) -> Body {
        return from(Bytes { buf.begin(), buf.end() });
    }

    static auto from(Stream stream) -> Body {
        if (!stream) {
            return {};
        }
        return Body { Storage { std::in_place_type<Stream>, std::move(stream) } };
    }

    auto isEmpty() const noexcept -> bool {
        return std::holds_alternative<std::monostate>(mStorage);
    }

    /**
     * @brief Known byte length of the body, or std::nullopt for streaming bodies
     * 
     */
    auto contentLength() const noexcept -> std::optional<size_t> {
        return std::visit(Overloads {
            [](std::monostate) -> std::optional<size_t> { return 0; },
            [](const std::string &s) -> std::optional<size_t> { return s.size(); },
            [](const Bytes &b) -> std::optional<size_t> { return b.size(); },
            [](const Stream &) -> std::optional<size_t> { return std::nullopt; },
        }, mStorage);
    }

    /**
     * @brief Write the body content into a Writable stream
     * 
     */
    template <ilias::Writable T>
    auto writeTo(T &stream) -> IoTask<void> {
        if (std::holds_alternative<std::monostate>(mStorage)) {
            co_return {};
        }
        if (auto *str = std::get_if<std::string>(&mStorage)) {
            if (!str->empty()) {
                ILIAS_CO_TRYV(co_await ilias::io::writeAll(stream, ilias::makeBuffer(*str)));
            }
            co_return {};
        }
        if (auto *bytes = std::get_if<Bytes>(&mStorage)) {
            if (!bytes->empty()) {
                ILIAS_CO_TRYV(co_await ilias::io::writeAll(stream, ilias::makeBuffer(*bytes)));
            }
            co_return {};
        }
        if (auto *gen = std::get_if<Stream>(&mStorage); gen && *gen) {
            ILIAS_FOR_AWAIT(auto &chunk, *gen) {
                if (!chunk) {
                    co_return Err(chunk.error());
                }
                if (!chunk->data.empty()) {
                    ILIAS_CO_TRYV(co_await ilias::io::writeAll(stream, chunk->data));
                }
                if (chunk->flush) {
                    ILIAS_CO_TRYV(co_await stream.flush());
                }
            }
        }
        co_return {};
    }

    auto operator =(const Body &) -> Body & = delete;
    auto operator =(Body &&) -> Body & = default;

    explicit operator bool() const noexcept {
        return !isEmpty();
    }
private:
    explicit Body(Storage storage) : mStorage(std::move(storage)) {}

    Storage mStorage;
};

} // namespace minihttp::server
