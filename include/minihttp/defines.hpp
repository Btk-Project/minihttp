#pragma once

#include <ilias/task/task.hpp>
#include <ilias/io/error.hpp>
#include <ilias/buffer.hpp>
#include <ilias/defines.hpp>

#if !defined(_MINIHTTP_SOURCE_)
    #define MINIHTTP_API ILIAS_IMPORT
#else
    #define MINIHTTP_API ILIAS_EXPORT
#endif // _MINIHTTP_SOURCE_

namespace minihttp {
    using ilias::IoTask;
    using ilias::IoResult;
    using ilias::IoError;
    using ilias::MutableBuffer;
    using ilias::Buffer;
    using ilias::Err;

    template<class... Ts>
    struct Overloads : public Ts... { using Ts::operator()...; };
} // namespace minihttp