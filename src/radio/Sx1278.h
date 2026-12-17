#pragma once

#include "../common/Pin.h"

// Ra-02 (SX1278). Программный SPI, полудуплексный LoRa TX/RX и FSK RSSI.
class Sx1278
{
public:
    static constexpr uint32_t MAX_PACKET = 128;
    static constexpr uint32_t TX_TIMEOUT_MS = 8000;

    struct Pins
    {
        Pin sck, miso, mosi, nss, reset, dio0, dio1;
    };

    struct Packet
    {
        uint32_t length = 0;
        int16_t rssi = 0;
        int8_t snr = 0;
        uint8_t data[MAX_PACKET] = {};
    };

    enum class State : uint8_t { Idle, Receiving, Transmitting, Error };

    bool begin(const Pins& newPins);

    // CR 4/5, explicit header, CRC. spreadingFactor: 7..12, bandwidth: 125/250/500.
    bool configureLoRa(uint32_t frequencyKhz, uint8_t spreadingFactor,
                       uint8_t powerDbm, uint32_t bandwidthKhz = 125);
    bool startReceive();
    bool transmit(const uint8_t* data, uint32_t length);
    void poll();
    bool read(Packet& out);
    bool takeTxDone();
    bool takeTxFailed();

    State getState() const { return state; }
    bool isTransmitting() const { return state == State::Transmitting; }
    int16_t getLastRssi() const { return lastRssi; }
    int8_t getLastSnr() const { return lastSnr; }

    uint8_t getVersion() const { return version; }
    bool dio0() const { return pins.dio0.read(); }
    bool dio1() const { return pins.dio1.read(); }

    // FSK RSSI для экрана Spectrum. Не вызывать во время LoRa-обмена.
    void startRssi(uint32_t frequencyKhz);
    void setFrequencyKhz(uint32_t frequencyKhz);
    int readRssiDbm();
    void sleep();

    uint8_t readRegister(uint8_t address);
    void writeRegister(uint8_t address, uint8_t value);

private:
    Pins pins = {};
    uint8_t version = 0;
    State state = State::Idle;
    Packet packet = {};
    bool packetReady = false;
    bool txDone = false;
    bool txFailed = false;
    uint32_t txStarted = 0;
    uint32_t lastIrqPoll = 0;
    int16_t lastRssi = 0;
    int8_t lastSnr = 0;

    uint8_t transfer(uint8_t value);
    void readBurst(uint8_t address, uint8_t* data, uint32_t length);
    void writeBurst(uint8_t address, const uint8_t* data, uint32_t length);
    void setMode(uint8_t mode);
    void readReceived();
};
