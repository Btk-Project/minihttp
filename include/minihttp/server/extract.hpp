#pragma once

#include <minihttp/server/request.hpp>
#include <minihttp/server/response.hpp>
#include <minihttp/defines.hpp>

#include <type_traits>
#include <string_view>
#include <concepts>
#include <optional>
#include <cstddef>
#include <ranges>
#include <string>
#include <vector>

namespace minihttp::server::extract {

using server::Text;
using server::Blob;
using server::Json;

using Rejection = Response;

template <typename T>
using ExtractResult = ilias::Result<T, Rejection>;

template <typename T>
using ExtractTask = Task<ExtractResult<T> >;

inline auto makeRejection(Status status, std::string message) -> Rejection {
    return Response::fromStatus(status)
        .withHeader(Headers::ContentType, "text/plain; charset=utf-8")
        .withBody(Body::from(std::move(message)));
}

/**
 * @brief Trait for extractors that only inspect RequestParts (can appear in any argument position)
 * 
 * @tparam T 
 */
template <typename T>
struct FromRequestParts;

/**
 * @brief Trait for extractors that consume the full Request including body (last argument only)
 * 
 * @tparam T 
 */
template <typename T>
struct FromRequest;

/**
 * @brief Check the type is extractable from RequestParts (can appear in any argument position)
 * 
 * @tparam T 
 */
template <typename T>
concept ExtractableParts = !std::is_reference_v<T> && requires(RequestParts &parts) {
    { FromRequestParts<std::remove_cvref_t<T> >::from(parts) }
        -> std::same_as<ExtractTask<std::remove_cvref_t<T> > >;
};

/**
 * @brief Check the type is extractable from Request (last argument only)
 * 
 * @tparam T 
 */
template <typename T>
concept Extractable = !std::is_reference_v<T> && (ExtractableParts<T> || requires(Request &req) {
    { FromRequest<std::remove_cvref_t<T> >::from(req) }
        -> std::same_as<ExtractTask<std::remove_cvref_t<T> > >;
});

// Any FromRequestParts extractor automatically satisfies FromRequest
template <ExtractableParts T>
struct FromRequest<T> {
    static auto from(Request &req) -> ExtractTask<T> {
        return FromRequestParts<T>::from(req.parts);
    }
};

// Extractor wrapper types
template <typename T>
struct Path {
    T value;
};

template <typename T>
struct Query {
    T value;
};

struct RawBody {
    BodyStream stream;
};

template <typename T>
struct Extension {
    T value;
};

// Builtin FromRequestParts specializations
template <>
struct FromRequestParts<Method> {
    static auto from(RequestParts &parts) -> ExtractTask<Method> {
        co_return parts.method;
    }
};

template <>
struct FromRequestParts<Headers> {
    static auto from(RequestParts &parts) -> ExtractTask<Headers> {
        co_return parts.headers;
    }
};

template <typename T> requires (std::constructible_from<T, std::string_view>)
struct FromRequestParts<Path<T> > {
    static auto from(RequestParts &parts) -> ExtractTask<Path<T> > {
        co_return Path<T> { T{parts.path()} };
    }
};

template <>
struct FromRequestParts<Query<UrlParams> > {
    static auto from(RequestParts &parts) -> ExtractTask<Query<UrlParams> > {
        auto params = UrlParams {};
        auto rawQuery = parts.query();
        if (!rawQuery.empty()) {
            for (auto subRange : std::views::split(rawQuery, '&')) {
                auto item = std::string_view { subRange.begin(), subRange.end() };
                if (item.empty()) {
                    continue;
                }
                auto pos = item.find('=');
                if (pos == std::string_view::npos) {
                    params.emplace(Url::decodeComponent(item).value_or(""), std::string {});
                    continue;
                }
                auto key = item.substr(0, pos);
                auto value = item.substr(pos + 1);
                params.emplace(Url::decodeComponent(key).value_or(""), Url::decodeComponent(value).value_or(""));
            }
        }
        co_return Query<UrlParams> { std::move(params) };
    }
};

template <typename T>
struct FromRequestParts<Extension<T> > {
    static auto from(RequestParts &parts) -> ExtractTask<Extension<T> > {
        if constexpr (std::copy_constructible<T>) {
            if (auto *ptr = parts.extensions.get<T>()) {
                co_return Extension<T> { *ptr };
            }
        }
        else {
            if (auto val = parts.extensions.take<T>()) {
                co_return Extension<T> { std::move(*val) };
            }
        }
        co_return Err(makeRejection(Status::InternalServerError, "Missing request extension"));
    }
};

template <ExtractableParts T>
struct FromRequestParts<std::optional<T> > {
    static auto from(RequestParts &parts) -> ExtractTask<std::optional<T> > {
        auto res = co_await FromRequestParts<T>::from(parts);
        if (!res) {
            co_return std::optional<T> { std::nullopt };
        }
        co_return std::optional<T> { std::move(*res) };
    }
};

// Builtin FromRequest (body-consuming) specializations
template <>
struct FromRequest<Request> {
    static auto from(Request &req) -> ExtractTask<Request> {
        co_return std::move(req);
    }
};

template <>
struct FromRequest<RawBody> {
    static auto from(Request &req) -> ExtractTask<RawBody> {
        co_return RawBody { .stream = req.body };
    }
};

template <>
struct FromRequest<Blob<BodyStream> > {
    static auto from(Request &req) -> ExtractTask<Blob<BodyStream> > {
        co_return Blob<BodyStream> { .value = req.body };
    }
};

template <>
struct FromRequest<std::vector<std::byte> > {
    static auto from(Request &req) -> ExtractTask<std::vector<std::byte> > {
        auto vec = std::vector<std::byte> {};
        if (auto res = co_await req.body.readToEnd(vec); !res) {
            co_return Err(makeRejection(Status::BadRequest, "Failed to read request body: " + res.error().message()));
        }
        co_return vec;
    }
};

template <>
struct FromRequest<Blob<std::vector<std::byte> > > {
    static auto from(Request &req) -> ExtractTask<Blob<std::vector<std::byte> > > {
        ILIAS_CO_TRY(auto vec, co_await FromRequest<std::vector<std::byte> >::from(req));
        co_return Blob<std::vector<std::byte> > { .value = std::move(vec) };
    }
};

template <>
struct FromRequest<std::string> {
    static auto from(Request &req) -> ExtractTask<std::string> {
        auto str = std::string {};
        if (auto res = co_await req.body.readToEnd(str); !res) {
            co_return Err(makeRejection(Status::BadRequest, "Failed to read request body: " + res.error().message()));
        }
        co_return str;
    }
};

template <>
struct FromRequest<Text<std::string> > {
    static auto from(Request &req) -> ExtractTask<Text<std::string> > {
        ILIAS_CO_TRY(auto str, co_await FromRequest<std::string>::from(req));
        co_return Text<std::string> { .value = std::move(str) };
    }
};

} // namespace minihttp::server::extract
