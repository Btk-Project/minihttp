#include <ilias/platform.hpp>
#include <ilias/net.hpp>
#include <ilias/io.hpp>
#include <minihttp/core/url_stream.hpp>
#include <minihttp/core/h1.hpp>
#include <iostream>

using namespace minihttp;

auto testMain() -> ilias::IoTask<void> {
    ilias::TlsContext tls{};
    minihttp::UrlStream urlStream{tls, "https://www.baidu.com"};
    minihttp::Http1Connection conn{ilias::BufStream {std::move(urlStream)} };

    ILIAS_CO_TRY(auto stream, co_await conn.sendStream());

    minihttp::Headers sendHeaders {
        {"Host", "www.baidu.com"},
    };
    ILIAS_CO_TRYV(co_await stream.writeRequest(Method::Get, "/", sendHeaders));
    ILIAS_CO_TRYV(co_await stream.writeEnd());
    ILIAS_CO_TRYV(co_await stream.flush());

    Status status{};
    Headers headers{};
    ILIAS_CO_TRYV(co_await stream.readResponse(status, headers));

    for (auto &[key, value] : headers) {
        std::cout << key << ": " << value << std::endl;
    }
    ILIAS_CO_TRY(auto content, co_await stream.readTo<std::string>());
    std::cout << "Body:";
    std::cout << content << std::endl;
    co_return {};
}

void ilias_main() {

#if defined(_WIN32)
    ::SetConsoleCP(65001);
    ::SetConsoleOutputCP(65001); 
    std::setlocale(LC_ALL, ".utf-8");
#endif // _WIN32

    auto res = co_await testMain();
    if (!res) {
        std::cerr << "Error: " << res.error() << std::endl;
    }
}