#include <minihttp/client/client.hpp>
#include <ilias/platform.hpp>
#include <print>

using namespace minihttp::client;

void ilias_main() {
    Client client {};
    auto req = Request::get("https://www.baidu.com")
        .setStream(true);

    auto rep = co_await client.send(std::move(req));
    
    if (!rep) {
        std::println("Failed to get response {}", rep.error().message());
        co_return;
    }
    auto text = co_await rep->text();
    if (!text) {
        std::println("Failed to get response text {}", text.error().message());
        co_return;
    }
    std::println("Response text: {}", *text);
}