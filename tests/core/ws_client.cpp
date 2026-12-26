#include <ilias/platform.hpp>
#include <ilias/signal.hpp>
#include <ilias/task.hpp>
#include <ilias/io.hpp>
#include <minihttp/core/url_stream.hpp>
#include <minihttp/core/ws.hpp>
#include <iostream>

auto consoleInput(auto &ws) -> ilias::IoTask<void> {
    auto reader = ilias::BufReader { ilias::Stdin {} };
    while (true) {
        auto line = co_await reader.getline("\n");
        if (!line) {
            break;
        }
        // Remove windows '\r\n'
        if (line->ends_with("\r")) {
            line->pop_back();
        }
#if 0
        ILIAS_CO_TRYV(co_await ws.writeText(*line));
#else
        auto writer = co_await ws.writeMessage(minihttp::WsMessageType::Text);
        if (!writer) {
            co_return ilias::Err(writer.error());
        }
        ILIAS_CO_TRYV(co_await writer->write(ilias::makeBuffer(*line)));
        ILIAS_CO_TRYV(co_await writer->shutdown());
#endif
        ILIAS_CO_TRYV(co_await ws.flush());
    }
    co_return {};
}

auto wsReader(auto &ws) -> ilias::IoTask<void> {

#if 0
    auto buffer = std::vector<std::byte> {};
    auto type = minihttp::WsMessageType {};
    while (true) {
        ILIAS_CO_TRYV(co_await ws.readContent(buffer, type));
        auto text = std::string_view { reinterpret_cast<char*>(buffer.data()), buffer.size() };
        std::cout << "Received: " << text << std::endl;
    }
#else
    auto content = std::string {};
    while (true) {
        auto reader = co_await ws.readMessage();
        if (!reader) {
            co_return ilias::Err(reader.error());
        }
        content.clear();
        ILIAS_CO_TRYV(co_await reader->readToEnd(content));
        std::cout << "Received: " << content << std::endl;
    }
#endif
}

auto wsTest() -> ilias::IoTask<void> {
    auto tlsContext = ilias::TlsContext {};

    // Prepare
    minihttp::WebSocket ws { 
        ilias::BufStream {
            minihttp::UrlStream { tlsContext, "wss://echo.websocket.org" }
        }
    };
    minihttp::Headers headers {
        { "Host", "echo.websocket.org" }  
    };
    ILIAS_CO_TRYV(co_await ws.open("/", headers));
    ILIAS_CO_TRYV(co_await ws.writeText("Hello, world!"));
    ILIAS_CO_TRYV(co_await ws.flush());

    // Start
    auto [console, reader, quit] = co_await ilias::whenAny(
        consoleInput(ws),
        wsReader(ws),
        ilias::signal::ctrlC()
    );
    if (console && !console->has_value()) {
        std::cerr << "Error: happened while reading console input: " << console->error().message() << std::endl;
    }
    if (reader && !reader->has_value()) {
        std::cerr << "Error: happened while reading websocket: " << reader->error().message() << std::endl;
    }
    if (quit) {
        std::cerr << "Quit" << std::endl;
    }

    // Bye
    ILIAS_CO_TRYV(co_await ws.shutdown());
    ILIAS_CO_TRYV(co_await ws.flush());
    co_return {};
}

void ilias_main() {
    if (auto res = co_await wsTest(); !res) {
        std::cerr << "Error: " << res.error().message() << " At: " << res.error().category().name() << std::endl;
    }
    co_return;
}