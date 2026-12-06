#pragma once

#include "AppScreen.h"
#include "../radio/Sx1278.h"

// Сканер эфира 433,05..434,84 МГц: уровень сигнала по частотам
class ScannerScreen : public AppScreen
{
public:
    ScannerScreen(Display& display, Sx1278& radio,
        const Sx1278::Pins& pins)
        : display(display), radio(radio), pins(pins) {}

    void enter() override;
    bool handle(Input::Event event) override;
    void update() override;

private:
    static constexpr uint32_t POINTS = 64;
    static constexpr uint32_t START_KHZ = 433050;
    static constexpr uint32_t STEP_KHZ = 28;

    Display& display;
    Sx1278& radio;
    Sx1278::Pins pins;
    bool found = false;
    uint32_t index = 0;
    int8_t level[POINTS] = {};

    void draw();
};
