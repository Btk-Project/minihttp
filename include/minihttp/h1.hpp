#pragma once

#include <minihttp/defines.hpp>
#include <minihttp/method.hpp>
#include <ilias/io/traits.hpp>
#include <ilias/io/stream.hpp>

namespace minihttp {

// Import some types
using ilias::Stream;
using ilias::Buffer;

template <Stream T>
class Http1Connection {
public:
    auto send();
    auto recv();

    auto isOpen() const -> bool;

    auto nextLayer() -> T & {
        return mStream.nextLayer();
    }
private:
    ilias::BufReader<T> mStream;
};

template <Stream T>
class Http1Stream {
public:
    auto discard();

    auto read();
    auto readHeader();

    auto write();
    auto writeHeader();
private:
    Http1Connection<T> *mCon = nullptr;
};

} // namespace minihttp