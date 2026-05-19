#include <minihttp/client/client.hpp>
#include <ilias/platform.hpp>
#include <print>

using namespace minihttp::client;

void ilias_main() {
    Client client {};
    auto rep = co_await client.get("https://www.baidu.com");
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