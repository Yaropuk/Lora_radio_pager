
#include "stm32u5xx_hal.h"
#include "display/Display.h"

extern "C" void SysTick_Handler(void)
{
    HAL_IncTick();
}

int main()
{
    HAL_Init();

    Display display;

    if (!display.begin())
    {
        while (true) {}
    }

    display.clear();

    display.drawTextCentered(14, "LORA RADIO");
    display.drawLine(0, 20, 127, 20);

    display.drawText(5, 35, "DISPLAY READY");

    display.drawFrame(5, 43, 118, 12);
    display.drawProgressBar(5, 43, 118, 12, 75);

    display.send();

    while (true)
    {
        // Основной цикл приложения
    }
}
