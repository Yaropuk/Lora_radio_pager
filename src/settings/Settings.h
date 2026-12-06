#pragma once

#include "stm32u5xx_hal.h"

struct Settings
{
    uint8_t myId = 1;
    uint8_t peerId = 2;
    uint8_t channel = 0;     // 0..CHANNEL_COUNT-1
    uint8_t powerDbm = 10;   // 2..17, для 10 мВт это 10
    uint8_t range = 1;       // 0 быстро, 1 баланс, 2 дальше

    static constexpr uint8_t CHANNEL_COUNT = 8;
    static constexpr uint8_t RANGE_COUNT = 3;

    uint32_t frequencyKhz() const { return 433175u + channel * 200u; }
};

// Хранение во Flash: последняя страница (8 КБ) второго банка.
class SettingsStore
{
public:
    Settings value;

    // true - во Flash была корректная запись; иначе взяты значения по умолчанию
    bool load();
    bool save();

private:
    struct Record
    {
        uint32_t magic;
        uint8_t myId, peerId, channel, powerDbm, range, pad[3];
        uint32_t check;
    };
    static_assert(sizeof(Record) == 16, "record must be one quad-word");

    static uint32_t checksum(const Record& record);
};
