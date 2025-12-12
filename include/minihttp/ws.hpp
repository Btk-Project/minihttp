#pragma once

#include <minihttp/detail/base64.hpp> // For handling the Sec-WebSocket-Key
#include <minihttp/detail/sha1.hpp> 
#include <minihttp/headers.hpp>
#include <minihttp/h1.hpp>
#include <ilias/sync/mutex.hpp>
#include <ilias/net.hpp>
#include <ilias/io.hpp>
#include <cstring>
#include <random>
#include <ranges>

namespace minihttp {

// The detail for the websocket
namespace ws {

/**
 * @brief The websocket frame
 * 
 */
struct Frame {
    enum Opcode : uint8_t {
        Continuation = 0,
        Text         = 1,
        Binary       = 2,
        Close        = 8,
        Ping         = 9,
        Pong         = 10,  
    };

    uint8_t fin        : 1 = 0;
    uint8_t rsv1       : 1 = 0;
    uint8_t rsv2       : 1 = 0;
    uint8_t rsv3       : 1 = 0;
    uint8_t opcode     : 4 = 0;
    uint8_t mask       : 1 = 0;
    uint8_t payloadLen : 7 = 0;
};

/**
 * @brief The websocket close event
 * 
 */
struct CloseEvent {
    int         code     = 1005;
    std::string message  = "";
    bool        wasClean = false;
};

enum MessageType : uint8_t {
    TextMessage   = 1,
    BinaryMessage = 2,
};

enum CloseCode   : uint16_t {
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

// Key for masking
using MaskKey = std::array<std::byte, 4>;

static_assert(sizeof(Frame) == 2, "Frame should be 2 bytes");

}; // namespace ws

// Import concept
using ilias::Stream;

// Import type
using WsMessageType = ws::MessageType;
using WsCloseEvent = ws::CloseEvent;
using WsCloseCode = ws::CloseCode;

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
    explicit WebSocket(T stream) : WebSocket(ilias::BufStream<T>(std::move(stream))) {}
    WebSocket(const WebSocket &) = delete;
    WebSocket(WebSocket &&) = default;
    WebSocket() = default;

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

    /**
     * @brief Shutdown the websocket, doing graceful close
     * 
     * @param code 
     * @param message 
     * @return IoTask<void> 
     */
    auto shutdown(uint16_t code = WsCloseCode::NormalClosure, std::string_view message = {}) -> IoTask<void>;

    /**
     * @brief Start reading an new message
     * 
     * @return IoTask<WsMessageReader<T> > 
     */
    auto readMessage() -> IoTask<WsMessageReader<T> >;

    /**
     * @brief Start writing an new message
     * 
     * @param type 
     * @return IoTask<WsMessageWriter<T> > 
     */
    auto writeMessage(WsMessageType type) -> IoTask<WsMessageWriter<T> >;

    // Operators
    auto operator =(const WebSocket &) -> WebSocket & = delete;
    auto operator =(WebSocket &&other) -> WebSocket & = default;

    explicit operator bool() const noexcept { return bool(mStream); }
private:
    auto writeFrame(ws::Frame frame, Buffer buffer) -> IoTask<void>;
    auto readFrame(ws::Frame &frame, ws::MaskKey &key, size_t &payloadLen) -> IoTask<void>;

    enum State {
        Uninitialized,
        ClientOpen, // We are the client
        ServerOpen, // We are the server
        Closed,
    };

    ilias::BufStream<T>           mStream;
    std::unique_ptr<std::mt19937> mRandom; // For generating the Sec-WebSocket-Key & mask
    std::unique_ptr<ilias::Mutex> mWriteMutex; // For protecting the write
    std::optional<WsCloseEvent>   mCloseEvent; // The close event
    State                         mState = State::Uninitialized;
friend class WsMessageReader<T>;
friend class WsMessageWriter<T>;
};

/**
 * @brief A reader for an single websocket message, if user drop it before read the whole message, the websocket will be broken
 * 
 * @tparam T 
 */
template <Stream T>
class WsMessageReader final : public ilias::ReadableMethod<WsMessageReader<T> > { // Adding extra read method from ilias
public:
    WsMessageReader(const WebSocket<T> &ws) = delete;
    WsMessageReader(WsMessageReader<T> &&) = default;
    WsMessageReader() = default;

    // Readable concept
    auto read(MutableBuffer buffer) -> IoTask<size_t>;
private:
    WsMessageReader(WebSocket<T> *ws, WsMessageType type, bool isClient) : mWs(ws), mType(type), mIsClient(isClient) {}

    WebSocket<T> *mWs = nullptr;
    WsMessageType mType = WsMessageType::TextMessage;
    bool          mIsClient = false;
friend class WebSocket<T>;
};

/**
 * @brief The writer for an single websocket message, the user should call flush() end and send the message, the websocket will be broken
 * 
 * @tparam T 
 */
template <Stream T>
class WsMessageWriter final : public ilias::WritableMethod<WsMessageWriter<T> > { // Adding extra write method from ilias
public:
    WsMessageWriter(const WebSocket<T> &ws) = delete;
    WsMessageWriter(WsMessageWriter<T> &&) = default;
    WsMessageWriter() = default;

    // Writable concept
    auto write(Buffer buffer) -> IoTask<size_t>;
    auto shutdown() -> IoTask<void>;
    auto flush() -> IoTask<void>;
private:
    WsMessageWriter(WebSocket<T> *ws, WsMessageType type, bool isClient) : mWs(ws), mType(type), mIsClient(isClient) {}

    WebSocket<T> *mWs = nullptr;
    WsMessageType mType = WsMessageType::TextMessage;
    bool          mIsClient = false;
friend class WebSocket<T>;
};


// Implementation
template <Stream T>
auto WebSocket<T>::open(std::string_view path, Headers headers) -> IoTask<void> {
    if (!headers.contains(Headers::Host)) {
        co_return Err(HttpError::MissingHostHeader);
    }
    auto conn = Http1Connection<T> { std::exchange(mStream, {}) };
    auto stream = co_await conn.sendStream();
    if (!stream) {
        co_return Err(stream.error());
    }

    // Generate the Sec-WebSocket-Key
    mRandom = std::make_unique<std::mt19937>(std::random_device {}());
    auto bytes = std::array<std::byte, 16> {};
    auto dis = std::uniform_int_distribution<uint16_t> {0, 255};
    for (auto &b : bytes) {
        b = std::byte { static_cast<uint8_t>(dis(*mRandom)) };
    }
    auto key = base64::encode(bytes);
    auto key2 = base64::encode(detail::sha1(key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"));

    // Update headers
    headers.append("Upgrade", "websocket");
    headers.append("Connection", "Upgrade");
    headers.append("Sec-WebSocket-Version", "13");
    headers.append("Sec-WebSocket-Key", key);

    // Send the request...
    MINIHTTP_TRY(co_await stream->writeRequest(Method::Get, path, headers));
    MINIHTTP_TRY(co_await stream->writeEnd());
    MINIHTTP_TRY(co_await stream->flush());

    // Read the response...
    auto rheaders = Headers {};
    auto status = Status {};
    MINIHTTP_TRY(co_await stream->readResponse(status, rheaders));
    if (status != Status::SwitchingProtocols) {
        co_return Err(WsError::BadHandshake);
    }

    // Check headers...
    if (rheaders.value("Upgrade") != "websocket") {
        co_return Err(WsError::BadHandshake);
    }
    if (rheaders.value("Sec-WebSocket-Accept") != key2) {
        co_return Err(WsError::BadHandshake);
    }

    // Done here
    mWriteMutex = std::make_unique<ilias::Mutex>();
    mStream = conn.detach();
    mState = State::ClientOpen;

#if !defined(NDEBUG)
    ::fprintf(stderr, "[minihttp] ws open '%s' done\n", std::string(path).c_str());
#endif // NDEBUG

    co_return {};
}

// Read
template <Stream T>
auto WebSocket<T>::readFrame(ws::Frame &frame, ws::MaskKey &maskKey, size_t &payloadLen) -> IoTask<void> {
    auto unmask = [&](MutableBuffer buffer) {
        for (auto &[idx, b] : buffer | std::views::enumerate) {
            b ^= maskKey[idx % 4];
        }
    };
    while (true) {
        auto rawFrame = std::array<std::byte, 2> {};
        MINIHTTP_TRY(co_await mStream.readAll(rawFrame));

        // Parse the frame
        uint8_t byte1 = std::to_integer<uint8_t>(rawFrame[0]);
        uint8_t byte2 = std::to_integer<uint8_t>(rawFrame[1]);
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
                uint16_t len = 0;
                MINIHTTP_TRY(co_await mStream.readAll(ilias::makeBuffer(&len, sizeof(len))));
                payloadLen = ilias::networkToHost(len);
                break;
            }
            case 127: {
                // Still need to read 8 bytes
                uint64_t len = 0;
                MINIHTTP_TRY(co_await mStream.readAll(ilias::makeBuffer(&len, sizeof(len))));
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
        if (mState == State::ClientOpen && (frame.mask || frame.rsv1 || frame.rsv2 || frame.rsv3)) { // Server must not mask the frame
            co_return Err(WsError::BadFrame);
        }
        else if (mState == State::ServerOpen && !frame.mask) { // Client must mask the frame
            co_return Err(WsError::BadFrame);
        }
        if (frame.opcode >= 8 && (frame.fin == 0 || frame.payloadLen > 125)) { // Control frames must be final and size <= 125
            co_return Err(WsError::BadFrame);
        }

        // This frame is masked, read the mask key
        if (frame.mask) {
            MINIHTTP_TRY(co_await mStream.readAll(maskKey));
        }
        else {
            maskKey.fill(std::byte {0});
        }

#if !defined(NDEBUG)
        ::fprintf(stderr, "[minihttp] ws read frame: fin=%d, opcode=%d, payloadLen=%zu\n", int(frame.fin), int(frame.opcode), payloadLen);
#endif // NDEBUG
        switch (frame.opcode) {
            case ws::Frame::Continuation:
            case ws::Frame::Text:
            case ws::Frame::Binary: co_return {};

            // TODO: Optimize the read the payload ?, just process in the mStream's input buffer?
            case ws::Frame::Ping: {
#if !defined(NDEBUG)
                ::fprintf(stderr, "[minihttp] ws read ping frame\n");
#endif // NDEBUG
                auto data = std::make_unique<std::byte[]>(payloadLen);
                auto buf = std::span { data.get(), payloadLen };
                MINIHTTP_TRY(co_await mStream.readAll(buf));
                
                // Receive a ping frame, send a pong frame back;
                ws::Frame pongFrame {
                    .fin    = 1,
                    .opcode = ws::Frame::Pong,
                };
                unmask(buf);

                auto guard = co_await mWriteMutex->lock();
                MINIHTTP_TRY(co_await writeFrame(pongFrame, buf));
                continue;
            }
            case ws::Frame::Pong: {
#if !defined(NDEBUG)
                ::fprintf(stderr, "[minihttp] ws read pong frame\n");
#endif // NDEBUG
                auto data = std::make_unique<std::byte[]>(payloadLen);
                auto buf = std::span { data.get(), payloadLen };
                MINIHTTP_TRY(co_await mStream.readAll(buf));
                // TODO: How to verify the pong frame?
                unmask(buf);
                continue;
            }
            case ws::Frame::Close: {
                // Parse the close frame
#if !defined(NDEBUG)
                ::fprintf(stderr, "[minihttp] ws read close frame\n");
#endif // NDEBUG
                mCloseEvent.emplace();
                if (payloadLen < 2) {
                    // Assume the close code is 1005
                    payloadLen = 2;
                    co_return Err(WsError::WebSocketClosed);
                }
                auto data = std::make_unique<std::byte[]>(payloadLen);
                auto buf = std::span { data.get(), payloadLen };
                auto code = std::array<uint8_t, 2> {};

                // Read the left payload
                MINIHTTP_TRY(co_await mStream.readAll(buf));
                unmask(buf);

                // Parse code
                ::memcpy(code.data(), buf.data(), sizeof(code));
                mCloseEvent->code = ilias::networkToHost(std::bit_cast<uint16_t>(code));

                // Check has message ?
                if (payloadLen > 2) { // Read the close message
                    auto msg = buf.subspan(2);
                    mCloseEvent->message = std::string { reinterpret_cast<char *>(msg.data()), msg.size() };
                }
                mCloseEvent->wasClean = true; // Successfully received the close frame
                
                // TODO: We need reply if we didn't send the close frame
                if (mState != State::Closed) {
                    
                }
                mState = State::Closed;
                co_return Err(WsError::Closed);
            }
            default: co_return Err(WsError::BadFrame); // Invalid opcode
        }
    }
}

// Write 
template <Stream T>
auto WebSocket<T>::writeFrame(ws::Frame frame, Buffer buffer) -> IoTask<void> {
    auto frameSize = sizeof(ws::Frame);
    auto frameBuffer = mStream.prepare(sizeof(ws::Frame) + 8 + 4 + buffer.size()); // Header + max payload length + mask(if needed) + payload

    // Build the header
    if (buffer.size() > std::numeric_limits<uint16_t>::max()) { // Use 64 bit length
        auto size = ilias::hostToNetwork(uint64_t(buffer.size()));
        frame.payloadLen = 127;
        frameSize += sizeof(uint64_t);
        ::memcpy(frameBuffer.data() + sizeof(ws::Frame), &size, sizeof(size));
    }
    else if (buffer.size() >= 126) { // Use 16 bit length
        auto size = ilias::hostToNetwork(uint16_t(buffer.size()));
        frame.payloadLen = 126;
        frameSize += sizeof(uint16_t);
        ::memcpy(frameBuffer.data() + sizeof(ws::Frame), &size, sizeof(size));
    }
    else { // Use 7 bit length
        frame.payloadLen = uint8_t(buffer.size());
    }

    frame.mask = mState == State::ClientOpen; // Client must mask the frame
    // // Build the header
    uint8_t byte1 = 0;
    uint8_t byte2 = 0;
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

        auto dis = std::uniform_int_distribution<uint32_t> {};
        mask = std::bit_cast<ws::MaskKey>(dis(*mRandom));

        ::memcpy(frameBuffer.data() + frameSize, &mask, sizeof(mask));
        frameSize += 4;
    }

    // Copy the payload and mask it if needed
    if (!buffer.empty()) {
        ::memcpy(frameBuffer.data() + frameSize, buffer.data(), buffer.size());
        if (frame.mask) { // Apply the mask
            auto span = frameBuffer.subspan(frameSize, buffer.size());
            for (auto &[idx, byte] : span | std::views::enumerate) {
                byte ^= mask[idx % 4];
            }
        }
        frameSize += buffer.size();
    }

    // Commit it
    mStream.commit(frameSize);

#if !defined(NDEBUG)
    ::fprintf(stderr, "[minihttp] write frame: fin=%d, opcode=%d, payloadLen=%zu\n", int(frame.fin), int(frame.opcode), buffer.size());
#endif // NDEBUG
    co_return {};
}



template <Stream T>
auto WebSocket<T>::writeMessage(WsMessageType type) -> IoTask<WsMessageWriter<T> > {
    switch (mState) {
        case State::Closed: co_return Err(WsError::Closed);
        case State::ClientOpen: {

        }
        default: co_return Err(WsError::BadState);
    }
}

} // namespace minihttp