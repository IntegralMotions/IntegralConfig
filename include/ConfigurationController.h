#pragma once

#include "IntegralCommunication/CobsEncodedCommunication.h"
#include "IntegralCommunication/Communication.h"
#include "MPackObjectBase.h"
#include "Messages.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <mpack/mpack.h>

template <size_t TxSize, size_t RxSize>
class ConfigurationController {
  public:
    using ReceiveCallback = void (*)(void* context, const Message&);

    ConfigurationController(const ConfigurationController&) = delete;
    ConfigurationController& operator=(const ConfigurationController&) = delete;

    static void init(Communication& communication);
    static ConfigurationController& get();

    void setOnReceived(ReceiveCallback callback, void* context = nullptr);

    bool write(const MPackObjectBase& object);

    template <typename T>
        requires requires(const T& serializable, mpack_writer_t& writer) { serializable.write(writer); }
    bool write(const T& serializable);
    void loop();

    /**
     * @brief Discards undecoded requests after the transport ends its session.
     *
     * Discard stale transport bytes separately. Call this from the same
     * context as loop(), before processing requests for the next session.
     */
    void resetReceive() noexcept {
        _communication.resetReceive();
    }

  private:
    ConfigurationController(Communication& comm);
    ~ConfigurationController() = default;

    CobsEncodedCommunication _communication;
    mpack_reader_t _reader{};

    ReceiveCallback _onReceived = nullptr;
    void* _onReceivedContext = nullptr;

    static ConfigurationController* instance;
};

// static member definition (important in a header for templates)
template <size_t TxSize, size_t RxSize>
ConfigurationController<TxSize, RxSize>* ConfigurationController<TxSize, RxSize>::instance = nullptr;

template <size_t TxSize, size_t RxSize>
void ConfigurationController<TxSize, RxSize>::init(Communication& comm) {
    if (instance == nullptr) {
        instance = new ConfigurationController(comm);
    }
}

template <size_t TxSize, size_t RxSize>
ConfigurationController<TxSize, RxSize>& ConfigurationController<TxSize, RxSize>::get() {
    return *instance;
}

template <size_t TxSize, size_t RxSize>
ConfigurationController<TxSize, RxSize>::ConfigurationController(Communication& communication)
    : _communication(communication, TxSize, RxSize) {}

template <size_t TxSize, size_t RxSize>
void ConfigurationController<TxSize, RxSize>::setOnReceived(ReceiveCallback callback, void* context) {
    _onReceived = callback;
    _onReceivedContext = context;
}

template <size_t TxSize, size_t RxSize>
bool ConfigurationController<TxSize, RxSize>::write(const MPackObjectBase& object) {
    mpack_writer_t writer;
    std::array<uint8_t, TxSize> buffer;

    mpack_writer_init(&writer, reinterpret_cast<char*>(buffer.data()), buffer.size());

    object.write(writer);
    size_t len = mpack_writer_buffer_used(&writer);
    mpack_error_t err = mpack_writer_destroy(&writer);
    if (err != mpack_ok) {
        return false;
    }

    return _communication.writeMessage(buffer.data(), len);
}

template <size_t TxSize, size_t RxSize>
template <typename T>
    requires requires(const T& serializable, mpack_writer_t& writer) { serializable.write(writer); }
bool ConfigurationController<TxSize, RxSize>::write(const T& serializable) {
    mpack_writer_t writer;
    std::array<uint8_t, TxSize> buffer;

    mpack_writer_init(&writer, reinterpret_cast<char*>(buffer.data()), buffer.size());
    serializable.write(writer);
    size_t len = mpack_writer_buffer_used(&writer);
    mpack_error_t err = mpack_writer_destroy(&writer);
    if (err != mpack_ok) {
        return false;
    }

    return _communication.writeMessage(buffer.data(), len);
}

template <size_t TxSize, size_t RxSize>
void ConfigurationController<TxSize, RxSize>::loop() {
    std::array<uint8_t, RxSize> messageBytes;
    size_t messageLength;

    if (!_communication.readMessage(messageBytes.data(), messageBytes.size(), messageLength)) {
        return;
    }

    mpack_reader_t reader;
    mpack_reader_init_data(&reader, reinterpret_cast<const char*>(messageBytes.data()), messageLength);

    Message message;
    message.read(reader);

    mpack_error_t err = mpack_reader_destroy(&reader);
    if (err != mpack_ok) {
        return;
    }

    if (_onReceived != nullptr) {
        _onReceived(_onReceivedContext, message);
    }
}
