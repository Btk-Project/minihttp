#include <minihttp/server.hpp>
#include <minihttp/client.hpp>
#include <minihttp/core/ws.hpp>

#include <ilias/platform.hpp>
#include <ilias/testing.hpp>
#include <ilias/net.hpp>

using namespace minihttp;
using namespace minihttp::server;
using namespace minihttp::server::extract;
using namespace minihttp::server::response;

#define CO_ASSERT_TRUE(expr) do { auto &&_co_res = (expr); EXPECT_TRUE(bool(_co_res)); if (!_co_res) co_return; } while (0)

struct AlwaysReject {};
struct CountedExtractor {
    inline static int calls = 0;
};

namespace minihttp::server::extract {

template <>
struct FromRequestParts<AlwaysReject> {
    static auto from(RequestParts &) -> ExtractTask<AlwaysReject> {
        co_return Err(makeRejection(Status::Unauthorized, "rejected"));
    }
};

template <>
struct FromRequestParts<CountedExtractor> {
    static auto from(RequestParts &) -> ExtractTask<CountedExtractor> {
        ++CountedExtractor::calls;
        co_return CountedExtractor {};
    }
};

} // namespace minihttp::server::extract

template <typename T>
consteval auto isHandler(T lambda) noexcept {
    return Handler<T>;
}

// Compile-time checks for Handler concept
static_assert(isHandler([]() {}));
static_assert(isHandler([]() -> Task<void> { co_return; }));
static_assert(isHandler([](Method, Path<std::string>, Query<UrlParams>, Text<std::string>) { return "ok"; }));
static_assert(isHandler([](WebSocketUpgrade ws) -> Response {
    return std::move(ws).onUpgrade([](ServerWebSocket) -> Task<void> { co_return; });
}));
// Body-consuming extractor must be the last argument
static_assert(!isHandler([](Text<std::string>, Path<std::string>) { return "bad"; }));
static_assert(!isHandler([](Text<std::string>, Blob<std::vector<std::byte> >) { return "bad"; }));
// Reference arguments are disallowed
static_assert(!isHandler([](const Path<std::string> &) { return "bad"; }));
static_assert(!isHandler([](Path<std::string> &) { return "bad"; }));
static_assert(!isHandler([](Text<std::string> &&) { return "bad"; }));
// Mutable handlers are disallowed (handlers are invoked concurrently as const)
static_assert(!isHandler([n = 0]() mutable { ++n; return "bad"; }));

static auto buildTestRouter() -> Router {
    return Router{}
        .get("/api/a", []() {
            return Text { "route-a" };
        })
        .get("/api/b", []() {
            return Html { "<b>route-b</b>" };
        })
        .get("/void", []() {})
        .get("/async-void", []() -> Task<void> { co_return; })
        .get("/status", []() {
            return std::make_pair(Status::Created, Text { "created" });
        })
        .get("/result", [](Query<UrlParams> q) -> ilias::Result<Text<std::string>, Status> {
            if (q.value.contains("fail")) {
                return Err(Status::Forbidden);
            }
            return Text<std::string> { "passed" };
        })
        .post("/echo", [](Method m, Path<std::string> p, Query<UrlParams> q, Text<std::string> body) -> Text<std::string> {
            auto tag = q.value.contains("tag") ? q.value.at("tag") : "";
            return { std::string(toString(m)) + ":" + p.value + ":" + tag + ":" + body.value };
        })
        .get("/files/*", [](Path<std::string> p) {
            return Text { "wild:" + p.value };
        })
        .post("/files", []() {
            return Text { "files-post" };
        })
        .get("/files/exact", []() {
            return Text { "files-exact" };
        })
        .get("/short-circuit", [](AlwaysReject, CountedExtractor) {
            return Text { "unreachable" };
        })
        .get("/ws", [](WebSocketUpgrade ws) -> Response {
            return std::move(ws).onUpgrade([](ServerWebSocket socket) -> IoTask<void> {
                std::vector<std::byte> buf;
                WsMessageType type;
                while (true) {
                    auto n = co_await socket.readContent(buf, type);
                    if (!n) {
                        break;
                    }
                    ILIAS_CO_TRYV(co_await socket.writeContent(buf, type));
                    ILIAS_CO_TRYV(co_await socket.flush());
                }
                co_return {};
            });
        });
}

ILIAS_TEST(ServerTest, HttpRoutesAndExtractors) {
    auto listenerRes = co_await ilias::TcpListener::bind("127.0.0.1:0");
    CO_ASSERT_TRUE(listenerRes);
    auto port = listenerRes->localEndpoint()->port();
    auto baseUrl = "http://127.0.0.1:" + std::to_string(port);

    auto serverHandle = ilias::spawn(serve(std::move(*listenerRes), buildTestRouter()));

    client::Client httpClient;

    // 1. Shared prefix routes (/api/a and /api/b must both exist)
    {
        auto resp = co_await httpClient.get(baseUrl + "/api/a");
        CO_ASSERT_TRUE(resp);
        EXPECT_EQ(resp->status(), Status::Ok);
        EXPECT_EQ(resp->headers().contentLength(), 7);
        auto text = co_await resp->text();
        CO_ASSERT_TRUE(text);
        EXPECT_EQ(*text, "route-a");
    }
    {
        auto resp = co_await httpClient.get(baseUrl + "/api/b");
        CO_ASSERT_TRUE(resp);
        EXPECT_EQ(resp->status(), Status::Ok);
        EXPECT_EQ(resp->headers().value(Headers::ContentType), "text/html; charset=utf-8");
        auto text = co_await resp->text();
        CO_ASSERT_TRUE(text);
        EXPECT_EQ(*text, "<b>route-b</b>");
    }

    // 2. Sync void & async void handlers return 200 OK with empty body
    {
        auto resp = co_await httpClient.get(baseUrl + "/void");
        CO_ASSERT_TRUE(resp);
        EXPECT_EQ(resp->status(), Status::Ok);
        auto text = co_await resp->text();
        CO_ASSERT_TRUE(text);
        EXPECT_TRUE(text->empty());
    }
    {
        auto resp = co_await httpClient.get(baseUrl + "/async-void");
        CO_ASSERT_TRUE(resp);
        EXPECT_EQ(resp->status(), Status::Ok);
    }

    // 3. Pair combinator & Result<T, E>
    {
        auto resp = co_await httpClient.get(baseUrl + "/status");
        CO_ASSERT_TRUE(resp);
        EXPECT_EQ(resp->status(), Status::Created);
        auto text = co_await resp->text();
        CO_ASSERT_TRUE(text);
        EXPECT_EQ(*text, "created");
    }
    {
        auto resp = co_await httpClient.get(baseUrl + "/result?fail=1");
        CO_ASSERT_TRUE(resp);
        EXPECT_EQ(resp->status(), Status::Forbidden);
    }
    {
        auto resp = co_await httpClient.get(baseUrl + "/result");
        CO_ASSERT_TRUE(resp);
        EXPECT_EQ(resp->status(), Status::Ok);
        auto text = co_await resp->text();
        CO_ASSERT_TRUE(text);
        EXPECT_EQ(*text, "passed");
    }

    // 4. Multi-extractor (FromRequestParts + FromRequest)
    {
        auto resp = co_await httpClient.post(baseUrl + "/echo?tag=v1", "hello-body");
        CO_ASSERT_TRUE(resp);
        EXPECT_EQ(resp->status(), Status::Ok);
        auto text = co_await resp->text();
        CO_ASSERT_TRUE(text);
        EXPECT_EQ(*text, "POST:/echo:v1:hello-body");
    }

    // 5. 404 Not Found
    {
        auto resp = co_await httpClient.get(baseUrl + "/missing");
        CO_ASSERT_TRUE(resp);
        EXPECT_EQ(resp->status(), Status::NotFound);
    }

    // 6. Non-WS request to /ws returns 426 Upgrade Required
    {
        auto resp = co_await httpClient.get(baseUrl + "/ws");
        CO_ASSERT_TRUE(resp);
        EXPECT_EQ(resp->status(), Status::UpgradeRequired);
    }

    // 7. Wildcard coexistence, exact priority, and duplicate '/' rejection
    {
        auto resp = co_await httpClient.get(baseUrl + "/files/exact");
        CO_ASSERT_TRUE(resp);
        EXPECT_EQ(resp->status(), Status::Ok);
        auto text = co_await resp->text();
        CO_ASSERT_TRUE(text);
        EXPECT_EQ(*text, "files-exact");
    }
    {
        auto resp = co_await httpClient.get(baseUrl + "/files/other/deep");
        CO_ASSERT_TRUE(resp);
        EXPECT_EQ(resp->status(), Status::Ok);
        auto text = co_await resp->text();
        CO_ASSERT_TRUE(text);
        EXPECT_EQ(*text, "wild:/files/other/deep");
    }
    {
        auto resp = co_await httpClient.get(baseUrl + "/files/exact/sub");
        CO_ASSERT_TRUE(resp);
        EXPECT_EQ(resp->status(), Status::Ok);
        auto text = co_await resp->text();
        CO_ASSERT_TRUE(text);
        EXPECT_EQ(*text, "wild:/files/exact/sub");
    }
    {
        auto resp = co_await httpClient.post(baseUrl + "/files", "");
        CO_ASSERT_TRUE(resp);
        EXPECT_EQ(resp->status(), Status::Ok);
        auto text = co_await resp->text();
        CO_ASSERT_TRUE(text);
        EXPECT_EQ(*text, "files-post");
    }
    {
        auto resp = co_await httpClient.get(baseUrl + "/api//a");
        CO_ASSERT_TRUE(resp);
        EXPECT_EQ(resp->status(), Status::NotFound);
    }

    // 8. Extractor rejection short-circuits remaining extractors
    {
        CountedExtractor::calls = 0;
        auto resp = co_await httpClient.get(baseUrl + "/short-circuit");
        CO_ASSERT_TRUE(resp);
        EXPECT_EQ(resp->status(), Status::Unauthorized);
        EXPECT_EQ(CountedExtractor::calls, 0);
    }

    serverHandle.stop();
    co_await std::move(serverHandle);
}

TEST(ServerTest, RouterPathValidation) {
    EXPECT_THROW(Router().get("no-leading-slash", []() {}), std::invalid_argument);
    EXPECT_THROW(Router().get("//", []() {}), std::invalid_argument);
    EXPECT_THROW(Router().get("/a//b", []() {}), std::invalid_argument);
    EXPECT_THROW(Router().get("/a/*/b", []() {}), std::invalid_argument);
    EXPECT_NO_THROW(Router().get("/wildcard/*/", []() {}));
}

ILIAS_TEST(ServerTest, WebSocketUpgradeEchoAndLargeFrame) {
    auto listenerRes = co_await ilias::TcpListener::bind("127.0.0.1:0");
    CO_ASSERT_TRUE(listenerRes);
    auto ep = listenerRes->localEndpoint().value();

    auto serverHandle = ilias::spawn(serve(std::move(*listenerRes), buildTestRouter()));

    auto tcp = co_await ilias::TcpStream::connect(ep);
    CO_ASSERT_TRUE(tcp);

    WebSocket ws { ilias::BufStream { std::move(*tcp) } };
    Headers headers {
        { "Host", ep.toString() },
    };
    auto openRes = co_await ws.open("/ws", headers);
    CO_ASSERT_TRUE(openRes);

    // Small text frame
    CO_ASSERT_TRUE(co_await ws.writeText("hello websocket"));
    CO_ASSERT_TRUE(co_await ws.flush());

    std::vector<std::byte> recvBuf;
    WsMessageType recvType;
    auto n = co_await ws.readContent(recvBuf, recvType);
    CO_ASSERT_TRUE(n);
    EXPECT_EQ(recvType, WsMessageType::Text);
    EXPECT_EQ(std::string_view(reinterpret_cast<const char *>(recvBuf.data()), recvBuf.size()), "hello websocket");

    // Large payload (> 4KB DEFAULT_BUFFER_CAPACITY)
    std::string largePayload(16384, 'A');
    CO_ASSERT_TRUE(co_await ws.writeText(largePayload));
    CO_ASSERT_TRUE(co_await ws.flush());

    n = co_await ws.readContent(recvBuf, recvType);
    CO_ASSERT_TRUE(n);
    EXPECT_EQ(recvType, WsMessageType::Text);
    EXPECT_EQ(recvBuf.size(), largePayload.size());
    EXPECT_EQ(std::string_view(reinterpret_cast<const char *>(recvBuf.data()), recvBuf.size()), largePayload);

    CO_ASSERT_TRUE(co_await ws.shutdown());

    serverHandle.stop();
    co_await std::move(serverHandle);
}

auto main(int argc, char **argv) -> int {
    ::testing::InitGoogleTest(&argc, argv);
    ::ilias::PlatformContext ctxt;
    ctxt.install();
    return RUN_ALL_TESTS();
}
