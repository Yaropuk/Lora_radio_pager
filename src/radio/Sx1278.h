#pragma once

#include "../common/Pin.h"

// Ra-02 (SX1278). SPI программный, пины любые: задаются в main.cpp.
class Sx1278
{
public:
    struct Pins
    {
        Pin sck, miso, mosi, nss, reset, dio0, dio1;
    };

    // Настроить выводы, сбросить модуль. true - чип ответил (версия 0x12).
    bool begin(const Pins& newPins);

    uint8_t getVersion() const { return version; }
    bool dio0() const { return pins.dio0.read(); }
    bool dio1() const { return pins.dio1.read(); }

    // Приём в режиме FSK: нужен для измерения уровня сигнала (RSSI)
    void startRssi(uint32_t frequencyKhz);
    void setFrequencyKhz(uint32_t frequencyKhz);
    int readRssiDbm();
    void sleep();

    uint8_t readRegister(uint8_t address);
    void writeRegister(uint8_t address, uint8_t value);

private:
    Pins pins = {};
    uint8_t version = 0;

    uint8_t transfer(uint8_t value);
};
