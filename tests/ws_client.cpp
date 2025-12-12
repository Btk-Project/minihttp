#include <ilias/platform.hpp>
#include <minihttp/url_stream.hpp>
#include <minihttp/ws.hpp>
#include <iostream>

void ilias_main() {
    auto tlsContext = ilias::TlsContext {};

    // Prepare
    auto ws = minihttp::WebSocket { 
        minihttp::UrlStream { tlsContext, "wss://echo.websocket.org" }
    };
    auto headers = minihttp::Headers {
        { "Host", "echo.websocket.org" }  
    };
    auto res = co_await ws.open("/", headers);
    if (!res) {
        std::cerr << "Failed to open websocket: " << res.error().message() << std::endl;
    }
    co_return;
}