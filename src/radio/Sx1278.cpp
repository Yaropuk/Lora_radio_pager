#include "Sx1278.h"

namespace
{
    constexpr uint8_t REG_OP_MODE = 0x01;
    constexpr uint8_t REG_FRF_MSB = 0x06;
    constexpr uint8_t REG_RSSI = 0x11;
    constexpr uint8_t REG_RX_BW = 0x12;
    constexpr uint8_t REG_VERSION = 0x42;

    // FSK, диапазон 433 МГц (LowFrequencyModeOn = 0x08)
    constexpr uint8_t MODE_SLEEP = 0x08;
    constexpr uint8_t MODE_STANDBY = 0x09;
    constexpr uint8_t MODE_RX = 0x0D;
}

bool Sx1278::begin(const Pins& newPins)
{
    pins = newPins;

    pins.nss.configure(GPIO_MODE_OUTPUT_PP);
    pins.sck.configure(GPIO_MODE_OUTPUT_PP);
    pins.mosi.configure(GPIO_MODE_OUTPUT_PP);
    pins.reset.configure(GPIO_MODE_OUTPUT_PP);
    pins.miso.configure(GPIO_MODE_INPUT);
    pins.dio0.configure(GPIO_MODE_INPUT);
    pins.dio1.configure(GPIO_MODE_INPUT);

    pins.nss.write(true);
    pins.sck.write(false);
    pins.mosi.write(false);

    pins.reset.write(false);
    HAL_Delay(2);
    pins.reset.write(true);
    HAL_Delay(10);

    version = readRegister(REG_VERSION);
    return version == 0x12;
}

uint8_t Sx1278::transfer(uint8_t value)
{
    uint8_t received = 0;

    for (int bit = 7; bit >= 0; bit--)
    {
        pins.mosi.write((value >> bit) & 1);
        pins.sck.write(true);
        received = static_cast<uint8_t>((received << 1) | pins.miso.read());
        pins.sck.write(false);
    }

    return received;
}

uint8_t Sx1278::readRegister(uint8_t address)
{
    pins.nss.write(false);
    transfer(address & 0x7F);
    const uint8_t value = transfer(0);
    pins.nss.write(true);
    return value;
}

void Sx1278::writeRegister(uint8_t address, uint8_t value)
{
    pins.nss.write(false);
    transfer(address | 0x80);
    transfer(value);
    pins.nss.write(true);
}

void Sx1278::setFrequencyKhz(uint32_t khz)
{
    // Frf = f * 2^19 / 32 МГц = кГц * 16,384 (без 64-битной арифметики)
    const uint32_t frf = khz * 16 + khz * 48 / 125;

    writeRegister(REG_FRF_MSB, static_cast<uint8_t>(frf >> 16));
    writeRegister(REG_FRF_MSB + 1, static_cast<uint8_t>(frf >> 8));
    writeRegister(REG_FRF_MSB + 2, static_cast<uint8_t>(frf));
}

void Sx1278::startRssi(uint32_t khz)
{
    writeRegister(REG_OP_MODE, MODE_SLEEP);
    HAL_Delay(2);
    writeRegister(REG_OP_MODE, MODE_STANDBY);
    writeRegister(REG_RX_BW, 0x13);   // около 60 кГц
    setFrequencyKhz(khz);
    writeRegister(REG_OP_MODE, MODE_RX);
    HAL_Delay(3);
}

int Sx1278::readRssiDbm()
{
    return -static_cast<int>(readRegister(REG_RSSI)) / 2;
}

void Sx1278::sleep()
{
    writeRegister(REG_OP_MODE, MODE_SLEEP);
}
