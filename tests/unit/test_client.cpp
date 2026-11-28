module;

#include <ilias/macros.hpp>
#include <gtest/gtest.h>

module minihttp;

using namespace minihttp::client;

auto getUrl(Client client, minihttp::Url url) -> ilias::Task<void>  {
    auto req = co_await Request::get(url)
        .streaming(true)
        .header("User-Agent", "Mozilla/5.0 (Windows NT 10.0; Win64; x64; rv:132.0) Gecko/20200101 Firefox/142.0")
        .send(client);
    
    EXPECT_TRUE(req);
    if (!req) {
        std::println("Failed to get response {}", req.error().message());
        co_return;
    }
    auto text = co_await req->text();
    EXPECT_TRUE(text);
    if (!text) {
        std::println("Failed to get response text {}", text.error().message());
        co_return;
    }
    std::println("Response text: {} bytes, status {}", text->size(), req->statusCode());
}

ILIAS_TEST(ClientTest , Get) {
    // Test normal
    Client client;
    co_await getUrl(client, "https://httpbin.org/");

    // Test chunked
    co_await getUrl(client, "https://httpbin.org/stream/100");
}


ILIAS_TEST(ClientTest, CoCurrent) {
    Client client;

    co_await ilias::whenAll(
        getUrl(client, "https://www.baidu.com"),
        getUrl(client, "https://www.baidu.com"),
        getUrl(client, "https://www.baidu.com"),
        getUrl(client, "https://www.bilibili.com/"),
        
        // Streaming
        getUrl(client, "https://httpbin.org/stream/100"),
        getUrl(client, "https://httpbin.org/bytes/100"),

        // Redirect
        getUrl(client, "https://httpbin.org/absolute-redirect/2"),
        getUrl(client, "https://httpbin.org/relative-redirect/1"),

        // Deflate
        getUrl(client, "https://httpbin.org/gzip")
    );
}

ILIAS_TEST(ClientTest, Head) {
    Client client;

    // CHeck HEAD
    auto response = co_await client.head("https://httpbin.org/bytes/100");
    EXPECT_TRUE(response);
    auto len = response->headers().contentLength();

    response = co_await client.get("https://httpbin.org/bytes/100");
    EXPECT_TRUE(response);
    auto text = co_await response->text();
    EXPECT_TRUE(text);
    EXPECT_EQ(text->size(), len);
}

ILIAS_TEST(ClientTest, Post) {
    Client client;

    auto response = co_await client.post("https://httpbin.org/post", "Hello, world!");
    EXPECT_TRUE(response);
    auto text = co_await response->text();
    EXPECT_TRUE(text);
    std::println("{}", text->c_str());
}