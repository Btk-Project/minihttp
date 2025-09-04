#include <ilias/platform.hpp>
#include <ilias/signal.hpp>
#include <ilias/task.hpp>
#include <ilias/net.hpp>
#include <minihttp/h1.hpp>
#include <iostream>

using namespace ilias::literals;

auto handleConn(ilias::TcpClient tcpStream) -> ilias::Task<void> 
try {
    auto conn = minihttp::Http1Connection{std::move(tcpStream)};
    auto method = minihttp::Method {};
    auto path = std::string {};
    auto headers = minihttp::Headers {};
    while (true) {
        auto stream = (co_await conn.recvStream()).value();
        path.clear();
        headers.clear();

        (co_await stream.readRequest(method, path, headers)).value();
        (co_await stream.writeResponse(minihttp::Status::Ok, {})).value();
        (co_await stream.writeAll("<html><body>Hello World!</body></html>"_bin)).value();
        (co_await stream.writeEnd()).value();
        (co_await stream.flush()).value();
    }
}
catch (ilias::BadExpectedAccess<std::error_code> &e) {
    std::cerr << "Io Error: " << e.error().message() << std::endl;
}
catch (std::exception &e) {
    std::cerr << "Exception: " << e.what() << std::endl;
}

auto server() -> ilias::Task<void> {
    auto listener = (co_await ilias::TcpListener::bind("127.0.0.1:25565")).value();
    std::cout << "Listening on " << listener.localEndpoint().value().toString() << std::endl;
    while (true) {
        auto [stream, addr] = (co_await listener.accept()).value();
        std::cout << "Accepted connection from " << addr.toString() << std::endl;
        ilias::spawn(handleConn(std::move(stream)));
    }
}

void ilias_main() {
    auto [sv, ctrlc] = co_await ilias::whenAny(server(), ilias::signal::ctrlC());
}