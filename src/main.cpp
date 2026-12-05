#include "stm32u5xx_hal.h"
#include <cstdio>
#include "display/Display.h"
#include "microphone/Microphone.h"

extern "C" void SysTick_Handler(void)
{
    HAL_IncTick();
}

int main()
{
    HAL_Init();

    Display display;
    Microphone microphone;

    if (!display.begin())
    {
        while (true) {}
    }

    display.showMessage("LORA RADIO", "Starting...");

    if (!microphone.begin())
    {
        char errorBuffer[32];

        snprintf(errorBuffer, sizeof(errorBuffer),
            "ST:%lu CR:%08lX",
            static_cast<unsigned long>(microphone.getAdcState()),
            static_cast<unsigned long>(microphone.getAdcCR()));

        display.showMessage("ADC INIT ERROR", errorBuffer);

        while (true) {}
    }

    uint32_t lastDisplayUpdate = 0;

    while (true)
    {
        if (!microphone.update())
        {
            display.showMessage("MICROPHONE", "READ ERROR");
            while (true) {}
        }

        uint32_t now = HAL_GetTick();

        if (now - lastDisplayUpdate >= 100)
        {
            lastDisplayUpdate = now;

            char buffer[24];

            display.clear();

            display.drawTextCentered(12, "MICROPHONE");
            display.drawLine(0, 17, 127, 17);

            snprintf(
                buffer,
                sizeof(buffer),
                "LEVEL: %u%%",
                microphone.getLevel()
            );

            display.drawText(5, 32, buffer);

            display.drawFrame(5, 39, 118, 13);

            display.drawProgressBar(
                5,
                39,
                118,
                13,
                microphone.getLevel()
            );

            snprintf(
                buffer,
                sizeof(buffer),
                "RAW: %u",
                microphone.getRawLevel()
            );

            display.drawText(5, 62, buffer);

            display.send();
        }
    }
}