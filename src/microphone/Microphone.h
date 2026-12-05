#pragma once

#include "stm32u5xx_hal.h"

class Microphone
{
public:
    Microphone();

    bool begin();
    bool update();

    uint8_t getLevel() const;
    uint16_t getRawLevel() const;

    uint8_t getErrorStage() const;
    uint32_t getHalError() const;
    uint32_t getAdcCR() const;
    uint32_t getAdcState() const;

private:
    ADC_HandleTypeDef hadc;

    uint8_t errorStage;
    uint32_t halError;

    uint16_t rawLevel;
    uint8_t level;

    static constexpr uint32_t SAMPLE_COUNT = 128;

    bool initializeGPIO();
    bool initializeADC();
};