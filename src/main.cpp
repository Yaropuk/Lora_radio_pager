#include "stm32u5xx_hal.h"
#include <cstdio>
#include "app/ConnectionScreen.h"
#include "app/MessagesScreen.h"
#include "app/RadioTestScreen.h"
#include "app/ScannerScreen.h"
#include "app/VoiceScreen.h"
#include "app/WalkieScreen.h"
#include "radio/Sx1278.h"
#include "service/PagerService.h"
#include "settings/Settings.h"
#include "display/Menu.h"
#include "input/Input.h"
#include "display/Display.h"
#include "microphone/Microphone.h"
#include "speaker/Speaker.h"

// ===================== РАСПИНОВКА =====================
static const Pin DISPLAY_SDA = { GPIOB, GPIO_PIN_4 };
static const Pin DISPLAY_SCL = { GPIOB, GPIO_PIN_5 };
static const Pin MICROPHONE_IN = { GPIOA, GPIO_PIN_7 };
static const Pin SPEAKER_OUT = { GPIOA, GPIO_PIN_4 };

static const Input::Pins INPUT_PINS =
{
    { GPIOB, GPIO_PIN_6 }, { GPIOB, GPIO_PIN_7 }, { GPIOB, GPIO_PIN_8 },
    { GPIOB, GPIO_PIN_3 }, { GPIOB, GPIO_PIN_9 },
};

static const Sx1278::Pins RADIO_PINS =
{
    { GPIOB, GPIO_PIN_13 }, { GPIOB, GPIO_PIN_14 }, { GPIOB, GPIO_PIN_15 },
    { GPIOB, GPIO_PIN_12 }, { GPIOB, GPIO_PIN_0 }, { GPIOB, GPIO_PIN_1 },
    { GPIOB, GPIO_PIN_2 },
};
// ======================================================

static Input input;

extern "C" uint32_t HAL_PWREx_GetVoltageRange(void)
{
    // В урезанном HAL проекта нет pwr_ex.c; RCC использует только это чтение.
    return READ_BIT(PWR->VOSR, PWR_VOSR_VOS);
}

extern "C" void SysTick_Handler(void)
{
    HAL_IncTick();
    input.tick();
}

static bool configureClock()
{
    // Сначала возвращаем заведомо рабочий HSI 16 МГц.
    SET_BIT(RCC->CR, RCC_CR_HSION);
    while (!READ_BIT(RCC->CR, RCC_CR_HSIRDY)) {}
    __HAL_FLASH_SET_LATENCY(FLASH_LATENCY_1);
    while (__HAL_FLASH_GET_LATENCY() != FLASH_LATENCY_1) {}
    MODIFY_REG(RCC->CFGR1, RCC_CFGR1_SW, RCC_CFGR1_SW_0);
    while (READ_BIT(RCC->CFGR1, RCC_CFGR1_SWS) != RCC_CFGR1_SWS_0) {}
    SystemCoreClock = HSI_VALUE;
    HAL_InitTick(TICK_INT_PRIORITY);

    // HSI 16 МГц -> PLL VCO 320 МГц -> SYSCLK 160 МГц.
    __HAL_RCC_PWR_CLK_ENABLE();
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);
    while (!__HAL_PWR_GET_FLAG(PWR_FLAG_VOSRDY)) {}

    RCC_OscInitTypeDef oscillator = {};
    oscillator.OscillatorType = RCC_OSCILLATORTYPE_HSI;
    oscillator.HSIState = RCC_HSI_ON;
    oscillator.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
    oscillator.PLL.PLLState = RCC_PLL_ON;
    oscillator.PLL.PLLSource = RCC_PLLSOURCE_HSI;
    oscillator.PLL.PLLMBOOST = RCC_PLLMBOOST_DIV1;
    oscillator.PLL.PLLM = 1;
    oscillator.PLL.PLLN = 20;
    oscillator.PLL.PLLP = 2;
    oscillator.PLL.PLLQ = 2;
    oscillator.PLL.PLLR = 2;
    oscillator.PLL.PLLRGE = RCC_PLLVCIRANGE_1;
    oscillator.PLL.PLLFRACN = 0;
    if (HAL_RCC_OscConfig(&oscillator) != HAL_OK) return false;

    RCC_ClkInitTypeDef clock = {};
    clock.ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK |
        RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2 | RCC_CLOCKTYPE_PCLK3;
    clock.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    clock.AHBCLKDivider = RCC_SYSCLK_DIV1;
    clock.APB1CLKDivider = RCC_HCLK_DIV1;
    clock.APB2CLKDivider = RCC_HCLK_DIV1;
    clock.APB3CLKDivider = RCC_HCLK_DIV1;
    if (HAL_RCC_ClockConfig(&clock, FLASH_LATENCY_4) != HAL_OK) return false;
    SET_BIT(ICACHE->CR, ICACHE_CR_EN);

    SystemCoreClockUpdate();
    return HAL_InitTick(TICK_INT_PRIORITY) == HAL_OK && SystemCoreClock == 160000000UL;
}

// Большие буферы только в статической памяти.
static Display display;
static Microphone microphone;
static Speaker speaker;
static Menu menu;
static SettingsStore settings;
static Sx1278 radio;
static PagerService pager(radio, settings);
static VoiceScreen voiceScreen(display, microphone, speaker, pager);
static MessagesScreen messagesScreen(display, pager);
static WalkieScreen walkieScreen(display, microphone, speaker, pager, input);
static ConnectionScreen connectionScreen(display, settings);
static RadioTestScreen radioTestScreen(display, radio, RADIO_PINS, settings);
static ScannerScreen scannerScreen(display, radio, RADIO_PINS);

static AppScreen* const screens[Menu::ITEM_COUNT] =
{
    &walkieScreen, &messagesScreen, &voiceScreen,
    &connectionScreen, &radioTestScreen, &scannerScreen
};

int main()
{
    HAL_Init();
    if (!configureClock())
    {
        // Остаёмся на HSI 16 МГц, чтобы сообщение можно было вывести.
        SystemCoreClock = HSI_VALUE;
        HAL_InitTick(TICK_INT_PRIORITY);
    }

    if (!display.begin(DISPLAY_SDA, DISPLAY_SCL)) while (true) {}
    if (SystemCoreClock != 160000000UL)
    {
        display.showMessage("CLOCK ERROR", "PLL 160 MHz");
        while (true) {}
    }
    display.showMessage("LORA RADIO", "160 MHz starting...");

    if (!microphone.begin(MICROPHONE_IN))
    {
        char errorBuffer[32];
        snprintf(errorBuffer, sizeof(errorBuffer), "%u ST:%lu CR:%08lX",
            microphone.getErrorStage(),
            static_cast<unsigned long>(microphone.getAdcState()),
            static_cast<unsigned long>(microphone.getAdcCR()));
        display.showMessage("ADC INIT ERROR", errorBuffer);
        while (true) {}
    }
    if (!speaker.begin(SPEAKER_OUT))
    {
        display.showMessage("SPEAKER ERROR", "Use PA4 or PA5");
        while (true) {}
    }

    settings.load();
    pager.begin(RADIO_PINS);
    input.begin(INPUT_PINS);

    AppScreen* active = nullptr;
    menu.draw(display);

    while (true)
    {
        const Input::Event event = input.poll();

        if (active == nullptr)
        {
            if (event == Input::Event::Left || event == Input::Event::Right)
            {
                menu.move(event == Input::Event::Right ? 1 : -1);
                menu.draw(display);
            }
            else if (event == Input::Event::Push || event == Input::Event::Confirm)
            {
                active = screens[menu.getSelected()];
                // Диагностика получает радио только после остановки фонового RX.
                if (active == &radioTestScreen || active == &scannerScreen)
                    pager.update(false);
                active->enter();
            }
        }
        else if (active->handle(event))
        {
            active->update();
        }
        else
        {
            active = nullptr;
            menu.draw(display);
        }

        pager.update(active != &radioTestScreen && active != &scannerScreen);

        if (active != &voiceScreen && active != &walkieScreen)
        {
            int16_t unused[Microphone::BLOCK_SAMPLES];
            while (microphone.read(unused)) {}
        }
        display.step();
    }
}
