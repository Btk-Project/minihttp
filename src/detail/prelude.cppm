export module minihttp:prelude;

import ilias;
import std;

namespace minihttp {

// Overloads for visit std::variant
template <typename ...Ts>
struct Overloads : public Ts... {
    using Ts::operator()...;
};

// Workaround for MSVC module name lookup bug:
// Non-exported using-declarations are not found
// in other partitions of the same named module.
using MutableBuffer = ilias::MutableBuffer;
using Buffer = ilias::Buffer;

template <typename T>
using Generator = ilias::Generator<T>;

template <typename T>
using Task = ilias::Task<T>;

template <typename T>
using IoTask = ilias::IoTask<T>;

template <typename T>
using IoResult = ilias::IoResult<T>;

using IoError = ilias::IoError;

template <typename T>
using IoGenerator = ilias::IoGenerator<T>;

template <typename T>
concept Stream = ilias::Stream<T>;

// using ilias::MutableBuffer;
// using ilias::Buffer;
// using ilias::IoTask;
// using ilias::IoError;
// using ilias::Stream;

// using ilias::Err;
template <typename T>
using Err = std::unexpected<T>; // Workaround for clang module CTAD bug

} // namespace minihttp