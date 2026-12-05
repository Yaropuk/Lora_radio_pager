#include "stm32u5xx_hal.h"
#include <cstdio>
#include "display/Display.h"
#include "microphone/Microphone.h"
#include "speaker/Speaker.h"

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
static Speaker speaker;
static int16_t block[Microphone::BLOCK_SAMPLES];

static_assert(Microphone::BLOCK_SAMPLES == Speaker::BLOCK_SAMPLES,
    "block sizes differ");

// 3 секунды записи: 150 блоков по 20 мс (48 КБ ОЗУ)
static constexpr uint32_t RECORD_BLOCKS = 150;
static int16_t recording[RECORD_BLOCKS][Microphone::BLOCK_SAMPLES];

static void play(const int16_t(&samples)[Speaker::BLOCK_SAMPLES])
{
    while (!speaker.write(samples)) {}
}

static void waitPlaybackEnd()
{
    while (!speaker.isIdle()) {}
    HAL_Delay(40);   // доиграть то, что уже в буфере DMA
}

// Сигнал 1 кГц длительностью 1 секунда: проверка динамика
static void playTone()
{
    static const int16_t sine[8] =
    { 0, 11314, 16000, 11314, 0, -11314, -16000, -11314 };

    for (uint32_t i = 0; i < Speaker::BLOCK_SAMPLES; i++)
    {
        block[i] = sine[i % 8];
    }

    for (int i = 0; i < 50; i++)
    {
        play(block);
    }

    waitPlaybackEnd();
}

static void record()
{
    // Выбросить всё, что накопилось раньше
    while (microphone.read(block)) {}

    for (uint32_t i = 0; i < RECORD_BLOCKS; i++)
    {
        while (!microphone.read(recording[i])) {}
    }
}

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

    speaker.begin();

    display.showMessage("SPEAKER TEST", "TONE 1 kHz");
    playTone();

    // По кругу: записали 3 секунды, проиграли.
    // Микрофон и динамик не работают одновременно, поэтому нет свиста.
    while (true)
    {
        display.showMessage("GET READY", "...");
        HAL_Delay(1000);

        display.showMessage("RECORDING", "Speak! 3 sec");
        record();

        display.showMessage("PLAYING", "Listen");

        for (uint32_t i = 0; i < RECORD_BLOCKS; i++)
        {
            play(recording[i]);
        }

        waitPlaybackEnd();
    }
}