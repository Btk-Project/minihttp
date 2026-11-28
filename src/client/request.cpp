module minihttp;

import std;

namespace minihttp::client {

auto Request::send(this Request self, Client &client) -> IoTask<Response> {
    return client.send(std::move(self));
}

} // namespace minihttp::client