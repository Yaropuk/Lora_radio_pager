#pragma once

#include "AppScreen.h"
#include "../radio/Sx1278.h"
#include "../settings/Settings.h"

// Проверка подключения Ra-02: версия чипа, уровень сигнала, линии DIO
class RadioTestScreen : public AppScreen
{
public:
    RadioTestScreen(Display& display, Sx1278& radio,
        const Sx1278::Pins& pins, const SettingsStore& store)
        : display(display), radio(radio), pins(pins), store(store) {}

    void enter() override;
    bool handle(Input::Event event) override;
    void update() override;

private:
    Display& display;
    Sx1278& radio;
    Sx1278::Pins pins;
    const SettingsStore& store;
    bool found = false;
    uint32_t lastDraw = 0;
};
