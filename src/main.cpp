#include "stm32u5xx_hal.h"
#include <cstdio>
#include "app/ConnectionScreen.h"
#include "app/MessagesScreen.h"
#include "app/RadioTestScreen.h"
#include "app/ScannerScreen.h"
#include "app/StubScreen.h"
#include "app/VoiceScreen.h"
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

extern "C" void SysTick_Handler(void)
{
    HAL_IncTick();
    input.tick();
}

static void configureClock()
{
    SET_BIT(RCC->CR, RCC_CR_HSION);
    while (!READ_BIT(RCC->CR, RCC_CR_HSIRDY)) {}
    __HAL_FLASH_SET_LATENCY(FLASH_LATENCY_1);
    while (__HAL_FLASH_GET_LATENCY() != FLASH_LATENCY_1) {}
    MODIFY_REG(RCC->CFGR1, RCC_CFGR1_SW, RCC_CFGR1_SW_0);
    while (READ_BIT(RCC->CFGR1, RCC_CFGR1_SWS) != RCC_CFGR1_SWS_0) {}
    SystemCoreClock = HSI_VALUE;
    HAL_InitTick(TICK_INT_PRIORITY);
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
static StubScreen walkieScreen(display, "WALKIE-TALKIE", "Use voice messages");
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
    configureClock();

    if (!display.begin(DISPLAY_SDA, DISPLAY_SCL)) while (true) {}
    display.showMessage("LORA RADIO", "Starting...");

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

        if (active != &voiceScreen)
        {
            int16_t unused[Microphone::BLOCK_SAMPLES];
            while (microphone.read(unused)) {}
        }
        display.step();
    }
}
