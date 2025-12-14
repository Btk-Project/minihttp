#include <ilias/fs/console.hpp>
#include <ilias/platform.hpp>
#include <ilias/signal.hpp>
#include <ilias/task.hpp>
#include <minihttp/url_stream.hpp>
#include <minihttp/ws.hpp>
#include <iostream>

auto consoleInput(auto &ws) -> ilias::IoTask<void> {
    auto in = co_await ilias::Console::fromStdin();
    if (!in) {
        co_return ilias::Err(in.error());
    }
    auto reader = ilias::BufReader { std::move(*in) };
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
        MINIHTTP_TRY(co_await ws.writeText(*line));
#else
        auto writer = co_await ws.writeMessage(minihttp::WsMessageType::Text);
        if (!writer) {
            co_return ilias::Err(writer.error());
        }
        MINIHTTP_TRY(co_await writer->write(ilias::makeBuffer(*line)));
        MINIHTTP_TRY(co_await writer->shutdown());
#endif
        MINIHTTP_TRY(co_await ws.flush());
    }
    co_return {};
}

auto wsReader(auto &ws) -> ilias::IoTask<void> {

#if 0
    auto buffer = std::vector<std::byte> {};
    auto type = minihttp::WsMessageType {};
    while (true) {
        MINIHTTP_TRY(co_await ws.readContent(buffer, type));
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
        MINIHTTP_TRY(co_await reader->readToEnd(content));
        std::cout << "Received: " << content << std::endl;
    }
#endif
}

auto wsTest() -> ilias::IoTask<void> {
    auto tlsContext = ilias::TlsContext {};

    // Prepare
    auto ws = minihttp::WebSocket { 
        minihttp::UrlStream { tlsContext, "wss://echo.websocket.org" }
    };
    auto headers = minihttp::Headers {
        { "Host", "echo.websocket.org" }  
    };
    MINIHTTP_TRY(co_await ws.open("/", headers));
    MINIHTTP_TRY(co_await ws.writeText("Hello, world!"));
    MINIHTTP_TRY(co_await ws.flush());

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
    MINIHTTP_TRY(co_await ws.shutdown());
    MINIHTTP_TRY(co_await ws.flush());
    co_return {};
}

void ilias_main() {
    if (auto res = co_await wsTest(); !res) {
        std::cerr << "Error: " << res.error().message() << std::endl;
    }
    co_return;
}