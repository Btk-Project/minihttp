#include <minihttp/server.hpp>
#include <ilias/platform.hpp>
#include <ilias/signal.hpp>
#include <iostream>

using namespace std::literals;
using namespace minihttp;
using namespace minihttp::server;
using namespace minihttp::server::extract;
using namespace minihttp::server::response;

extern "C" {
    extern const char _binary_router_html_start[];
    extern const char _binary_router_html_end[];
}

void ilias_main() {
    auto router = Router{}
        .get("/", []() -> Html<std::string_view> {
            std::string_view html{_binary_router_html_start, _binary_router_html_end};
            return Html{html};
        })
        .get("/403", []() {
            return std::make_pair(Status::Forbidden, Html { "Forbidden" });
        })
        .get("/text", []() {
            return Text { "This is a text response" };
        })
        .get("/path", [](Path<std::string> path) {
            auto &[p] = path;
            return Text { std::move(p) };
        })
        .get("/sse", []() -> Sse {
            return {
                []() -> Generator<SseEvent> {
                    while (true) {
                        co_yield SseEvent { .data = "Hello, world!" };
                        co_await ilias::sleep(1s);
                    }
                }()
            };
        })
        .post("/post", [](Text<std::string> post) -> Text<std::string> {
            auto &[p] = post;
            std::cout << "post: " << p << std::endl;
            return { std::move(p) };
        })
        .get("/query", [](Query<UrlParams> query) -> Text<std::string> {
            std::string content;
            auto &[p] = query;
            for (auto &[k, v] : p) {
                content += k + "=" + v + "&";
            }
            if (!content.empty()) {
                content.pop_back();
            }
            return { std::move(content) };
        })
        .get("/wildcard/*/", [](Path<std::string> path) -> Text<std::string> {
            auto &[p] = path;
            return { std::move(p) };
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

    auto listener = co_await ilias::TcpBuilder{AF_INET}
        .option(ilias::sockopt::ReuseAddress{true})
        .bind("127.0.0.1:25565");

    auto [res, stop] = co_await ilias::whenAny(
        serve(std::move(listener.value()), std::move(router)),
        ilias::signal::ctrlC()
    );
    if (res && !res->has_value()) {
        std::cout << "Server error: " << res->error().message() << std::endl;
    }
    if (stop) {
        std::cout << "Server stopped" << std::endl;
    }
    co_return;
}
