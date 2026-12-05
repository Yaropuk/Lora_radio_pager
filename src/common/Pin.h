#pragma once

#include "stm32u5xx_hal.h"

// Один вывод МК: порт и номер. Распиновка задаётся в main.cpp.
struct Pin
{
    GPIO_TypeDef* port;
    uint16_t pin;

    // Включить тактирование порта и настроить вывод
    void configure(uint32_t mode, uint32_t pull = GPIO_NOPULL) const
    {
        if (port == GPIOA) { __HAL_RCC_GPIOA_CLK_ENABLE(); }
        else if (port == GPIOB) { __HAL_RCC_GPIOB_CLK_ENABLE(); }
        else if (port == GPIOC) { __HAL_RCC_GPIOC_CLK_ENABLE(); }

        GPIO_InitTypeDef gpio = {};
        gpio.Pin = pin;
        gpio.Mode = mode;
        gpio.Pull = pull;
        gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
        HAL_GPIO_Init(port, &gpio);
    }

    bool read() const
    {
        return HAL_GPIO_ReadPin(port, pin) == GPIO_PIN_SET;
    }

    void write(bool high) const
    {
        HAL_GPIO_WritePin(port, pin, high ? GPIO_PIN_SET : GPIO_PIN_RESET);
    }
};
