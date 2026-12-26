#include <minihttp/core/url_stream.hpp>
#include <ilias/platform.hpp>
#include <iostream>

int ilias_main() {
    using namespace ilias::literals;
    auto tls = ilias::TlsContext();
    auto stream = minihttp::UrlStream("https://www.baidu.com");
    stream.setTlsContext(tls);
    if (auto res = co_await stream.connect(); !res) {
        std::cout << "Failed to connect to URL by" << res.error().message() << std::endl;
        co_return 1;
    }
    // Then
    auto reader = ilias::BufReader(std::move(stream));
    if (auto res = co_await reader.writeAll("GET / HTTP/1.1\r\nHost: www.baidu.com\r\nConnection: close\r\n\r\n"_bin); !res) {
        std::cout << "Failed to write request: " << res.error().message() << std::endl;
        co_return 1;
    }
    if (auto res = co_await reader.flush(); !res) {
        std::cout << "Failed to read response: " << res.error().message() << std::endl;
        co_return 1;
    }
    // Read response
    char buffer [1024];
    while (true) {
        auto n = co_await reader.read(ilias::makeBuffer(buffer, sizeof(buffer)));
        if (!n) {
            std::cout << "Failed to read response: " << n.error().message() << std::endl;
            co_return 1;
        }
        if (n == 0) {
            break;
        }
        std::cout.write(buffer, n.value()) << std::flush;
    }
    co_return 0;
}