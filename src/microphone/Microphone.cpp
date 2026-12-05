#include "Microphone.h"

Microphone::Microphone()
    : rawLevel(0),
    level(0),
    errorStage(0),
    halError(0)
{
    hadc = {};
}

bool Microphone::initializeGPIO()
{
    __HAL_RCC_GPIOA_CLK_ENABLE();

    GPIO_InitTypeDef gpio = {};

    gpio.Pin = GPIO_PIN_7;
    gpio.Mode = GPIO_MODE_ANALOG;
    gpio.Pull = GPIO_NOPULL;

    HAL_GPIO_Init(GPIOA, &gpio);

    return true;
}

bool Microphone::initializeADC()
{
    __HAL_RCC_ADC12_CLK_ENABLE();

    hadc.Instance = ADC1;

    hadc.Init.ClockPrescaler = ADC_CLOCK_ASYNC_DIV2;
    hadc.Init.Resolution = ADC_RESOLUTION_14B;
    hadc.Init.GainCompensation = 0;
    hadc.Init.ScanConvMode = ADC_SCAN_DISABLE;
    hadc.Init.DataAlign = ADC_DATAALIGN_RIGHT;
    hadc.Init.EOCSelection = ADC_EOC_SINGLE_CONV;
    hadc.Init.LowPowerAutoWait = DISABLE;
    hadc.Init.LowPowerAutoPowerOff = DISABLE;
    hadc.Init.ContinuousConvMode = DISABLE;
    hadc.Init.NbrOfConversion = 1;
    hadc.Init.DiscontinuousConvMode = DISABLE;
    hadc.Init.ExternalTrigConv = ADC_SOFTWARE_START;
    hadc.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_NONE;
    hadc.Init.DMAContinuousRequests = DISABLE;
    hadc.Init.Overrun = ADC_OVR_DATA_PRESERVED;
    hadc.Init.OversamplingMode = DISABLE;
    hadc.Init.ConversionDataManagement = ADC_CONVERSIONDATA_DR;

    if (HAL_ADC_Init(&hadc) != HAL_OK)
    {
        errorStage = 1;
        halError = hadc.ErrorCode;
        return false;
    }

    ADC_ChannelConfTypeDef channel = {};

    channel.Channel = ADC_CHANNEL_12;
    channel.Rank = ADC_REGULAR_RANK_1;
    channel.SamplingTime = ADC_SAMPLETIME_391CYCLES;
    channel.SingleDiff = ADC_SINGLE_ENDED;
    channel.OffsetNumber = ADC_OFFSET_NONE;
    channel.Offset = 0;

    if (HAL_ADC_ConfigChannel(&hadc, &channel) != HAL_OK)
    {
        errorStage = 2;
        halError = hadc.ErrorCode;
        return false;
    }

    if (HAL_ADCEx_Calibration_Start(
        &hadc,
        ADC_CALIB_OFFSET,
        ADC_SINGLE_ENDED
    ) != HAL_OK)
    {
        errorStage = 3;
        halError = hadc.ErrorCode;
        return false;
    }

    return true;
}

bool Microphone::begin()
{
    if (!initializeGPIO())
    {
        return false;
    }

    if (!initializeADC())
    {
        return false;
    }

    return true;
}

bool Microphone::update()
{
    uint16_t minimum = 0xFFFF;
    uint16_t maximum = 0;

    for (uint32_t i = 0; i < SAMPLE_COUNT; i++)
    {
        if (HAL_ADC_Start(&hadc) != HAL_OK)
        {
            return false;
        }

        if (HAL_ADC_PollForConversion(&hadc, 10) != HAL_OK)
        {
            HAL_ADC_Stop(&hadc);
            return false;
        }

        uint16_t sample = static_cast<uint16_t>(
            HAL_ADC_GetValue(&hadc)
            );

        HAL_ADC_Stop(&hadc);

        if (sample < minimum)
        {
            minimum = sample;
        }

        if (sample > maximum)
        {
            maximum = sample;
        }
    }

    rawLevel = maximum - minimum;

    // Первоначальный масштаб. Позже подстроим по реальным показаниям.
    constexpr uint16_t MAX_AMPLITUDE = 1800;

    uint32_t scaled =
        (static_cast<uint32_t>(rawLevel) * 100) / MAX_AMPLITUDE;

    if (scaled > 100)
    {
        scaled = 100;
    }

    level = static_cast<uint8_t>(scaled);

    return true;
}

uint8_t Microphone::getLevel() const
{
    return level;
}

uint16_t Microphone::getRawLevel() const
{
    return rawLevel;
}

uint8_t Microphone::getErrorStage() const
{
    return errorStage;
}

uint32_t Microphone::getHalError() const
{
    return halError;
}
uint32_t Microphone::getAdcCR() const
{
    return hadc.Instance->CR;
}
uint32_t Microphone::getAdcState() const
{
    return hadc.State;
}