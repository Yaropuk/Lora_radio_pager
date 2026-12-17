#include "Sx1278.h"

namespace
{
    constexpr uint8_t REG_FIFO = 0x00;
    constexpr uint8_t REG_OP_MODE = 0x01;
    constexpr uint8_t REG_FRF_MSB = 0x06;
    constexpr uint8_t REG_PA_CONFIG = 0x09;
    constexpr uint8_t REG_PA_RAMP = 0x0A;
    constexpr uint8_t REG_OCP = 0x0B;
    constexpr uint8_t REG_LNA = 0x0C;
    constexpr uint8_t REG_FIFO_ADDR_PTR = 0x0D;
    constexpr uint8_t REG_FIFO_TX_BASE = 0x0E;
    constexpr uint8_t REG_FIFO_RX_BASE = 0x0F;
    constexpr uint8_t REG_FIFO_RX_CURRENT = 0x10;
    constexpr uint8_t REG_RSSI = 0x11;
    constexpr uint8_t REG_IRQ_FLAGS = 0x12;
    constexpr uint8_t REG_RX_NB_BYTES = 0x13;
    constexpr uint8_t REG_PKT_SNR = 0x19;
    constexpr uint8_t REG_PKT_RSSI = 0x1A;
    constexpr uint8_t REG_MODEM_CONFIG1 = 0x1D;
    constexpr uint8_t REG_MODEM_CONFIG2 = 0x1E;
    constexpr uint8_t REG_SYMB_TIMEOUT_LSB = 0x1F;
    constexpr uint8_t REG_PREAMBLE_MSB = 0x20;
    constexpr uint8_t REG_PREAMBLE_LSB = 0x21;
    constexpr uint8_t REG_PAYLOAD_LENGTH = 0x22;
    constexpr uint8_t REG_MAX_PAYLOAD_LENGTH = 0x23;
    constexpr uint8_t REG_MODEM_CONFIG3 = 0x26;
    constexpr uint8_t REG_DETECT_OPTIMIZE = 0x31;
    constexpr uint8_t REG_DETECT_THRESHOLD = 0x37;
    constexpr uint8_t REG_SYNC_WORD = 0x39;
    constexpr uint8_t REG_DIO_MAPPING1 = 0x40;
    constexpr uint8_t REG_DIO_MAPPING2 = 0x41;
    constexpr uint8_t REG_VERSION = 0x42;
    constexpr uint8_t REG_RX_BW = 0x12;

    constexpr uint8_t LORA = 0x80;
    constexpr uint8_t LOW_FREQUENCY = 0x08;
    constexpr uint8_t MODE_SLEEP = LOW_FREQUENCY;
    constexpr uint8_t MODE_STANDBY = LOW_FREQUENCY | 0x01;
    constexpr uint8_t MODE_RX = LOW_FREQUENCY | 0x05;
    constexpr uint8_t IRQ_RX_DONE = 0x40;
    constexpr uint8_t IRQ_CRC_ERROR = 0x20;
    constexpr uint8_t IRQ_TX_DONE = 0x08;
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
    packetReady = false;
    txDone = false;
    txFailed = false;
    state = version == 0x12 ? State::Idle : State::Error;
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

void Sx1278::readBurst(uint8_t address, uint8_t* data, uint32_t length)
{
    pins.nss.write(false);
    transfer(address & 0x7F);
    for (uint32_t i = 0; i < length; i++) data[i] = transfer(0);
    pins.nss.write(true);
}

void Sx1278::writeBurst(uint8_t address, const uint8_t* data, uint32_t length)
{
    pins.nss.write(false);
    transfer(address | 0x80);
    for (uint32_t i = 0; i < length; i++) transfer(data[i]);
    pins.nss.write(true);
}

void Sx1278::setMode(uint8_t mode)
{
    writeRegister(REG_OP_MODE, mode);
}

void Sx1278::setFrequencyKhz(uint32_t khz)
{
    // Frf = f * 2^19 / 32 МГц = кГц * 16,384.
    const uint32_t frf = khz * 16 + khz * 48 / 125;
    writeRegister(REG_FRF_MSB, static_cast<uint8_t>(frf >> 16));
    writeRegister(REG_FRF_MSB + 1, static_cast<uint8_t>(frf >> 8));
    writeRegister(REG_FRF_MSB + 2, static_cast<uint8_t>(frf));
}

bool Sx1278::configureLoRa(uint32_t frequencyKhz, uint8_t spreadingFactor,
                           uint8_t powerDbm, uint32_t bandwidthKhz)
{
    uint8_t bandwidthBits = 0;
    switch (bandwidthKhz)
    {
    case 125: bandwidthBits = 7; break;
    case 250: bandwidthBits = 8; break;
    case 500: bandwidthBits = 9; break;
    default: return false;
    }

    if (state == State::Error || spreadingFactor < 7 || spreadingFactor > 12 ||
        powerDbm < 2 || powerDbm > 17) return false;

    setMode(LORA | MODE_SLEEP);
    HAL_Delay(2);
    setMode(LORA | MODE_STANDBY);
    setFrequencyKhz(frequencyKhz);

    writeRegister(REG_PA_CONFIG, static_cast<uint8_t>(0x80 | (powerDbm - 2)));
    writeRegister(REG_PA_RAMP, 0x09);
    writeRegister(REG_OCP, 0x2B); // OCP включён, ограничение около 100 мА
    writeRegister(REG_LNA, static_cast<uint8_t>(readRegister(REG_LNA) | 0x03));
    writeRegister(REG_MODEM_CONFIG1,
        static_cast<uint8_t>((bandwidthBits << 4) | 0x02)); // CR4/5, explicit
    writeRegister(REG_MODEM_CONFIG2,
        static_cast<uint8_t>((spreadingFactor << 4) | 0x04));
    writeRegister(REG_MODEM_CONFIG3,
        spreadingFactor >= 11 && bandwidthKhz == 125 ? 0x0C : 0x04);
    writeRegister(REG_SYMB_TIMEOUT_LSB, 0x64);
    writeRegister(REG_PREAMBLE_MSB, 0);
    writeRegister(REG_PREAMBLE_LSB, spreadingFactor >= 11 ? 12 : 8);
    writeRegister(REG_MAX_PAYLOAD_LENGTH, MAX_PACKET);
    writeRegister(REG_DETECT_OPTIMIZE, 0x05);
    writeRegister(REG_DETECT_THRESHOLD, 0x0C);
    writeRegister(REG_SYNC_WORD, 0x42);
    writeRegister(REG_FIFO_TX_BASE, 0);
    writeRegister(REG_FIFO_RX_BASE, 0);
    writeRegister(REG_DIO_MAPPING2, 0);
    packetReady = false;
    txDone = false;
    txFailed = false;
    return startReceive();
}

bool Sx1278::startReceive()
{
    if (state == State::Error) return false;
    setMode(LORA | MODE_STANDBY);
    writeRegister(REG_FIFO_RX_BASE, 0);
    writeRegister(REG_FIFO_ADDR_PTR, 0);
    writeRegister(REG_IRQ_FLAGS, 0xFF);
    writeRegister(REG_DIO_MAPPING1, 0x00); // DIO0 = RxDone
    setMode(LORA | LOW_FREQUENCY | 0x05);    // RX continuous
    state = State::Receiving;
    return true;
}

bool Sx1278::transmit(const uint8_t* data, uint32_t length)
{
    if (data == nullptr || length == 0 || length > MAX_PACKET ||
        state == State::Error || state == State::Transmitting) return false;

    setMode(LORA | MODE_STANDBY);
    writeRegister(REG_FIFO_TX_BASE, 0);
    writeRegister(REG_FIFO_ADDR_PTR, 0);
    writeRegister(REG_PAYLOAD_LENGTH, static_cast<uint8_t>(length));
    writeBurst(REG_FIFO, data, length);
    writeRegister(REG_IRQ_FLAGS, 0xFF);
    writeRegister(REG_DIO_MAPPING1, 0x40); // DIO0 = TxDone
    txStarted = HAL_GetTick();
    state = State::Transmitting;
    setMode(LORA | LOW_FREQUENCY | 0x03);
    return true;
}

void Sx1278::poll()
{
    if (state == State::Idle || state == State::Error) return;

    if (state == State::Transmitting && HAL_GetTick() - txStarted > TX_TIMEOUT_MS)
    {
        startReceive();
        txFailed = true;
        return;
    }

    const uint32_t now = HAL_GetTick();
    // DIO0 даёт быструю реакцию, но регистр IRQ дополнительно опрашивается
    // каждую миллисекунду: обмен не зависает при неподключённом DIO0.
    if (!dio0() && now == lastIrqPoll) return;
    lastIrqPoll = now;
    const uint8_t flags = readRegister(REG_IRQ_FLAGS);
    if (flags == 0) return;
    writeRegister(REG_IRQ_FLAGS, 0xFF);

    if ((flags & IRQ_TX_DONE) && state == State::Transmitting)
    {
        txDone = true;
        startReceive();
    }
    if (flags & IRQ_RX_DONE)
    {
        if (flags & IRQ_CRC_ERROR) startReceive();
        else readReceived();
    }
}

void Sx1278::readReceived()
{
    const uint32_t length = readRegister(REG_RX_NB_BYTES);
    const int16_t rssi = static_cast<int16_t>(readRegister(REG_PKT_RSSI)) - 164;
    const int8_t snr = static_cast<int8_t>(
        static_cast<int8_t>(readRegister(REG_PKT_SNR)) / 4);

    if (length == 0 || length > MAX_PACKET || packetReady)
    {
        startReceive();
        return;
    }

    writeRegister(REG_FIFO_ADDR_PTR, readRegister(REG_FIFO_RX_CURRENT));
    readBurst(REG_FIFO, packet.data, length);
    packet.length = length;
    packet.rssi = rssi;
    packet.snr = snr;
    lastRssi = rssi;
    lastSnr = snr;
    packetReady = true;
    startReceive();
}

bool Sx1278::read(Packet& out)
{
    if (!packetReady) return false;
    out = packet;
    packetReady = false;
    return true;
}

bool Sx1278::takeTxDone()
{
    const bool result = txDone;
    txDone = false;
    return result;
}

bool Sx1278::takeTxFailed()
{
    const bool result = txFailed;
    txFailed = false;
    return result;
}

void Sx1278::startRssi(uint32_t khz)
{
    state = State::Idle;
    setMode(MODE_SLEEP);
    HAL_Delay(2);
    setMode(MODE_STANDBY);
    writeRegister(REG_RX_BW, 0x13);
    setFrequencyKhz(khz);
    setMode(MODE_RX);
    HAL_Delay(3);
}

int Sx1278::readRssiDbm()
{
    return -static_cast<int>(readRegister(REG_RSSI)) / 2;
}

void Sx1278::sleep()
{
    setMode(MODE_SLEEP);
    state = State::Idle;
}
