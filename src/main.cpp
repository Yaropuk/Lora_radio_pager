#include "stm32u5xx_hal.h"
#include <cstdio>
#include "display/Display.h"
#include "microphone/Microphone.h"

extern "C" void SysTick_Handler(void)
{
    HAL_IncTick();
}

// Всё тактируется от внутреннего HSI 16 МГц.
// Регистрами: HAL_RCC_OscConfig требует stm32u5xx_hal_pwr_ex.c,
// которого в проекте нет.
static void configureClock()
{
    SET_BIT(RCC->CR, RCC_CR_HSION);
    while (!READ_BIT(RCC->CR, RCC_CR_HSIRDY)) {}

    // Выше 12 МГц при напряжении по умолчанию нужен один такт ожидания
    __HAL_FLASH_SET_LATENCY(FLASH_LATENCY_1);
    while (__HAL_FLASH_GET_LATENCY() != FLASH_LATENCY_1) {}

    MODIFY_REG(RCC->CFGR1, RCC_CFGR1_SW, RCC_CFGR1_SW_0);   // SYSCLK = HSI16
    while (READ_BIT(RCC->CFGR1, RCC_CFGR1_SWS) != RCC_CFGR1_SWS_0) {}

    SystemCoreClock = HSI_VALUE;
    HAL_InitTick(TICK_INT_PRIORITY);
}

// Объекты с буферами держим вне стека (стек всего 1 КБ)
static Display display;
static Microphone microphone;
static int16_t block[Microphone::BLOCK_SAMPLES];

int main()
{
    HAL_Init();

    configureClock();

    if (!display.begin())
    {
        while (true) {}
    }

    display.showMessage("LORA RADIO", "Starting...");

    if (!microphone.begin())
    {
        char errorBuffer[32];

        snprintf(errorBuffer, sizeof(errorBuffer), "%u ST:%lu CR:%08lX",
            microphone.getErrorStage(),
            static_cast<unsigned long>(microphone.getAdcState()),
            static_cast<unsigned long>(microphone.getAdcCR()));

        display.showMessage("ADC INIT ERROR", errorBuffer);

        while (true) {}
    }

    uint32_t lastDisplayUpdate = HAL_GetTick();
    uint32_t rateStart = lastDisplayUpdate;
    uint32_t rateSamples = 0;
    uint32_t sampleRate = 0;

    while (true)
    {
        // Здесь позже будет передача блока в динамик или в радио
        while (microphone.read(block)) {}

        const uint32_t now = HAL_GetTick();

        if (now - lastDisplayUpdate < 100)
        {
            continue;
        }
        lastDisplayUpdate = now;

        const Microphone::Stats stats = microphone.takeStats();

        rateSamples += stats.samples;

        if (now - rateStart >= 1000)
        {
            sampleRate = rateSamples * 1000 / (now - rateStart);
            rateSamples = 0;
            rateStart = now;
        }

        const uint32_t peakToPeak =
            stats.samples ? stats.maximum - stats.minimum : 0;

        // 2 В размаха MAX9814 при 3,3 В и 14 битах - около 9900 единиц
        uint32_t level = peakToPeak * 100 / 9900;
        if (level > 100) level = 100;

        char buffer[24];

        display.clear();
        display.drawTextCentered(10, "MICROPHONE");
        display.drawLine(0, 13, 127, 13);

        snprintf(buffer, sizeof(buffer), "PP:%lu  %lu%%",
            static_cast<unsigned long>(peakToPeak),
            static_cast<unsigned long>(level));
        display.drawText(2, 25, buffer);

        display.drawProgressBar(2, 28, 124, 10, static_cast<int>(level));

        snprintf(buffer, sizeof(buffer), "DC:%u", stats.dc);
        display.drawText(2, 50, buffer);

        snprintf(buffer, sizeof(buffer), "FS:%lu ERR:%lu",
            static_cast<unsigned long>(sampleRate),
            static_cast<unsigned long>(microphone.getDmaErrors()));
        display.drawText(2, 62, buffer);

        display.send();
    }
}