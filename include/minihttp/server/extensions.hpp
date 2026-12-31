#pragma once

#include <unordered_map>
#include <type_traits>
#include <typeindex>
#include <optional>
#include <utility>
#include <memory>

namespace minihttp::server {

/**
 * @brief Move-only type-erased extension map attached to RequestParts or Response
 * 
 */
class Extensions {
public:
    Extensions() = default;
    Extensions(const Extensions &) = delete;
    Extensions(Extensions &&) = default;
    ~Extensions() = default;

    template <typename T>
    auto insert(T value) -> T & {
        using U = std::decay_t<T>;
        auto ptr = new U(std::move(value));
        auto erased = Erased {
            ptr,
            [](void *p) noexcept { delete static_cast<U *>(p); }
        };
        auto [it, _] = mMap.insert_or_assign(std::type_index(typeid(U)), std::move(erased));
        return *static_cast<U *>(it->second.get());
    }

    template <typename T>
    auto get() -> T * {
        using U = std::decay_t<T>;
        auto it = mMap.find(std::type_index(typeid(U)));
        if (it == mMap.end()) {
            return nullptr;
        }
        return static_cast<U *>(it->second.get());
    }

    template <typename T>
    auto get() const -> const T * {
        using U = std::decay_t<T>;
        auto it = mMap.find(std::type_index(typeid(U)));
        if (it == mMap.end()) {
            return nullptr;
        }
        return static_cast<const U *>(it->second.get());
    }

    template <typename T>
    auto contains() const -> bool {
        using U = std::decay_t<T>;
        return mMap.contains(std::type_index(typeid(U)));
    }

    template <typename T>
    auto take() -> std::optional<std::decay_t<T> > {
        using U = std::decay_t<T>;
        auto it = mMap.find(std::type_index(typeid(U)));
        if (it == mMap.end()) {
            return std::nullopt;
        }
        auto value = std::move(*static_cast<U *>(it->second.get()));
        mMap.erase(it);
        return value;
    }

    template <typename T>
    auto remove() -> bool {
        using U = std::decay_t<T>;
        return mMap.erase(std::type_index(typeid(U))) > 0;
    }

    auto clear() -> void { mMap.clear(); }
    auto empty() const noexcept -> bool { return mMap.empty(); }

    auto operator =(const Extensions &) -> Extensions & = delete;
    auto operator =(Extensions &&) -> Extensions & = default;
private:
    using Erased = std::unique_ptr<void, void (*)(void *) noexcept>;
    std::unordered_map<std::type_index, Erased> mMap;
};

} // namespace minihttp::server
