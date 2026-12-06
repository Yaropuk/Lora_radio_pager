#include "ScannerScreen.h"
#include <cstdio>

void ScannerScreen::enter()
{
    found = radio.begin(pins);
    index = 0;

    for (int8_t& value : level)
    {
        value = -127;
    }

    if (found)
    {
        radio.startRssi(START_KHZ);
    }
    else
    {
        display.showMessage("NO RADIO", "See Radio test");
    }
}

bool ScannerScreen::handle(Input::Event event)
{
    if (event == Input::Event::Back)
    {
        if (found) radio.sleep();
        return false;
    }

    return true;
}

void ScannerScreen::update()
{
    if (!found)
    {
        return;
    }

    // Одна частота за вызов, чтобы не задерживать остальное
    radio.setFrequencyKhz(START_KHZ + index * STEP_KHZ);
    HAL_Delay(2);
    level[index] = static_cast<int8_t>(radio.readRssiDbm());

    if (++index >= POINTS)
    {
        index = 0;
        draw();
    }
}

void ScannerScreen::draw()
{
    uint32_t peak = 0;

    for (uint32_t i = 1; i < POINTS; i++)
    {
        if (level[i] > level[peak]) peak = i;
    }

    const uint32_t khz = START_KHZ + peak * STEP_KHZ;
    char line[28];

    snprintf(line, sizeof(line), "%lu.%03lu MHz %d dBm",
        static_cast<unsigned long>(khz / 1000),
        static_cast<unsigned long>(khz % 1000), level[peak]);

    display.clear();
    display.drawText(0, 10, line);

    // Шкала -120..-40 дБм -> 0..42 пикселя
    for (uint32_t i = 0; i < POINTS; i++)
    {
        int height = (level[i] + 120) * 42 / 80;
        if (height < 1) height = 1;
        if (height > 42) height = 42;

        display.drawBox(static_cast<int>(i * 2), 63 - height, 2, height);
    }

    display.requestSend();
}
