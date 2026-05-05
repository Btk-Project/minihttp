#include <ilias/platform.hpp>
#include <ilias/signal.hpp>
#include <ilias/task.hpp>
#include <ilias/net.hpp>
#include <minihttp/h1.hpp>
#include <iostream>

using namespace ilias::literals;

auto handleConn(ilias::TcpClient tcpStream) -> ilias::IoTask<void> {
    auto conn = minihttp::Http1Connection{std::move(tcpStream)};
    auto method = minihttp::Method {};
    auto path = std::string {};
    auto headers = minihttp::Headers {};
    while (true) {
        auto stream = ILIAS_CO_TRY(co_await conn.recvStream());
        path.clear();
        headers.clear();

        ILIAS_CO_TRY(co_await stream.readRequest(method, path, headers));
        ILIAS_CO_TRY(co_await stream.writeResponse(minihttp::Status::Ok, {}));
        ILIAS_CO_TRY(co_await stream.writeAll("<html><body>Hello World!</body></html>"_bin));
        ILIAS_CO_TRY(co_await stream.writeEnd());
        ILIAS_CO_TRY(co_await stream.flush());
    }
    co_return {};
}

auto server() -> ilias::IoTask<void> {
    auto listener = ILIAS_CO_TRY(co_await ilias::TcpListener::bind("127.0.0.1:25565"));
    std::cout << "Listening on " << listener.localEndpoint().value().toString() << std::endl;
    while (true) {
        auto [stream, addr] = ILIAS_CO_TRY(co_await listener.accept());
        std::cout << "Accepted connection from " << addr.toString() << std::endl;
        ilias::spawn(handleConn(std::move(stream)));
    }
    co_return {};
}

void ilias_main() {
    auto [sv, ctrlc] = co_await ilias::whenAny(server(), ilias::signal::ctrlC());
}