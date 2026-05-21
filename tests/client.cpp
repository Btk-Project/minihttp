#include <minihttp/client.hpp>
#include <ilias/platform.hpp>
#include <ilias/testing.hpp>
#include <print>

using namespace minihttp::client;

class ClientTest : public ::testing::Test {
public:
    Client client;
};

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

TEST_F(ClientTest , Get) {
    // Test normal
    getUrl(client, "https://httpbin.org/").wait();

    // Test chunked
    getUrl(client, "https://httpbin.org/stream/100").wait();
}


TEST_F(ClientTest, CoCurrentWithCancel) {
    client.setMaxConnections(1); // limit to 1 concurrent request
    auto fn = [this]() -> ilias::Task<void> {
        co_await ilias::whenAny(
            getUrl(client, "https://www.baidu.com"),
            getUrl(client, "https://www.google.com")
        );
        co_await ilias::whenAll(
            getUrl(client, "https://www.baidu.com"),
            getUrl(client, "https://www.baidu.com"),
            getUrl(client, "https://www.baidu.com"),
            getUrl(client, "https://www.bilibili.com/")
        );
    };
    fn().wait();
}

auto main(int argc, char **argv) -> int {
    ::testing::InitGoogleTest(&argc, argv);
    ::ilias::PlatformContext ctxt;
    ctxt.install();
    return RUN_ALL_TESTS();
}