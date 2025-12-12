#include <ilias/fs/console.hpp>
#include <ilias/platform.hpp>
#include <ilias/net.hpp>
#include <minihttp/url_stream.hpp>
#include <minihttp/h1.hpp>
#include <iostream>

using namespace minihttp;

void ilias_main() {

#if defined(_WIN32)
    ::SetConsoleCP(65001);
    ::SetConsoleOutputCP(65001); 
    std::setlocale(LC_ALL, ".utf-8");
#endif // _WIN32

    auto tls = ilias::TlsContext();
    auto url_stream = minihttp::UrlStream("https://www.baidu.com");
    url_stream.setTlsContext(tls);
    // if (!co_await url_stream.connect()) {
    //     co_return;
    // }
    auto conn = minihttp::Http1Connection(std::move(url_stream));
    auto stream = (co_await conn.sendStream()).value();

    auto sendHeaders = minihttp::Headers {
        {"Host", "www.baidu.com"},
    };
    (co_await stream.writeRequest(Method::Get, "/", sendHeaders)).value();
    (co_await stream.writeEnd()).value();
    (co_await stream.flush()).value();

    auto status = Status {};
    auto headers = Headers {};
    (co_await stream.readResponse(status, headers)).value();

    for (auto &[key, value] : headers) {
        std::cout << key << ": " << value << std::endl;
    }
    std::string content;
    auto n = (co_await stream.readToEnd(content)).value();
    std::cout << content << std::endl;
    co_return;
}