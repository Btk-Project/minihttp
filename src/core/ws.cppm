module;

#include <ilias/macros.hpp>
#include <cassert>

export module minihttp:ws;

import :prelude;
import :headers;
import :base64;
import :method;
import :status;
import :error;
import :sha1;
import :h1;

import ilias;
import std;

namespace minihttp {

// Internal use
// using ilias::MutableBuffer;
// using ilias::Buffer;
// using ilias::IoTask;
// using ilias::Stream;

// The detail for the websocket
namespace ws {

/**
 * @brief The websocket frame
 * 
 */
struct Frame {
    enum Opcode : std::uint8_t {
        Continuation = 0,
        Text         = 1,
        Binary       = 2,
        Close        = 8,
        Ping         = 9,
        Pong         = 10,  
    };

    std::uint8_t fin        : 1 = 0;
    std::uint8_t rsv1       : 1 = 0;
    std::uint8_t rsv2       : 1 = 0;
    std::uint8_t rsv3       : 1 = 0;
    std::uint8_t opcode     : 4 = 0;
    std::uint8_t mask       : 1 = 0;
    std::uint8_t payloadLen : 7 = 0;
};

static_assert(sizeof(Frame) == 2, "Frame should be 2 bytes");

// Key for masking
using MaskKey = std::array<std::byte, 4>;

// Mask utils
inline auto applyMask(MutableBuffer buffer, const MaskKey &maskKey, std::size_t offset = 0) -> void {
    if (maskKey == MaskKey {}) { // All zeros, no need to mask
        return;
    }

    auto idx = size_t {0};
    for (auto &b : buffer) {
        b ^= maskKey[(offset + idx) % 4];
        idx += 1;
    }
}

}; // namespace ws

// Public API
export {

/**
 * @brief The websocket close event
 * 
 */
struct WsCloseEvent {
    int         code     = 1005;
    std::string message  = "";
    bool        wasClean = false;
};

enum WsMessageType : std::uint8_t {
    Text   = 1,
    Binary = 2,
};

enum WsCloseCode   : std::uint16_t {
    NormalClosure           = 1000,
    GoingAway               = 1001,
    ProtocolError           = 1002,
    UnsupportedData         = 1003,
    NoStatus                = 1005,
    AbnormalClosure         = 1006,
    InvalidFramePayloadData = 1007,
    PolicyViolation         = 1008,
    MessageTooBig           = 1009,
    MandatoryExtension      = 1010,
    InternalError           = 1011,
    ServiceRestart          = 1012,
    TryAgainLater           = 1013,
    BadGateway              = 1014,
    TlsHandshake            = 1015,  
};

enum WsState {
    Uninitialized,
    Open,       // We are open
    Closing,    // We are closing (peer or self request to close, but the close frame is not sent yet)
    Closed,
};

template <Stream T>
class WsMessageReader;

template <Stream T>
class WsMessageWriter;

/**
 * @brief The websocket class
 * 
 * @tparam T The underlying stream
 */
template <Stream T>
class WebSocket {
public:
    explicit WebSocket(ilias::BufStream<T> stream) : mStream(std::move(stream)) {}
    explicit WebSocket(T stream) : WebSocket(ilias::BufStream<T>{std::move(stream)}) {}
    WebSocket(const WebSocket &) = delete;
    WebSocket(WebSocket &&) = default;
    WebSocket() = default;

    // TODO Accept
    /**
     * @brief Server side accept the stream
     * 
     * @return IoTask<void> 
     */
    auto accept() -> IoTask<void>;

    /**
     * @brief Client side open the stream
     * 
     * @param path The path to send the http request
     * @param headers The headers to send the http request (this function will add Upgrade and Connection headers)
     * @return IoTask<void> 
     */
    auto open(std::string_view path, Headers headers) -> IoTask<void>;

    // NOTE: The reading / writing functions can be called concurrently (it is duplex)
    // Reading
    // Streaming message
    /**
     * @brief Start reading an new message
     * 
     * @return IoTask<WsMessageReader<T> > 
     */
    auto readMessage() -> IoTask<WsMessageReader<T> >;

    // Single message
    /**
     * @brief Read a single message
     * 
     * @param buffer The buffer to read 
     * @param type The type of the message
     * @return IoTask<size_t> The size of the message
     */
    auto readContent(std::vector<std::byte> &buffer, WsMessageType &type) -> IoTask<size_t>;

    // Writing
    // Single message
    /**
     * @brief Write a single message
     * 
     * @param buffer The buffer to write
     * @param type The type of the message
     * @return IoTask<void> 
     */
    auto writeContent(Buffer buffer, WsMessageType type) -> IoTask<void>;

    // Streaming message
    /**
     * @brief Start writing an new message
     * 
     * @param type 
     * @return IoTask<WsMessageWriter<T> > 
     */
    auto writeMessage(WsMessageType type) -> IoTask<WsMessageWriter<T> >;

    /**
     * @brief Write a single text message
     * 
     * @param text The text to write
     * @return IoTask<void> 
     */
    auto writeText(std::string_view text) -> IoTask<void>;

    /**
     * @brief Shutdown the websocket, doing graceful close
     * 
     * @param code 
     * @param message 
     * @return IoTask<void> 
     */
    auto shutdown(std::uint16_t code = WsCloseCode::NormalClosure, std::string_view message = {}) -> IoTask<void>;

    /**
     * @brief Flush the output buffer
     * 
     * @return IoTask<void> 
     */
    auto flush() -> IoTask<void>;
    // Writing End

    // Operators
    auto operator =(const WebSocket &) -> WebSocket & = delete;
    auto operator =(WebSocket &&other) -> WebSocket & = default;

    explicit operator bool() const noexcept { return bool(mStream); }
private:
    auto writeFrame(ws::Frame frame, Buffer buffer) -> IoTask<void>;
    auto readFrameHeader(ws::Frame &frame, ws::MaskKey &key, size_t &payloadLen) -> IoTask<void>;

    ilias::BufStream<T>           mStream;
    std::unique_ptr<std::mt19937> mRandom; // For generating the Sec-WebSocket-Key & mask
    std::unique_ptr<ilias::Mutex> mWriteMutex; // For protecting the write
    std::optional<WsCloseEvent>   mCloseEvent; // The close event
    bool                          mIsClient = false; // Is this websocket is opened as an client
    bool                          mHasWriter = false; // Is there an writer alive?
    bool                          mHasReader = false; // Is there an reader alive?
    WsState                       mState = WsState::Uninitialized;
friend class WsMessageReader<T>;
friend class WsMessageWriter<T>;
};

/**
 * @brief A reader for an single websocket message, if user drop it before read the whole message, the websocket will be broken
 * 
 * @tparam T 
 */
template <Stream T>
class WsMessageReader final : public ilias::ReadableExt<WsMessageReader<T> > { // Adding extra read method from ilias
public:
    WsMessageReader(const WebSocket<T> &ws) = delete;
    WsMessageReader(WsMessageReader<T> &&) = default;
    WsMessageReader() = default;

    // Readable concept
    auto read(MutableBuffer buffer) -> IoTask<size_t>;

    // Get the message type
    auto type() const -> WsMessageType { return mType; }

    // Operators...
    auto operator =(const WsMessageReader &) -> WsMessageReader & = delete;
    auto operator =(WsMessageReader &&other) -> WsMessageReader & = default;

    explicit operator bool() const noexcept { return bool(mWs); }
private:
    explicit WsMessageReader(WebSocket<T> *ws, ws::Frame frame, ws::MaskKey key, size_t len) : 
        mWs(ws), mType(WsMessageType(frame.opcode)), mMaskKey(key), mPayloadLen(len), mFin(frame.fin)
    {
        mWs->mHasReader = true;
    }

    struct Deleter {
        bool eof = false;
        auto operator()(WebSocket<T> *ws) const -> void {
            if (!eof) {
                ws->mState = WsState::Closed; // Illegal state, mark as closed
            }
            ws->mHasReader = false;
        }
    };
    using WebSocketRef = std::unique_ptr<WebSocket<T>, Deleter>;

    WebSocketRef  mWs = nullptr;
    WsMessageType mType = WsMessageType::Text;
    ws::MaskKey   mMaskKey = {};   // The key to apply mask
    size_t        mOffset = 0;     // The offset of the payload, already read
    size_t        mPayloadLen = 0; // The length of the payload
    bool          mFin = false;    // Did we read the fin frame's header ?
friend class WebSocket<T>;
};

/**
 * @brief The writer for an single websocket message, the user should call shutdown() end and flush() send the message
 *  If the user drop it before shutdown(), the websocket will be broken
 * 
 * @tparam T 
 */
template <Stream T>
class WsMessageWriter final : public ilias::WritableExt<WsMessageWriter<T> > { // Adding extra write method from ilias
public:
    WsMessageWriter(const WebSocket<T> &ws) = delete;
    WsMessageWriter(WsMessageWriter<T> &&) = default;
    WsMessageWriter() = default;

    // Writable concept
    auto write(Buffer buffer) -> IoTask<size_t>;
    auto shutdown() -> IoTask<void>;

    // Flush, as same as WebSocket<T>::flush(), put it for satisfy the concept
    auto flush() -> IoTask<void>;

    // Operators...
    auto operator =(const WsMessageWriter &) -> WsMessageWriter & = delete;
    auto operator =(WsMessageWriter &&other) -> WsMessageWriter & = default;

    explicit operator bool() const noexcept { return bool(mWs); }
private:
    explicit WsMessageWriter(WebSocket<T> *ws, WsMessageType type) : 
        mWs(ws), mType(type)
    { 
        ws->mHasWriter = true;
    }

    struct Deleter {
        bool fin = false;
        auto operator()(WebSocket<T> *ws) const -> void {
            if (!fin) {
                ws->mState = WsState::Closed; // Illegal state, mark as closed
            }
            ws->mHasWriter = false;
        }
    };
    using WebSocketRef = std::unique_ptr<WebSocket<T>, Deleter>;

    WebSocketRef  mWs = nullptr;
    std::uint8_t  mType = WsMessageType::Text; // Use uint8_t, because it may replace to Continuation and i don't want to expose Continuation in WsMessageType
friend class WebSocket<T>;
};

} // export

// Implementation
template <Stream T>
auto WebSocket<T>::open(std::string_view path, Headers headers) -> IoTask<void> {
    if (!headers.contains(Headers::Host)) {
        co_return Err<HttpError>(HttpError::MissingHostHeader);
    }
    auto conn = Http1Connection<T>{ std::exchange(mStream, {}) };
    auto stream = co_await conn.sendStream();
    if (!stream) {
        co_return Err<std::error_code>(stream.error());
    }

    // Generate the Sec-WebSocket-Key
    mRandom = std::make_unique<std::mt19937>(std::random_device {}());
    auto bytes = std::array<std::byte, 16> {};
    auto dis = std::uniform_int_distribution<std::uint16_t> {0, 255};
    for (auto &b : bytes) {
        b = std::byte { static_cast<std::uint8_t>(dis(*mRandom)) };
    }
    auto key = base64::encode(bytes);
    auto key2 = base64::encode(detail::sha1(key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"));

    // Update headers
    headers.append("Upgrade", "websocket");
    headers.append("Connection", "Upgrade");
    headers.append("Sec-WebSocket-Version", "13");
    headers.append("Sec-WebSocket-Key", key);

    // Send the request...
    ILIAS_CO_TRYV(co_await stream->writeRequest(Method::Get, path, headers));
    ILIAS_CO_TRYV(co_await stream->writeEnd());
    ILIAS_CO_TRYV(co_await stream->flush());

    // Read the response...
    auto rheaders = Headers {};
    auto status = Status {};
    ILIAS_CO_TRYV(co_await stream->readResponse(status, rheaders));
    if (status != Status::SwitchingProtocols) {
        co_return Err<WsError>(WsError::BadHandshake);
    }

    // Check headers...
    if (rheaders.value("Upgrade") != "websocket") {
        co_return Err<WsError>(WsError::BadHandshake);
    }
    if (rheaders.value("Sec-WebSocket-Accept") != key2) {
        co_return Err<WsError>(WsError::BadHandshake);
    }

    // Done here
    mWriteMutex = std::make_unique<ilias::Mutex>();
    mIsClient = true;
    mStream = conn.detach();
    mState = WsState::Open;

#if !defined(NDEBUG)
    std::printf("[minihttp] ws open '%s' done\n", std::string(path).c_str());
#endif // NDEBUG

    co_return {};
}

// Shutdown
template <Stream T>
auto WebSocket<T>::shutdown(std::uint16_t code, std::string_view reason) -> IoTask<void> {
    if (mState == WsState::Uninitialized) {
        co_return Err<WsError>(WsError::BadState);
    }
    if (mState == WsState::Closed) {
        co_return Err<WsError>(WsError::Closed);
    }
    code = ilias::hostToNetwork(code);

    // Send the close frame
    auto frame = ws::Frame {
        .fin = 1,
        .opcode = ws::Frame::Close
    };
    auto content = std::vector<std::byte> {};
    auto codeBytes = std::bit_cast<std::array<std::byte, 2> >(code);
    auto reasonBytes = ilias::makeBuffer(reason);

    content.reserve(2 + reason.size());
    content.insert(content.end(), codeBytes.begin(), codeBytes.end());
    content.insert(content.end(), reasonBytes.begin(), reasonBytes.end());
    auto guard = co_await mWriteMutex->lock();
    ILIAS_CO_TRYV(co_await writeFrame(frame, content));
    ILIAS_CO_TRYV(co_await flush());
    mState = WsState::Closed;
    co_return {};
}

// Single message
template <Stream T>
auto WebSocket<T>::writeContent(Buffer buffer, WsMessageType type) -> IoTask<void> {
    if (mState != WsState::Open || mHasWriter) {
        co_return Err<WsError>(WsError::BadState);
    }
    auto frame = ws::Frame {
        .fin = 1,
        .opcode = static_cast<std::uint8_t>(type)
    };
    auto guard = co_await mWriteMutex->lock();
    co_return co_await writeFrame(frame, buffer);
}

template <Stream T>
auto WebSocket<T>::writeText(std::string_view text) -> IoTask<void> {
    return writeContent(ilias::makeBuffer(text), WsMessageType::Text);
}

template <Stream T>
auto WebSocket<T>::readContent(std::vector<std::byte> &buffer, WsMessageType &type) -> IoTask<size_t> {
    if (mState == WsState::Closed) {
        co_return Err<WsError>(WsError::Closed);
    }
    if (mState != WsState::Open || mHasReader) {
        co_return Err<WsError>(WsError::BadState);
    }
    buffer.clear();
    auto frame = ws::Frame {};
    auto maskKey = ws::MaskKey {};
    auto payloadLen = size_t {};
    auto readed = size_t {};
    auto first = true;
    while (true) {
        ILIAS_CO_TRYV(co_await readFrameHeader(frame, maskKey, payloadLen));
        if (first) { // The first frame must be a text or binary message, can't be continuation
            if (frame.opcode != ws::Frame::Text && frame.opcode != ws::Frame::Binary) {
                co_return Err<WsError>(WsError::BadFrame);
            }
            type = static_cast<WsMessageType>(frame.opcode);
            first = false;
        }
        else if (frame.opcode != ws::Frame::Continuation) { // The second frame must be a continuation
            co_return Err<WsError>(WsError::BadFrame);
        }

        // Read the payload
        if (payloadLen > 0) {
            buffer.resize(buffer.size() + payloadLen);
            auto span = std::span {buffer}.subspan(readed, payloadLen);
            ILIAS_CO_TRYV(co_await mStream.readAll(span));
            readed += payloadLen;

            // Apply the mask
            if (frame.mask) {
                ws::applyMask(span, maskKey);
            }
        }

        // Last frame?
        if (frame.fin) {
            break;
        }
    }
    co_return readed;
}

// Flush
template <Stream T>
auto WebSocket<T>::flush() -> IoTask<void> {
    auto guard = co_await mWriteMutex->lock();
    co_return co_await mStream.flush();
}

// Read
template <Stream T>
auto WebSocket<T>::readFrameHeader(ws::Frame &frame, ws::MaskKey &maskKey, size_t &payloadLen) -> IoTask<void> {
    while (true) {
        auto rawFrame = std::array<std::byte, 2> {};
        ILIAS_CO_TRYV(co_await mStream.readAll(rawFrame));

        // Parse the frame
        auto byte1       = std::to_integer<std::uint8_t>(rawFrame[0]);
        auto byte2       = std::to_integer<std::uint8_t>(rawFrame[1]);
        frame.fin        = (byte1 & 0x80) >> 7;
        frame.rsv1       = (byte1 & 0x40) >> 6;
        frame.rsv2       = (byte1 & 0x20) >> 5;
        frame.rsv3       = (byte1 & 0x10) >> 4;
        frame.opcode     = (byte1 & 0x0F);
        frame.mask       = (byte2 & 0x80) >> 7;
        frame.payloadLen = (byte2 & 0x7F);

        // Get the size
        switch (frame.payloadLen) {
            case 126: {
                // Still need to read 2 bytes
                std::uint16_t len = 0;
                ILIAS_CO_TRYV(co_await mStream.readAll(ilias::makeBuffer(&len, sizeof(len))));
                payloadLen = ilias::networkToHost(len);
                break;
            }
            case 127: {
                // Still need to read 8 bytes
                std::uint64_t len = 0;
                ILIAS_CO_TRYV(co_await mStream.readAll(ilias::makeBuffer(&len, sizeof(len))));
                payloadLen = ilias::networkToHost(len);
                break;
            }
            default: {
                assert(frame.payloadLen < 126); // 126 and 127 are used for extended payload length
                payloadLen = frame.payloadLen;
                break;
            }
        }

        // Check frame
        if (mIsClient && (frame.mask || frame.rsv1 || frame.rsv2 || frame.rsv3)) { // Server must not mask the frame
            co_return Err<WsError>(WsError::BadFrame);
        }
        else if (!mIsClient && !frame.mask) { // Client must mask the frame
            co_return Err<WsError>(WsError::BadFrame);
        }
        if (frame.opcode >= 8 && (frame.fin == 0 || frame.payloadLen > 125)) { // Control frames must be final and size <= 125
            co_return Err<WsError>(WsError::BadFrame);
        }

        // This frame is masked, read the mask key
        if (frame.mask) {
            ILIAS_CO_TRYV(co_await mStream.readAll(maskKey));
        }
        else {
            maskKey.fill(std::byte {0});
        }

#if !defined(NDEBUG)
        std::printf("[minihttp] ws read frame: fin=%d, opcode=%d, payloadLen=%zu\n", int(frame.fin), int(frame.opcode), payloadLen);
#endif // NDEBUG
        switch (frame.opcode) {
            case ws::Frame::Continuation:
            case ws::Frame::Text:
            case ws::Frame::Binary: co_return {};

            // TODO: Optimize the read the payload ?, just process in the mStream's input buffer?
            case ws::Frame::Ping: {
#if !defined(NDEBUG)
                std::printf("[minihttp] ws read ping frame\n");
#endif // NDEBUG
                auto data = std::make_unique<std::byte[]>(payloadLen);
                auto buf = std::span { data.get(), payloadLen };
                ILIAS_CO_TRYV(co_await mStream.readAll(buf));
                
                // Receive a ping frame, send a pong frame back;
                auto pongFrame = ws::Frame {
                    .fin    = 1,
                    .opcode = ws::Frame::Pong,
                };
                ws::applyMask(buf, maskKey);

                auto guard = co_await mWriteMutex->lock();
                ILIAS_CO_TRYV(co_await writeFrame(pongFrame, buf));
                continue;
            }
            case ws::Frame::Pong: {
#if !defined(NDEBUG)
                std::printf("[minihttp] ws read pong frame\n");
#endif // NDEBUG
                auto data = std::make_unique<std::byte[]>(payloadLen);
                auto buf = std::span { data.get(), payloadLen };
                ILIAS_CO_TRYV(co_await mStream.readAll(buf));
                // TODO: How to verify the pong frame?
                ws::applyMask(buf, maskKey);
                continue;
            }
            case ws::Frame::Close: {
                // Parse the close frame
#if !defined(NDEBUG)
                std::printf("[minihttp] ws read close frame\n");
#endif // NDEBUG
                mCloseEvent.emplace();
                if (payloadLen >= 2) {
                    auto data = std::make_unique<std::byte[]>(payloadLen);
                    auto buf = std::span { data.get(), payloadLen };
                    auto code = std::array<std::uint8_t, 2> {};

                    // Read the left payload
                    ILIAS_CO_TRYV(co_await mStream.readAll(buf));
                    ws::applyMask(buf, maskKey);

                    // Parse code
                    std::memcpy(code.data(), buf.data(), sizeof(code));
                    mCloseEvent->code = ilias::networkToHost(std::bit_cast<std::uint16_t>(code));

                    // Check has message ?
                    if (payloadLen > 2) { // Read the close message
                        auto msg = buf.subspan(2);
                        mCloseEvent->message = std::string { reinterpret_cast<char *>(msg.data()), msg.size() };
                    }
                }
                else {
                    // Assume the close code is 1005
                    mCloseEvent->code = WsCloseCode::NoStatus;
                }

                mState = WsState::Closing;
                mCloseEvent->wasClean = true; // Successfully received the close frame
                co_return Err<WsError>(WsError::Closed);
            }
            default: co_return Err<WsError>(WsError::BadFrame); // Invalid opcode
        }
    }
}

// Write 
template <Stream T>
auto WebSocket<T>::writeFrame(ws::Frame frame, Buffer buffer) -> IoTask<void> {
    auto frameSize = sizeof(ws::Frame);
    auto frameBuffer = mStream.prepare(sizeof(ws::Frame) + 8 + 4 + buffer.size()); // Header + max payload length + mask(if needed) + payload

    // Build the header
    if (buffer.size() > std::numeric_limits<std::uint16_t>::max()) { // Use 64 bit length
        auto size = ilias::hostToNetwork(uint64_t(buffer.size()));
        frame.payloadLen = 127;
        frameSize += sizeof(std::uint64_t);
        std::memcpy(frameBuffer.data() + sizeof(ws::Frame), &size, sizeof(size));
    }
    else if (buffer.size() >= 126) { // Use 16 bit length
        auto size = ilias::hostToNetwork(uint16_t(buffer.size()));
        frame.payloadLen = 126;
        frameSize += sizeof(std::uint16_t);
        std::memcpy(frameBuffer.data() + sizeof(ws::Frame), &size, sizeof(size));
    }
    else { // Use 7 bit length
        frame.payloadLen = uint8_t(buffer.size());
    }

    frame.mask = mIsClient; // Client must mask the frame

    std::uint8_t byte1 = 0;
    std::uint8_t byte2 = 0;
    byte1 |= frame.fin << 7;
    byte1 |= frame.rsv1 << 6;
    byte1 |= frame.rsv2 << 5;
    byte1 |= frame.rsv3 << 4;
    byte1 |= frame.opcode;
    byte2 |= frame.mask << 7;
    byte2 |= frame.payloadLen;
    frameBuffer[0] = std::byte(byte1);
    frameBuffer[1] = std::byte(byte2);

    // Write the mask if needed
    auto mask = ws::MaskKey {};
    if (frame.mask) {
        // Generate the mask
        assert(mRandom);

        auto dis = std::uniform_int_distribution<std::uint32_t> {};
        mask = std::bit_cast<ws::MaskKey>(dis(*mRandom));

        std::memcpy(frameBuffer.data() + frameSize, &mask, sizeof(mask));
        frameSize += 4;
    }

    // Copy the payload and mask it if needed
    if (!buffer.empty()) {
        std::memcpy(frameBuffer.data() + frameSize, buffer.data(), buffer.size());
        if (frame.mask) { // Apply the mask
            auto span = frameBuffer.subspan(frameSize, buffer.size());
            ws::applyMask(span, mask);
        }
        frameSize += buffer.size();
    }

    // Commit it
    mStream.commit(frameSize);

#if !defined(NDEBUG)
    std::printf("[minihttp] ws write frame: fin=%d, opcode=%d, payloadLen=%zu\n", int(frame.fin), int(frame.opcode), buffer.size());
#endif // NDEBUG
    co_return {};
}

// Writer
template <Stream T>
auto WebSocket<T>::writeMessage(WsMessageType type) -> IoTask<WsMessageWriter<T> > {
    if (mState == WsState::Closed) {
        co_return Err<WsError>(WsError::Closed);
    }
    if (mState != WsState::Open || mHasWriter) {
        co_return Err<WsError>(WsError::BadState);
    }
    co_return WsMessageWriter<T> { this, type };
}

template <Stream T>
auto WsMessageWriter<T>::write(Buffer buffer) -> IoTask<size_t> {
    if (mWs.get_deleter().fin) {
        co_return 0;
    }
    if (buffer.empty()) {
        co_return 0;
    }
    auto guard = co_await mWs->mWriteMutex->lock();
    auto type = std::exchange(mType, ws::Frame::Continuation); // Switch to continuation if we already write a frame
    auto frame = ws::Frame {
        .fin = 0,
        .opcode = type,
    };
    ILIAS_CO_TRYV(co_await mWs->writeFrame(frame, buffer));
    co_return buffer.size();
}

template <Stream T>
auto WsMessageWriter<T>::shutdown() -> IoTask<void> {
    auto fin = std::exchange(mWs.get_deleter().fin, true);
    if (fin) { // Already shutdown
        co_return {};
    }
    auto guard = co_await mWs->mWriteMutex->lock();
    auto type = std::exchange(mType, ws::Frame::Continuation); // as same as write
    auto frame = ws::Frame {
        .fin = 1,
        .opcode = type,
    };
    co_return co_await mWs->writeFrame(frame, Buffer {});
}

template <Stream T>
auto WsMessageWriter<T>::flush() -> IoTask<void> {
    return mWs->flush();
}

// TODO: Reader
template <Stream T>
auto WebSocket<T>::readMessage() -> IoTask<WsMessageReader<T> > {
    if (mState == WsState::Closed) {
        co_return Err<WsError>(WsError::Closed);
    }
    if (mState != WsState::Open || mHasReader) {
        co_return Err<WsError>(WsError::BadState);
    }
    auto frame = ws::Frame {};
    auto maskKey = ws::MaskKey {};
    auto payloadLen = size_t {};
    ILIAS_CO_TRYV(co_await readFrameHeader(frame, maskKey, payloadLen));
    if (frame.opcode != ws::Frame::Text && frame.opcode != ws::Frame::Binary) {
        co_return Err<WsError>(WsError::BadFrame);
    }
    co_return WsMessageReader<T> { this, frame, maskKey, payloadLen };
}

template <Stream T>
auto WsMessageReader<T>::read(MutableBuffer buffer) -> IoTask<size_t> {
    auto readed = size_t {};
    while (!buffer.empty()) {
        if (mOffset == mPayloadLen) { // Need for next header
            if (mFin) { // Last frame, no more data
                mWs.get_deleter().eof = true;
                break;
            }
            auto frame = ws::Frame {};
            ILIAS_CO_TRYV(co_await mWs->readFrameHeader(frame, mMaskKey, mPayloadLen));
            if (frame.opcode != ws::Frame::Continuation) {
                co_return Err<WsError>(WsError::BadFrame);
            }
            mFin = frame.fin;
            mOffset = 0;
            continue;
        }
        auto left = std::min(mPayloadLen - mOffset, buffer.size());
        auto span = buffer.subspan(0, left);
        ILIAS_CO_TRYV(co_await mWs->mStream.readAll(span));
        ws::applyMask(span, mMaskKey, mOffset);

        // Advance the cursor
        mOffset += left;
        readed += left;
        buffer = buffer.subspan(left);
    }
    co_return readed;
}

} // namespace minihttp