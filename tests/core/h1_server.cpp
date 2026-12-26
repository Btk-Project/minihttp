#include <ilias/platform.hpp>
#include <ilias/signal.hpp>
#include <ilias/task.hpp>
#include <ilias/net.hpp>
#include <minihttp/core/h1.hpp>
#include <iostream>

using namespace ilias::literals;

auto handleConn(ilias::TcpStream tcpStream) -> ilias::IoTask<void> {
    minihttp::Http1Connection conn{ilias::BufStream{std::move(tcpStream)}};
    minihttp::Method method{};
    std::string path{};
    minihttp::Headers headers{};
    while (true) {
        ILIAS_CO_TRY(auto stream, co_await conn.recvStream());
        path.clear();
        headers.clear();

        ILIAS_CO_TRYV(co_await stream.readRequest(method, path, headers));
        ILIAS_CO_TRYV(co_await stream.writeResponse(minihttp::Status::Ok, {}));
        ILIAS_CO_TRYV(co_await stream.writeAll("<html><body>Hello World!</body></html>"_bin));
        ILIAS_CO_TRYV(co_await stream.writeEnd());
        ILIAS_CO_TRYV(co_await stream.flush());
    }
    co_return {};
}

auto server() -> ilias::IoTask<void> {
    ILIAS_CO_TRY(auto listener, co_await ilias::TcpListener::bind("127.0.0.1:25565"));
    std::cout << "Listening on " << listener.localEndpoint().value().toString() << std::endl;
    while (true) {
        ILIAS_CO_TRY(auto res, co_await listener.accept());
        auto &[stream, addr] = res;
        std::cout << "Accepted connection from " << addr.toString() << std::endl;
        ilias::spawn(handleConn(std::move(stream)));
    }
    co_return {};
}

void ilias_main() {
    auto [sv, ctrlc] = co_await ilias::whenAny(server(), ilias::signal::ctrlC());
}