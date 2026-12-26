#pragma once

#include <ilias/defines.hpp>
#include <ilias/buffer.hpp>
#include <ilias/task.hpp>
#include <ilias/io.hpp>

#if !defined(_MINIHTTP_SOURCE_)
    #define MINIHTTP_API ILIAS_DLL_IMPORT
#else
    #define MINIHTTP_API ILIAS_DLL_EXPORT
#endif // _MINIHTTP_SOURCE_

#define MINIHTTP_THROW(...) \
    throw __VA_ARGS__

namespace minihttp {
    using ilias::IoGenerator;
    using ilias::IoResult;
    using ilias::IoError;
    using ilias::IoTask;
    using ilias::Task;
    using ilias::Generator;
    using ilias::MutableBuffer;
    using ilias::Buffer;
    using ilias::StreamView;
    using ilias::DynStream;
    using ilias::Stream;
    using ilias::Err;

    template <typename T>
    concept BufIo = ilias::BufReadable<T> && ilias::Writable<T>;

    using DynBufIo = ilias::BufStream<ilias::DynStream>;

    template<class... Ts>
    struct Overloads : public Ts... { using Ts::operator()...; };
} // namespace minihttp