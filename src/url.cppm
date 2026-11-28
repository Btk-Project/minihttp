export module minihttp:url;

import std;

export namespace minihttp {

/**
 * @brief Wrapper of url string like https://google.com/xxxx, interface like QUrl
 *
 * This class stores path/query/fragment in encoded form. Use encodeComponent()
 * before assigning decoded user input into a component, and decodeComponent()
 * when decoded text is needed.
 */
class Url {
public:
    /**
     * @brief Construct a new Url object
     *
     * @param str The valid url string (it should be encoded)
     */
    Url(std::string_view str);

    /**
     * @brief Construct a new Url object
     *
     * @param str The valid url string (it should be encoded)
     */
    template <typename T> requires(std::convertible_to<T, std::string_view>)
    Url(T &&str) : Url(std::string_view {std::forward<T>(str)}) {}

    /**
     * @brief Construct a new Url object by copy
     *
     */
    Url(const Url &) = default;

    /**
     * @brief Construct a new empty Url object
     *
     */
    Url() = default;

    /**
     * @brief Check the url is empty
     *
     * @return true
     * @return false
     */
    auto empty() const -> bool;

    /**
     * @brief Check all components are valid
     *
     * @return true
     * @return false
     */
    auto isValid() const -> bool;

    /**
     * @brief Check the url is relative
     *
     * @return true
     * @return false
     */
    auto isRelative() const -> bool;

    /**
     * @brief Check the url has authority part, like //host[:port]
     *
     * @return true
     * @return false
     */
    auto hasAuthority() const -> bool;

    /**
     * @brief Check the url has query part, even if query is empty
     *
     * @return true
     * @return false
     */
    auto hasQuery() const -> bool;

    /**
     * @brief Check the url has fragment part, even if fragment is empty
     *
     * @return true
     * @return false
     */
    auto hasFragment() const -> bool;

    /**
     * @brief Get the scheme of the url
     *
     * @return std::string_view
     */
    auto scheme() const -> std::string_view;

    /**
     * @brief Get the query of the url, encoded
     *
     * @return std::string_view
     */
    auto query() const -> std::string_view;

    /**
     * @brief Get the host of the url
     *
     * @return std::string_view
     */
    auto host() const -> std::string_view;

    /**
     * @brief Get the path of the url, encoded
     *
     * @return std::string_view
     */
    auto path() const -> std::string_view;

    /**
     * @brief Get the fragment of the url, encoded
     *
     * @return std::string_view
     */
    auto fragment() const -> std::string_view;

    /**
     * @brief Get the port of the url
     *
     * @return std::optional<std::uint16_t> (nullopt if not set)
     */
    auto port() const -> std::optional<std::uint16_t>;

    /**
     * @brief Get the effective port, 80 for http and 443 for https
     *
     * @return std::optional<std::uint16_t> (nullopt if unknown)
     */
    auto effectivePort() const -> std::optional<std::uint16_t>;

    /**
     * @brief Get the request target used by HTTP request line
     *
     * @return std::string
     */
    auto requestTarget() const -> std::string;

    /**
     * @brief Resolve the relative url to the absolute url (if arg is not relative, just return it)
     *
     * @param relative
     * @return Url
     */
    auto resolved(const Url &relative) const -> Url;

    /**
     * @brief Make the url to the string (encoded)
     *
     * @return std::string
     */
    auto toString() const -> std::string;

    /**
     * @brief Set the Scheme object, must be ascii
     *
     * @param scheme
     */
    auto setScheme(std::string_view scheme) -> void;

    /**
     * @brief Set the Query object, must be url-encoded(percent encoding) string.
     *
     * @param query
     */
    auto setQuery(std::string_view query) -> void;

    /**
     * @brief Set the Host object
     *
     * @param host
     */
    auto setHost(std::string_view host) -> void;

    /**
     * @brief Set the Path object, must be url-encoded(percent encoding) string.
     *
     * @param path
     */
    auto setPath(std::string_view path) -> void;

    /**
     * @brief Set the Port object, in range 0 - 65535
     *
     * @param port
     */
    auto setPort(std::optional<std::uint16_t> port) -> void;

    /**
     * @brief Set the Fragment object, must be url-encoded(percent encoding) string.
     *
     * @param fragment
     */
    auto setFragment(std::string_view fragment) -> void;

    /**
     * @brief Clear the url, set all to default like Url{}
     * 
     */
    auto clear() -> void;

    // Operators...
    auto operator =(const Url &) -> Url & = default;
    auto operator =(Url &&) -> Url & = default;
    auto operator ==(const Url &other) const -> bool = default;
    auto operator <=>(const Url &other) const = default;

    /**
     * @brief Encode the string to url-encoded(percent encoding) string.
     * @note char not in 'a' - 'z' and 'A' - 'Z' and '0' - '9' and '-' and '.' and '_' and '~' will be encoded.
     *
     * @param str
     * @return std::string
     */
    static auto encodeComponent(std::string_view str) -> std::string;

    /**
     * @brief Decode the url-encoded (percent encoding) string to original string.
     *
     * @param str
     * @return std::optional<std::string> (nullopt if invalid)
     */
    static auto decodeComponent(std::string_view str) -> std::optional<std::string>;

    /**
     * @brief Check the url is valid
     * 
     * @return true 
     * @return false 
     */
    explicit operator bool() const noexcept {
        return mValid;
    }
private:
    auto parse(std::string_view str) -> bool;
    auto parseAuthority(std::string_view authority) -> bool;
    auto checkValid() const -> bool;

    // https://user:pass@example.com:8080/search?q=test&page=1#result
    // | scheme | user:pass | host | port | path | query | fragment |
    // authority = user:pass@example.com:8080

    std::string mScheme;           //< The scheme of the url
    std::string mHost;             //< The host of the url
    std::optional<std::uint16_t> mPort; //< The port of the url
    std::string mPath;             //< The path of the url, encoded
    std::string mQuery;            //< The query of the url, encoded
    std::string mFragment;         //< The fragment of the url, encoded
    bool mHasAuthority = false;
    bool mHasQuery = false;
    bool mHasFragment = false;
    bool mValid = false;
};

} // namespace minihttp

// Formatter
template <>
struct std::formatter<minihttp::Url> : std::formatter<std::string> {
    auto format(const minihttp::Url &url, auto &ctxt) const {
        return std::formatter<std::string>::format(url.toString(), ctxt);
    }
};