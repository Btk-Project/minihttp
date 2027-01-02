#pragma once

#include <minihttp/server/request.hpp>
#include <minihttp/server/response.hpp>
#include <minihttp/server/extract.hpp>
#include <minihttp/core/h1.hpp>
#include <minihttp/detail/fn.hpp>

#include <ilias/task.hpp>
#include <ilias/tls.hpp>
#include <ilias/net.hpp>
#include <ilias/io.hpp>

#include <type_traits>
#include <string_view>
#include <functional>
#include <stdexcept>
#include <concepts>
#include <optional>
#include <utility>
#include <variant>
#include <cassert>
#include <memory>
#include <ranges>
#include <string>
#include <array>
#include <tuple>
#include <map>

namespace minihttp::server {

// For Handler concepts
namespace detail {

template <typename Tuple>
inline constexpr bool ValidHandlerArgs = false;

template <>
inline constexpr bool ValidHandlerArgs<std::tuple<> > = true;

template <typename Last>
inline constexpr bool ValidHandlerArgs<std::tuple<Last> > = extract::Extractable<Last>;

template <typename First, typename Second, typename ...Rest>
inline constexpr bool ValidHandlerArgs<std::tuple<First, Second, Rest...> > =
    extract::ExtractableParts<First> && ValidHandlerArgs<std::tuple<Second, Rest...> >;

// Check 
template <typename T>
inline constexpr bool AsyncReturnResponse = false;

template <>
inline constexpr bool AsyncReturnResponse<Task<void> > = true;

template <typename T>
inline constexpr bool AsyncReturnResponse<Task<T> > = response::ToResponse<T>;

template <typename T>
inline constexpr bool ReturnResponse = std::is_void_v<T> || response::ToResponse<T> || AsyncReturnResponse<T>;

template <typename Fn, typename Tuple>
inline constexpr bool ConstInvocableWith = false;

template <typename Fn, typename ...Args>
inline constexpr bool ConstInvocableWith<Fn, std::tuple<Args...> > = std::invocable<const Fn &, Args...>;

// Get the extractor by given sequences
template <size_t Idx, size_t Total, typename T>
auto invokeExtractor(Request &request) {
    if constexpr (Idx + 1 < Total) {
        return extract::FromRequestParts<T>::from(request.parts);
    }
    else {
        return extract::FromRequest<T>::from(request);
    }
}

// Heper to check the extract T is sync
template <size_t Idx, size_t Total, typename T>
inline constexpr bool IsSyncExtractor = std::same_as<
    decltype(invokeExtractor<Idx, Total, T>(std::declval<Request &>())),
    extract::ExtractResult<T>
>;

// The Handler type, convert the Request -> Response
using DynAsyncHandler = std::move_only_function<Task<Response>(Request) const>;
using DynSyncHandler = std::move_only_function<Response(Request) const>;
using DynHandler = std::variant<DynAsyncHandler, DynSyncHandler>;

// MARK: Slots
// Slots for store the return type of the extraction
template <typename T>
union UninitSlot {
    T value;

    UninitSlot() noexcept {}
    ~UninitSlot() noexcept {}
};

// Extract from left to right and short-circuit on failure; 
// mCount tracks the initialized range.
template <typename... Args> requires(sizeof...(Args) <= 255)
class RawSlots {
public:
    RawSlots() noexcept = default;
    RawSlots(const RawSlots &) = delete;
    ~RawSlots() noexcept {
        destroyImpl(std::index_sequence_for<Args...>{});
    }

    template <size_t I, typename... Ts>
    auto emplace(Ts &&...args) -> auto & {
        assert(I == mCount);
        auto *ptr = std::construct_at(
            std::addressof(std::get<I>(mStorage).value),
            std::forward<Ts>(args)...
        );
        ++mCount;
        return *ptr;
    }

    template <size_t I>
    auto get() noexcept -> auto & {
        assert(I < mCount);
        return std::get<I>(mStorage).value;
    }

    template <size_t I>
    auto take() noexcept -> auto && {
        assert(I < mCount);
        return std::move(std::get<I>(mStorage).value);
    }

private:
    template <size_t... I>
    void destroyImpl(std::index_sequence<I...>) noexcept {
        (destroyIf<sizeof...(I) - 1 - I>(), ...);
    }

    template <size_t Rev>
    void destroyIf() noexcept {
        if (Rev < mCount) {
            std::destroy_at(std::addressof(std::get<Rev>(mStorage).value));
        }
    }

    std::tuple<UninitSlot<Args>...> mStorage;
    std::uint8_t                    mCount = 0;
};

// MARK: co_await && ...
// HACK: Waiting for C++26 `template for`...
#if __cpp_expansion_statements < 202506L
template <typename T>
auto toAwaiter(extract::ExtractTask<T> task) {
    // HACK: Deps on the ilias impl
    return std::move(task).operator co_await(); 
}

template <typename T>
auto toAwaiter(extract::ExtractResult<T> result) {
    return ilias::just(std::move(result));
}

template <size_t Idx, size_t Total, typename T>
auto invokeExtractorAwaiter(Request &request) {
    return toAwaiter(invokeExtractor<Idx, Total, T>(request));
}

// Runs a heterogeneous pack of ExtractTask<Args>... one step at a time inside a plain `for` loop
// without creating recursive wrapper coroutines or putting `co_await` inside pack-expanded
// `{ ... }` / `&&` expressions (which MSVC currently miscompiles / evaluates right-to-left).
template <typename ...Args>
class ExtractorStep {
    // For gen the types
    template <size_t ...I>
    static auto makeAwaiterVar(std::index_sequence<I...>)
        -> std::variant<decltype(invokeExtractorAwaiter<I, sizeof...(I), Args>(std::declval<Request &>()))...>;
public:
    using AwaiterVar = decltype(makeAwaiterVar(std::index_sequence_for<Args...>{}));
    using Slots      = RawSlots<Args...>;

    ExtractorStep(size_t idx, Request &req, Slots &slots) :
        mAwaiter(makeAwaiter(idx, req, std::index_sequence_for<Args...>{})),
        mSlots(slots)
    {}

    // HACK: Deps on the ilias impl
    // Forward CoroContext from ilias::CoroPromise::await_transform into the active TaskAwaiter.
    auto setContext(auto &ctx) noexcept -> void {
        std::visit([&](auto &aw) {
            if constexpr (requires { aw.task().setContext(ctx); }) {
                aw.task().setContext(ctx);
            }
        }, mAwaiter);
    }

    auto await_ready() noexcept -> bool {
        return std::visit([](auto &aw) { return aw.await_ready(); }, mAwaiter);
    }

    template <typename P>
    auto await_suspend(std::coroutine_handle<P> caller) noexcept -> void {
        std::visit([&](auto &aw) { aw.await_suspend(caller); }, mAwaiter);
    }

    // Resumes the active extractor, stores its value into the matching slot on success,
    // or returns the Rejection to let the caller short-circuit.
    auto await_resume() -> std::optional<extract::Rejection> {
        return resumeImpl(std::index_sequence_for<Args...>{});
    }
private:
    template <size_t ...I>
    static auto makeAwaiter(size_t idx, Request &req, std::index_sequence<I...>) -> AwaiterVar {
        assert(idx < sizeof...(I));
        using Fn = AwaiterVar(*)(Request &);
        constexpr std::array<Fn, sizeof...(I)> table {
            +[](Request &r) -> AwaiterVar {
                return AwaiterVar(std::in_place_index<I>, invokeExtractorAwaiter<I, sizeof...(I), Args>(r));
            }...
        };
        return table[idx](req);
    }

    template <size_t ...I>
    auto resumeImpl(std::index_sequence<I...>) -> std::optional<extract::Rejection> {
        using Fn = std::optional<extract::Rejection>(*)(AwaiterVar &, Slots &);
        constexpr std::array<Fn, sizeof...(I)> table {
            +[](AwaiterVar &av, Slots &s) -> std::optional<extract::Rejection> {
                auto res = std::get<I>(av).await_resume();
                if (res) [[likely]] {
                    s.template emplace<I>(std::move(*res));
                    return std::nullopt;
                }
                return std::move(res.error());
            }...
        };
        return table[mAwaiter.index()](mAwaiter, mSlots);
    }

    AwaiterVar mAwaiter;
    Slots     &mSlots;
};
#else
    #error "TODO"
#endif // __cpp_expansion_statements < 202506L

// MARK: Handler Async
// For extract or handler has atleast one async
template <typename Fn, typename ...Args, size_t ...I>
auto makeDynAsyncHandlerImpl(Fn rawHandler, std::index_sequence<I...>) -> DynAsyncHandler {
    using ReturnType = typename FnTraits<Fn>::ReturnType;

    return [h = std::move(rawHandler)](Request request) -> Task<Response> {
        // Store each extracted argument in an optional slot so non-default-constructible
        // extractors (e.g. WebSocketUpgrade) can be populated sequentially.
        RawSlots<Args...> slots;

        if constexpr (sizeof...(Args) > 0) {
            // Run extractors strictly left-to-right; each step's TaskAwaiter is destroyed at the
            // end of its loop iteration before the next extractor starts, and any rejection
            // short-circuits immediately without invoking remaining extractors.
            if constexpr ((IsSyncExtractor<I, sizeof...(Args), Args> && ...)) { // All sync, fast path
                std::optional<extract::Rejection> rej;
                bool ok = ([&] {
                    auto res = invokeExtractor<I, sizeof...(Args), Args>(request);
                    if (res) [[likely]] {
                        slots.template emplace<I>(std::move(*res));
                        return true;
                    }
                    rej.emplace(std::move(res.error()));
                    return false;
                }() && ...);

                if (!ok) [[unlikely]] {
                    co_return std::move(*rej);
                }
            }
            else { // Async
                for (size_t idx = 0; idx < sizeof...(Args); ++idx) {
                    if (auto rej = co_await ExtractorStep<Args...>{idx, request, slots}) {
                        co_return std::move(*rej);
                    }
                }
            }
        }

        // All extractors succeeded, invoke the handler with the extracted values
        if constexpr (AsyncReturnResponse<ReturnType>) {
            if constexpr (std::is_same_v<ReturnType, Task<void> >) {
                co_await h(slots.template take<I>()...);
                co_return Response{};
            }
            else {
                co_return response::into(
                    co_await h(slots.template take<I>()...)
                );
            }
        }
        else {
            if constexpr (std::is_same_v<ReturnType, void>) {
                h(slots.template take<I>()...);
                co_return Response{};
            }
            else {
                co_return response::into(
                    h(slots.template take<I>()...)
                );
            }
        }
    };
}

// MARK: Handler Sync
// As same as async version, ALL FAST PATH!!!
template <typename Fn, typename ...Args, size_t ...I>
auto makeDynSyncHandlerImpl(Fn rawHandler, std::index_sequence<I...>) -> DynSyncHandler {
    using ReturnType = typename FnTraits<Fn>::ReturnType;

    return [h = std::move(rawHandler)](Request request) -> Response {
        RawSlots<Args...> slots;

        if constexpr (sizeof...(Args) > 0) {
            std::optional<extract::Rejection> rej;
            bool ok = ([&] {
                auto res = invokeExtractor<I, sizeof...(Args), Args>(request);
                if (res) [[likely]] {
                    slots.template emplace<I>(std::move(*res));
                    return true;
                }
                rej.emplace(std::move(res.error()));
                return false;
            }() && ...);

            if (!ok) [[unlikely]] {
                return std::move(*rej);
            }
        }

        // Call the handler
        if constexpr (std::is_same_v<ReturnType, void>) {
            h(slots.template take<I>()...);
            return Response{};
        }
        else {
            return response::into(
                h(slots.template take<I>()...)
            );
        }
    };
}

// Helper to expand the tuple
template <typename Fn, typename Tuple>
struct HandlerFactory;

template <typename Fn, typename ...Args>
struct HandlerFactory<Fn, std::tuple<Args...> > {
    template <typename ...Ts, size_t ...I>
    static auto makeImpl(Fn rawHandler, std::index_sequence<I...> seq) -> DynHandler {
        using ReturnType = typename FnTraits<Fn>::ReturnType;

        // Check all path is sync
        constexpr bool allSync = 
            !AsyncReturnResponse<ReturnType> &&
            (IsSyncExtractor<I, sizeof...(Ts), Ts> && ...);

        if constexpr (allSync) { // FAST PATH
            return makeDynSyncHandlerImpl<Fn, Ts...>(std::move(rawHandler), seq);
        }
        else {
            return makeDynAsyncHandlerImpl<Fn, Ts...>(std::move(rawHandler), seq);
        }
    }

    static auto make(Fn rawHandler) -> DynHandler {
        return makeImpl<std::remove_cvref_t<Args>...>(
            std::move(rawHandler),
            std::index_sequence_for<Args...>{}
        );
    }};

} // namespace detail

/**
 * @brief Check an object can be used as a router handler
 * 
 * @tparam Fn 
 */
template <typename Fn>
concept Handler =
    FnLike<Fn> &&
    detail::ReturnResponse<typename FnTraits<Fn>::ReturnType> &&
    detail::ValidHandlerArgs<typename FnTraits<Fn>::Arguments> &&
    detail::ConstInvocableWith<Fn, typename FnTraits<Fn>::Arguments>;

// MARK: Router
/**
 * @brief The router, maps path and method to a handler
 * 
 */
class Router {
public:
    Router(const Router &) = delete;
    Router(Router &&) = default; // Only allow move
    Router() = default;

    /**
     * @brief Add a handler for GET method
     * 
     */
    template <Handler Fn>
    auto get(std::string_view path, Fn handler) && -> Router {
        return std::move(*this).route(Method::Get, path, std::move(handler));
    }

    /**
     * @brief Add a handler for POST method
     * 
     */
    template <Handler Fn>
    auto post(std::string_view path, Fn handler) && -> Router {
        return std::move(*this).route(Method::Post, path, std::move(handler));
    }

    /**
     * @brief Add a handler for PUT method
     * 
     */
    template <Handler Fn>
    auto put(std::string_view path, Fn handler) && -> Router {
        return std::move(*this).route(Method::Put, path, std::move(handler));
    }

    /**
     * @brief Add a handler for DELETE method
     * 
     */
    template <Handler Fn>
    auto del(std::string_view path, Fn handler) && -> Router {
        return std::move(*this).route(Method::Delete, path, std::move(handler));
    }

    /**
     * @brief Add a handler for the given method and path
     * 
     */
    template <Handler Fn>
    auto route(Method method, std::string_view path, Fn handler) && -> Router;
private:
    using DynHandler = detail::DynHandler;

    auto findHandler(Method method, std::string_view path) const -> const DynHandler *;
    auto addHandler(Method method, std::string_view path, DynHandler handler) -> void;
    auto onRequest404(Request) const -> Response;
    auto handle(DynStream stream) const -> IoTask<void>;

    struct TrieNode {
        std::map<std::string, TrieNode, std::less<> > children;
        std::map<Method, DynHandler> handlers;
        std::unique_ptr<TrieNode> wildcard;
    };

    TrieNode mRoot; // The root of the trie (/)
friend auto serve(IoGenerator<DynStream>, Router) -> IoTask<void>;
};

template <Handler Fn>
inline auto Router::route(Method method, std::string_view pathView, Fn rawHandler) && -> Router {
    using Arguments = typename FnTraits<Fn>::Arguments;
    addHandler(method, pathView, detail::HandlerFactory<Fn, Arguments>::make(std::move(rawHandler)));
    return std::move(*this);
}

inline auto Router::addHandler(Method method, std::string_view path, DynHandler handler) -> void {
    if (!path.starts_with('/')) {
        MINIHTTP_THROW(std::invalid_argument("Invalid path: " + std::string(path) + ", Path should start with '/'"));
    }
    if (path.contains("//")) {
        MINIHTTP_THROW(std::invalid_argument("Invalid path: " + std::string(path) + ", Path can't have duplicate '/'"));
    }
    auto trimmed = path.substr(1);
    if (!trimmed.empty() && trimmed.ends_with('/')) {
        trimmed.remove_suffix(1);
    }

    auto curNode = &mRoot;
    auto sawWildcard = false;
    auto buffer = std::string {};
    if (!trimmed.empty()) {
        for (auto subRange : std::views::split(trimmed, '/')) {
            if (sawWildcard) {
                MINIHTTP_THROW(std::invalid_argument("Invalid path: " + std::string(path) + ", Wildcard '*' must be the last segment"));
            }
            auto subPath = std::string_view { subRange.begin(), subRange.end() };
            if (subPath == "*") {
                if (!curNode->wildcard) {
                    curNode->wildcard = std::make_unique<TrieNode>();
                }
                curNode = curNode->wildcard.get();
                sawWildcard = true;
                continue;
            }
            buffer.assign(subPath);
            auto [it, inserted] = curNode->children.try_emplace(buffer);
            curNode = &it->second;
        }
    }
    curNode->handlers.insert_or_assign(method, std::move(handler));
}

// MARK: Serve
/**
 * @brief Begin serving the router
 *
 * @param listener The listener to accept connections, gen a lot of DynStream
 * @param router The router to handle requests
 */
extern auto serve(IoGenerator<DynStream> listener, Router router) -> IoTask<void>;

/**
 * @brief Begin serving the router on a TcpListener
 * 
 */
inline auto serve(ilias::TcpListener listener, Router router) -> IoTask<void> {
    auto gen = [](ilias::TcpListener listener) -> IoGenerator<DynStream> {
        while (true) {
            auto accepted = co_await listener.accept();
            if (!accepted) {
                co_yield Err(accepted.error());
                continue;
            }
            co_yield std::move(accepted->first);
        }
    }(std::move(listener));
    return serve(std::move(gen), std::move(router));
}

} // namespace minihttp::server